//go:build windows && speeddiscgui

package main

import (
	"bytes"
	"encoding/json"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"

	"github.com/danielcodemoz/speeddisc/internal/report"
)

type focusFixture struct {
	runs    int
	admin   bool
	options guiOptions
	result  report.Result
}

func (f *focusFixture) backend() focusBackend {
	return focusBackend{admin: func() bool { return f.admin }, items: guiItems,
		run: func(id string, lang Lang, o guiOptions) report.Result {
			f.runs++
			f.options = o
			o.Progress(guiProgress{Step: 1, Total: 2, Label: "Real fixture step", Percent: -1})
			o.Progress(guiProgress{Step: 2, Total: 2, Label: "Measured fixture step", Percent: 42})
			return f.result
		},
		startup: func(lang Lang) ([]guiStartupItem, []string) {
			return []guiStartupItem{{ID: strings.Repeat("a", 64), Name: "fixture", Detail: "synthetic value", CanDisable: true},
				{ID: strings.Repeat("b", 64), Name: "blocked fixture"}}, []string{"synthetic warning"}
		},
		save: report.Save,
	}
}
func (f *focusFixture) serve(t *testing.T, requests ...any) []map[string]any {
	t.Helper()
	var in, out bytes.Buffer
	enc := json.NewEncoder(&in)
	for _, r := range requests {
		if raw, ok := r.(string); ok {
			in.WriteString(raw + "\n")
		} else if err := enc.Encode(r); err != nil {
			t.Fatal(err)
		}
	}
	if err := focusServe(&in, &out, f.backend()); err != nil {
		t.Fatal(err)
	}
	dec := json.NewDecoder(&out)
	var events []map[string]any
	for dec.More() {
		var event map[string]any
		if err := dec.Decode(&event); err != nil {
			t.Fatal(err)
		}
		events = append(events, event)
	}
	return events
}
func focusRequestRun(id string, o map[string]any) map[string]any {
	r := map[string]any{"action": "run", "id": id, "lang": "en", "confirmed": false, "winsock": false, "startupIDs": []string{}}
	for k, v := range o {
		r[k] = v
	}
	return r
}
func TestFocusWorkerRejectionIsNonMutating(t *testing.T) {
	f := focusFixture{}
	events := f.serve(t, focusRequestRun("unknown", nil), focusRequestRun("5", nil),
		focusRequestRun("5", map[string]any{"confirmed": true}),
		focusRequestRun("3", map[string]any{"winsock": true}),
		focusRequestRun("14", map[string]any{"confirmed": true, "startupIDs": []string{strings.Repeat("a", 64)}}),
		`{"action":"run","id":"3","lang":"en","confirmed":true,"confirmed":false}`,
		`{"action":"run","id":3,"lang":"en"}`,
		`{"action":"run","id":"3","lang":"en","confirmed":null}`,
		`{"action":"startup","lang":"en","confirmed":true}`,
		`{"action":"run","id":"3","lang":"xx"}`,
		`{"action":"quit"}`)
	if f.runs != 0 {
		t.Fatalf("backend unexpectedly called %d times", f.runs)
	}
	if events[0]["event"] != "ready" || events[0]["admin"] != false || events[0]["protocol"] != float64(1) {
		t.Fatalf("invalid ready: %v", events[0])
	}
	for i, code := range []string{"unknown_id", "confirmation_required", "admin_required", "bad_options", "admin_required", "bad_request", "bad_request", "bad_request", "bad_request", "bad_language"} {
		if events[i+1]["event"] != "error" || events[i+1]["code"] != code {
			t.Fatalf("event %d got %#v, expected %s", i+1, events[i+1], code)
		}
	}
	if events[len(events)-1]["event"] != "bye" {
		t.Fatal("no bye")
	}
}
func TestFocusWorkerStartupRequiresFreshPreview(t *testing.T) {
	f := focusFixture{admin: true, result: report.Result{Title: "fixture", Status: "Completed", Lang: "en"}}
	id := strings.Repeat("a", 64)
	req := focusRequestRun("14", map[string]any{"confirmed": true, "startupIDs": []string{id}})
	events := f.serve(t, req, map[string]any{"action": "startup", "lang": "en"},
		focusRequestRun("14", map[string]any{"confirmed": true, "startupIDs": []string{strings.Repeat("b", 64)}}),
		req, req)
	if f.runs != 1 || len(f.options.StartupIDs) != 1 || f.options.StartupIDs[0] != id {
		t.Fatalf("invalid selection execution %#v", f)
	}
	if events[1]["code"] != "startup_preview_required" || events[2]["event"] != "startup" || events[3]["code"] != "startup_preview_required" ||
		events[6]["event"] != "result" || events[7]["code"] != "startup_preview_required" {
		t.Fatalf("invalid preview or retry guards %#v", events)
	}
}
func TestFocusWorkerResultAndExclusiveExport(t *testing.T) {
	dir := t.TempDir()
	txt := filepath.Join(dir, "fixture.txt")
	pdf := filepath.Join(dir, "fixture.pdf")
	f := focusFixture{result: report.Result{Title: "Synthetic \"report\"", Status: "Completed with issues", Lang: "en", Started: time.Date(2026, 1, 1, 0, 0, 0, 0, time.UTC), Duration: 1234 * time.Millisecond,
		Rows: []report.Row{{Label: "Note", Value: "One\nTwo ü"}}}}
	export := func(format, path string) map[string]any {
		return map[string]any{"action": "export", "format": format, "path": path}
	}
	ev := f.serve(t, export("txt", txt), focusRequestRun("3", nil), export("txt", txt),
		export("txt", txt), export("pdf", pdf), export("txt", filepath.Join(dir, "NUL.txt")),
		export("txt", filepath.Join(dir, "wrong.ext")), export("txt", filepath.Join(dir, "target.txt")+":stream.txt"),
		map[string]any{"action": "catalog", "lang": "en"}, map[string]any{"action": "quit"})
	if f.runs != 1 || ev[1]["ok"] != false || ev[2]["percent"] != float64(-1) || ev[3]["percent"] != float64(42) {
		t.Fatalf("unexpected progress and pre-result export %#v", ev)
	}
	if ev[4]["event"] != "result" || ev[4]["durationMS"] != float64(1234) || ev[4]["rowsOmitted"] != float64(0) {
		t.Fatalf("unexpected result %#v", ev[4])
	}
	for i, want := range map[int]bool{5: true, 6: false, 7: true, 8: false, 9: false, 10: false} {
		if ev[i]["event"] != "export" || ev[i]["ok"] != want {
			t.Fatalf("export event %d = %v", i, ev[i])
		}
	}
	data, err := os.ReadFile(txt)
	if err != nil || !bytes.Contains(data, []byte("Synthetic \"report\"")) {
		t.Fatalf("TXT content missing: %v", err)
	}
	data, err = os.ReadFile(pdf)
	if err != nil || !bytes.HasPrefix(data, []byte("%PDF-")) {
		t.Fatalf("PDF invalid: %v", err)
	}
	items, ok := ev[11]["items"].([]any)
	if !ok || len(items) != 19 {
		t.Fatalf("catalog invalid %#v", ev[11])
	}
	// Full backend result is retained, but displayed data is clipped at bounds.
	f.result.Rows = nil
	for i := 0; i < focusRowsLimit+8; i++ {
		f.result.Rows = append(f.result.Rows, report.Row{Label: "fixture", Value: strings.Repeat("é", 2000)})
	}
	ev = f.serve(t, focusRequestRun("3", nil))
	if ev[3]["rowsOmitted"] != float64(8) || len(ev[3]["rows"].([]any)) != focusRowsLimit {
		t.Fatal("row bounds missing")
	}
}
func TestFocusWorkerOversizeFrameAndUTF8(t *testing.T) {
	f := focusFixture{}
	var out bytes.Buffer
	err := focusServe(strings.NewReader(strings.Repeat("x", focusMaxRequest+10)+"\n"), &out, f.backend())
	if err == nil || !strings.Contains(out.String(), "bad_frame") || f.runs != 0 {
		t.Fatalf("oversize request result %v", err)
	}
	// Long UTF8 string truncated only at character boundary.
	s := focusLimit(strings.Repeat("é", 3000), 2048)
	if len(s) > 2048 || !json.Valid([]byte(`"`+s+`"`)) {
		t.Fatal("invalid UTF8 clipping")
	}
}

func TestFocusWorkerKnownCleanedBytes(t *testing.T) {
	clean := func(n size) msg { return msg{"done_clean", []any{"fixture", 1, n, 0}} }
	delta := msg{"disk_summary", []any{"ignored", size(999999)}}
	n := guiKnownCleanedBytes([]msg{clean(17), delta, clean(23)})
	if n == nil || *n != 40 {
		t.Fatalf("verified sums wrong: %v", n)
	}
	n = guiKnownCleanedBytes([]msg{clean(0)})
	if n == nil || *n != 0 {
		t.Fatal("verified zero lost")
	}
	for _, lines := range [][]msg{{delta}, {clean(-1)}, {{"done_clean", []any{1, 2, int64(7)}}}, {clean(size(^uint64(0) >> 1)), clean(1)}} {
		if guiKnownCleanedBytes(lines) != nil {
			t.Fatalf("unexpected known result from %#v", lines)
		}
	}
	f := focusFixture{result: report.Result{Title: "fixture", Status: "Completed", Lang: "en"}}
	ev := f.serve(t, focusRequestRun("3", nil))
	if ev[3]["bytesFreed"] != float64(-1) {
		t.Fatal("unknown bytes must be -1")
	}
	f.result.BytesFreed = n
	ev = f.serve(t, focusRequestRun("3", nil))
	if ev[3]["bytesFreed"] != float64(0) {
		t.Fatal("verified zero must be labelled 0")
	}
	f.result.BytesFreed = guiKnownCleanedBytes([]msg{clean(40)})
	ev = f.serve(t, focusRequestRun("3", nil))
	if ev[3]["bytesFreed"] != float64(40) {
		t.Fatal("verified sum must be present")
	}
}

func TestFocusPermissionsAcrossCatalogue(t *testing.T) {
	items := guiItems(LangEN)
	if len(items) != 19 {
		t.Fatal(len(items))
	}
	seen := map[string]bool{}
	for _, item := range items {
		if seen[item.ID] {
			t.Fatal("Duplicate operation", item.ID)
		}
		seen[item.ID] = true
		read := item.ID == "3" || item.ID == "14" || item.ID == "15" || item.ID == "17"
		needs := !read && item.ID != "7" && item.ID != "18"
		for _, lang := range []string{"pt", "en"} {
			for _, admin := range []bool{false, true} {
				for _, confirm := range []bool{false, true} {
					f := focusFixture{admin: admin}
					f.serve(t, focusRequestRun(item.ID, map[string]any{"lang": lang, "confirmed": confirm}))
					want := 0
					if (confirm || read) && (admin || !needs) {
						want = 1
					}
					if f.runs != want {
						t.Fatalf("operation %s %s admin=%t confirmed=%t got %d want %d", item.ID, lang, admin, confirm, f.runs, want)
					}
				}
			}
		}
	}
}
