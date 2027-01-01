//go:build windows && speeddiscgui

package main

// Focus worker protocol v1. A single local session over inherited stdin and
// stdout. No server, sockets, commands on startup, or internal elevation.
import (
	"bufio"
	"bytes"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"regexp"
	"strings"
	"sync"
	"time"
	"unicode/utf8"

	"github.com/danielcodemoz/speeddisc/internal/report"
	"golang.org/x/sys/windows"
)

const focusMaxRequest = 64 << 10
const focusMaxEvent = 8 << 20
const focusRowsLimit = 500
const focusStartupLimit = 256

type focusRequest struct {
	Action     string   `json:"action"`
	ID         string   `json:"id"`
	Lang       string   `json:"lang"`
	Confirmed  bool     `json:"confirmed"`
	Winsock    bool     `json:"winsock"`
	StartupIDs []string `json:"startupIDs"`
	Format     string   `json:"format"`
	Path       string   `json:"path"`
}

type focusBackend struct {
	admin   func() bool
	items   func(Lang) []guiItem
	run     func(string, Lang, guiOptions) report.Result
	startup func(Lang) ([]guiStartupItem, []string)
	save    func(string, string, report.Result) error
}

// Optional read-only extension hooks. Feature modules register their handlers
// at process startup; absent modules report unavailable, never fabricate data.
var focusStorageHandler func(string, func(int, int, string, int)) (any, error)
var focusHardwareHandler func() any

func realFocusBackend() focusBackend {
	return focusBackend{elevated, guiItems, guiRun, guiStartup, report.Save}
}

type focusOutput struct {
	mu  sync.Mutex
	w   io.Writer
	err error
}

func (o *focusOutput) send(kind string, fields map[string]any) {
	o.mu.Lock()
	defer o.mu.Unlock()
	if o.err != nil {
		return
	}
	if fields == nil {
		fields = map[string]any{}
	}
	fields["event"] = kind
	b, err := json.Marshal(fields)
	if err != nil {
		o.err = err
		return
	}
	if len(b) > focusMaxEvent {
		o.err = errors.New("focus event exceeded limit")
		return
	}
	b = append(b, '\n')
	n, err := o.w.Write(b)
	if err == nil && n != len(b) {
		err = io.ErrShortWrite
	}
	o.err = err
}
func (o *focusOutput) problem(code, message string) {
	o.send("error", map[string]any{"code": code, "message": message})
}
func (o *focusOutput) failed() error { o.mu.Lock(); defer o.mu.Unlock(); return o.err }

func decodeFocusRequest(line []byte) (focusRequest, error) {
	var req focusRequest
	if len(line) == 0 || len(line) > focusMaxRequest || !utf8.Valid(line) {
		return req, errors.New("invalid request frame")
	}
	// Disallow ambiguous duplicate keys, unknown or irrelevant fields, nulls,
	// malformed JSON, and trailing data. No other request values are executable.
	d := json.NewDecoder(bytes.NewReader(line))
	token, err := d.Token()
	if err != nil || token != json.Delim('{') {
		return req, errors.New("request must be an object")
	}
	fields := map[string]bool{}
	for d.More() {
		token, err = d.Token()
		key, ok := token.(string)
		if err != nil || !ok || fields[key] {
			return req, errors.New("duplicate or invalid request field")
		}
		fields[key] = true
		var raw json.RawMessage
		if err = d.Decode(&raw); err != nil || bytes.Equal(bytes.TrimSpace(raw), []byte("null")) {
			return req, errors.New("invalid or null request field")
		}
	}
	if token, err = d.Token(); err != nil || token != json.Delim('}') {
		return req, errors.New("unterminated request object")
	}
	if _, err = d.Token(); err != io.EOF {
		return req, errors.New("trailing request data")
	}
	d = json.NewDecoder(bytes.NewReader(line))
	d.DisallowUnknownFields()
	if err = d.Decode(&req); err != nil {
		return req, errors.New("invalid request fields")
	}
	allowed := map[string]bool{"action": true}
	switch req.Action {
	case "preview":
		allowed["id"], allowed["lang"] = true, true
	case "run":
		for _, key := range []string{"id", "lang", "confirmed", "winsock", "startupIDs"} {
			allowed[key] = true
		}
	case "startup", "catalog", "hardware":
		allowed["lang"] = true
	case "storage":
		allowed["path"] = true
		allowed["lang"] = true
	case "export":
		allowed["path"] = true
		allowed["format"] = true
	case "quit":
	default:
		return req, errors.New("unknown action")
	}
	for key := range fields {
		if !allowed[key] {
			return req, errors.New("unexpected request field for action")
		}
	}
	return req, nil
}
func focusLang(v string) (Lang, bool) {
	switch v {
	case "pt":
		return LangPT, true
	case "en":
		return LangEN, true
	default:
		return LangPT, false
	}
}
func focusLimit(s string, max int) string {
	s = strings.ToValidUTF8(s, "\uFFFD")
	if len(s) <= max {
		return s
	}
	const tail = " [\u2026]"
	const suffix = len(tail)
	cut := max - suffix
	for cut > 0 && !utf8.RuneStart(s[cut]) {
		cut--
	}
	return s[:cut] + tail
}
func focusText(lang Lang, pt, en string) string { return guiText(lang, pt, en) }
func focusFindItem(items []guiItem, id string) (guiItem, bool) {
	for _, item := range items {
		if item.ID == id {
			return item, true
		}
	}
	return guiItem{}, false
}

var focusFingerprint = regexp.MustCompile("^[0-9a-f]{64}$")

// A report is a new local file chosen in the user's Save dialog. Do not allow
// UNC/device paths, alternate streams, traversal/namespace syntax, reparse
// points, or remote mapped drives; the report API uses exclusive creation.
func focusReportPath(path, format string) error {
	if format != "txt" && format != "pdf" {
		return errors.New("unsupported format")
	}
	if len(path) == 0 || len(path) > 4096 || strings.ContainsRune(path, 0) || !filepath.IsAbs(path) {
		return errors.New("invalid absolute path")
	}
	volume := filepath.VolumeName(path)
	if len(volume) != 2 || volume[1] != ':' || strings.Contains(path[2:], ":") {
		return errors.New("not a normal local drive path")
	}
	if strings.ToLower(filepath.Ext(path)) != "."+format {
		return errors.New("wrong filename extension")
	}
	// Reject Windows trailing dot/space aliases and reserved device names.
	// A normal Save dialog returns a cleaned path; reject suspicious syntax.
	for _, part := range strings.FieldsFunc(path[2:], func(r rune) bool { return r == '\\' || r == '/' }) {
		if part == "." || part == ".." || strings.TrimRight(part, " .") != part || strings.ContainsAny(part, "<>|\"?*") {
			return errors.New("invalid path component")
		}
		for _, ch := range part {
			if ch < 32 {
				return errors.New("invalid path character")
			}
		}
		stem := strings.ToUpper(strings.SplitN(part, ".", 2)[0])
		switch stem {
		case "CON", "PRN", "AUX", "NUL", "CONIN$", "CONOUT$", "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7", "COM8", "COM9", "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9", "COM¹", "COM²", "COM³", "LPT¹", "LPT²", "LPT³":
			return errors.New("reserved device filename")
		}
	}
	root := volume + "\\"
	rootPtr, err := windows.UTF16PtrFromString(root)
	if err != nil {
		return err
	}
	driveType := windows.GetDriveType(rootPtr)
	if driveType != 2 && driveType != 3 && driveType != 6 {
		return errors.New("not a local fixed, removable, or RAM drive")
	}
	if unsafePathHasReparse(path, true) {
		return errors.New("existing, missing-parent, or reparse-point target")
	}
	return nil
}

func (o *focusOutput) result(res report.Result) {
	n := min(len(res.Rows), focusRowsLimit)
	rows := make([]map[string]string, 0, n)
	for _, row := range res.Rows[:n] {
		rows = append(rows, map[string]string{"label": focusLimit(row.Label, 512), "value": focusLimit(row.Value, 2048)})
	}
	bytesFreed := int64(-1)
	if res.BytesFreed != nil && *res.BytesFreed >= 0 {
		bytesFreed = *res.BytesFreed
	}
	o.send("result", map[string]any{"bytesFreed": bytesFreed, "title": focusLimit(res.Title, 1024), "status": focusLimit(res.Status, 1024), "lang": res.Lang, "started": res.Started.Format(time.RFC3339Nano), "durationMS": res.Duration.Milliseconds(), "rows": rows, "rowsOmitted": len(res.Rows) - n})
}

func focusServe(reader io.Reader, writer io.Writer, backend focusBackend) error {
	o := focusOutput{w: writer}
	admin := backend.admin()
	o.send("ready", map[string]any{"protocol": 1, "admin": admin})
	if err := o.failed(); err != nil {
		return err
	}
	scanner := bufio.NewScanner(reader)
	scanner.Buffer(make([]byte, 4096), focusMaxRequest+2)
	var latest *report.Result
	startupSeen := map[string]bool{}
	for scanner.Scan() {
		req, err := decodeFocusRequest(scanner.Bytes())
		if err != nil {
			o.problem("bad_request", "Pedido inválido / Invalid request")
			if e := o.failed(); e != nil {
				return e
			}
			continue
		}
		lang, langOK := focusLang(req.Lang)
		if ((req.Action == "run" || req.Action == "preview") || req.Action == "startup" || req.Action == "catalog" || req.Action == "storage" || req.Action == "hardware") && !langOK {
			if req.Action == "run" || req.Action == "preview" {
				latest = nil
			}
			o.problem("bad_language", "Idioma inválido / Invalid language")
			if e := o.failed(); e != nil {
				return e
			}
			continue
		}
		switch req.Action {
		case "quit":
			o.send("bye", nil)
			return o.failed()
		case "catalog":
			items := backend.items(lang)
			out := make([]map[string]any, 0, len(items))
			for _, item := range items {
				out = append(out, map[string]any{"id": item.ID, "category": item.Category, "title": focusLimit(item.Title, 1024), "detail": focusLimit(item.Detail, 4096), "needsAdmin": item.NeedsAdmin, "mutates": item.Mutates, "guided": item.Guided})
			}
			o.send("catalog", map[string]any{"items": out})
		case "startup":
			startupSeen = map[string]bool{}
			items, warnings := backend.startup(lang)
			n := min(len(items), focusStartupLimit)
			out := make([]map[string]any, 0, n)
			for _, item := range items[:n] {
				canDisable := item.CanDisable && focusFingerprint.MatchString(item.ID)
				if canDisable {
					startupSeen[item.ID] = true
				}
				out = append(out, map[string]any{"id": item.ID, "name": focusLimit(item.Name, 512), "detail": focusLimit(item.Detail, 2048), "canDisable": canDisable})
			}
			nw := min(len(warnings), 100)
			boundedWarnings := make([]string, 0, nw)
			for _, w := range warnings[:nw] {
				boundedWarnings = append(boundedWarnings, focusLimit(w, 1024))
			}
			o.send("startup", map[string]any{"items": out, "warnings": boundedWarnings, "itemsOmitted": len(items) - n, "warningsOmitted": len(warnings) - nw})
		case "storage":
			if focusStorageHandler == nil {
				o.problem("unavailable", focusText(lang, "Diagnóstico de armazenamento indisponível.", "Storage diagnostic unavailable."))
				break
			}
			result, err := focusStorageHandler(req.Path, func(step, total int, label string, percent int) {
				if percent < 0 || percent > 100 {
					percent = -1
				}
				o.send("progress", map[string]any{"step": step, "total": total, "label": focusLimit(label, 2048), "percent": percent})
			})
			if err != nil {
				o.problem("storage_failed", focusLimit(err.Error(), 2048))
				break
			}
			o.send("storage", map[string]any{"storage": result})
		case "hardware":
			if focusHardwareHandler == nil {
				o.problem("unavailable", focusText(lang, "Diagnóstico de hardware indisponível.", "Hardware diagnostic unavailable."))
				break
			}
			o.send("hardware", map[string]any{"hardware": focusHardwareHandler()})
		case "preview":
			latest = nil
			groups := previewTargets(req.ID, lang)
			if len(groups) == 0 {
				o.problem("invalid_preview", focusText(lang, "Análise indisponível.", "Preview unavailable."))
				break
			}
			res := inspectTargets(groups, lang, func(p guiProgress) {
				o.send("progress", map[string]any{"step": p.Step, "total": p.Total, "label": p.Label, "percent": p.Percent})
			})
			latest = &res
			o.result(res)
		case "run":
			latest = nil
			item, found := focusFindItem(backend.items(lang), req.ID)
			if !found {
				o.problem("unknown_id", focusText(lang, "Opção desconhecida.", "Unknown operation."))
				break
			}
			if (req.Winsock && req.ID != "19") || (len(req.StartupIDs) > 0 && req.ID != "14") || len(req.StartupIDs) > focusStartupLimit {
				o.problem("bad_options", focusText(lang, "Opções incompatíveis.", "Incompatible options."))
				break
			}
			options := guiOptions{Winsock: req.Winsock, StartupIDs: req.StartupIDs, Confirmed: req.Confirmed}
			if (item.Mutates || len(req.StartupIDs) > 0) && !req.Confirmed {
				o.problem("confirmation_required", focusText(lang, "Confirmação explícita necessária.", "Explicit confirmation required."))
				break
			}
			if guiRequiresAdmin(item, options) && !admin {
				o.problem("admin_required", focusText(lang, "Esta operação requer administrador.", "This operation requires administrator privileges."))
				break
			}
			if len(req.StartupIDs) > 0 {
				seen := map[string]bool{}
				valid := true
				for _, id := range req.StartupIDs {
					if !focusFingerprint.MatchString(id) || !startupSeen[id] || seen[id] {
						valid = false
						break
					}
					seen[id] = true
				}
				if !valid {
					o.problem("startup_preview_required", focusText(lang, "Reveja e seleccione as entradas no arranque novamente.", "Review and select the startup entries again."))
					break
				}
				// Any retry requires a fresh preview and selection.
				startupSeen = map[string]bool{}
			}
			options.Progress = func(p guiProgress) {
				percent := p.Percent
				if percent < 0 || percent > 100 {
					percent = -1
				}
				o.send("progress", map[string]any{"step": p.Step, "total": p.Total, "label": focusLimit(p.Label, 2048), "percent": percent})
			}
			// guiRun independently checks admin, options and explicit confirmation.
			// Failure to write a progress event never interrupts a running repair.
			res := backend.run(req.ID, lang, options)
			latest = &res
			o.result(res)
		case "export":
			// Do not execute tools, create directories, replace files, or accept
			// reports supplied by a client. Only the latest actual result.
			if latest == nil {
				o.send("export", map[string]any{"ok": false, "path": "", "error": "Nenhum resultado / No result"})
				break
			}
			err := focusReportPath(req.Path, req.Format)
			if err == nil {
				err = backend.save(req.Path, req.Format, *latest)
			}
			if err != nil {
				o.send("export", map[string]any{"ok": false, "path": "", "error": "Não foi possível guardar um novo relatório / Could not save a new report"})
			} else {
				o.send("export", map[string]any{"ok": true, "path": focusLimit(req.Path, 4096), "error": ""})
			}
		}
		if err := o.failed(); err != nil {
			return err
		}
	}
	if err := scanner.Err(); err != nil {
		o.problem("bad_frame", "Pedido demasiado grande ou ligação interrompida / Request too large or connection interrupted")
		if e := o.failed(); e != nil {
			return e
		}
		return fmt.Errorf("focus request read: %w", err)
	}
	return nil
}

func focusWorkerMain() {
	// GUI-subsystem binaries can inherit redirected OS handles from the parent.
	// If pipes are closed or invalid, exit without showing a separate window.
	if err := focusServe(os.Stdin, os.Stdout, realFocusBackend()); err != nil {
		os.Exit(1)
	}
}
