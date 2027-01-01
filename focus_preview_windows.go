//go:build windows && speeddiscgui

package main

import (
	"fmt"
	"io"
	"os"
	"path/filepath"
	"strings"
	"time"

	"github.com/danielcodemoz/speeddisc/internal/report"
)

type previewTarget struct {
	kind  CleanKind
	name  string
	roots []string
}

// Preview can only inspect the engine's own allow-listed locations. No path,
// administrator flag or confirmation is accepted from the UI.
func previewTargets(id string, lang Lang) []previewTarget {
	t := func(pt, en string) string { return guiText(lang, pt, en) }
	groups := []previewTarget{
		{CleanTemp, t("Temporários pessoais", "Your temporary files"), userTempTargets()},
		{CleanTemp, t("Temporários do Windows", "Windows temporary files"), []string{windowsTemp()}},
		{CleanWU, "Windows Update", []string{wuDownload()}},
		{CleanThumb, t("Miniaturas e ícones", "Thumbnails and icons"), []string{thumbDir()}},
		{CleanDO, "Delivery Optimization", []string{doCache()}},
		{CleanWER, t("Relatórios de erros", "Error reports"), werTargets()},
		{CleanBrowserCache, t("Caches dos navegadores", "Browser caches"), browserCachePaths()},
	}
	switch id {
	case "1":
		return groups[:4]
	case "2", "4":
		return groups[:6]
	case "5":
		return groups[:2]
	case "6":
		return groups[2:3]
	case "7":
		return groups[3:4]
	case "8":
		return groups[4:5]
	case "10":
		return groups[5:6]
	case "18":
		return groups[6:]
	}
	return nil
}

type previewCount struct {
	bytes            int64
	files, remaining int
	partial          bool
	deadline         time.Time
}

func (p *previewCount) expired() bool { return p.remaining <= 0 || time.Now().After(p.deadline) }
func (p *previewCount) walk(root string, kind CleanKind, depth int) {
	if root == "" || p.expired() || depth > 48 || !filepath.IsAbs(root) || strings.HasPrefix(root, `\\`) {
		p.partial = true
		return
	}
	firefox := kind == CleanBrowserCache && depth == 0 && strings.HasSuffix(normPath(root), "/mozilla/firefox/profiles")
	if depth == 0 && !firefox && AllowClean(kind, root) != nil {
		p.partial = true
		return
	}
	if _, err := os.Lstat(root); os.IsNotExist(err) {
		return
	}
	if unsafePathHasReparse(root, false) {
		p.partial = true
		return
	}
	dir, err := os.Open(root)
	if err != nil {
		p.partial = true
		return
	}
	defer dir.Close()
	for {
		entries, readErr := dir.ReadDir(128)
		for _, entry := range entries {
			if p.expired() {
				p.partial = true
				return
			}
			p.remaining--
			name := entry.Name()
			if entry.Type()&os.ModeSymlink != 0 || skipProtected(name) {
				continue
			}
			child := filepath.Join(root, name)
			if firefox {
				if entry.IsDir() {
					p.walk(filepath.Join(child, "cache2"), kind, 0)
				}
				continue
			}
			if entry.IsDir() {
				if kind != CleanThumb {
					p.walk(child, kind, depth+1)
				}
				continue
			}
			if kind == CleanThumb && !matchAny(name, thumbPatterns) {
				continue
			}
			info, err := entry.Info()
			if err != nil {
				p.partial = true
				continue
			}
			if !info.Mode().IsRegular() {
				continue
			}
			p.files++
			p.bytes += info.Size()
		}
		if readErr != nil {
			if readErr != io.EOF {
				p.partial = true
			}
			return
		}
	}
}
func previewBytes(n int64) string {
	if n < 1024 {
		return fmt.Sprintf("%d B", n)
	}
	size := float64(n) / 1024
	for _, unit := range []string{"KiB", "MiB", "GiB", "TiB"} {
		if size < 1024 || unit == "TiB" {
			return fmt.Sprintf("%.1f %s", size, unit)
		}
		size /= 1024
	}
	return ""
}

func inspectTargets(groups []previewTarget, lang Lang, progress func(guiProgress)) report.Result {
	start := time.Now()
	t := func(pt, en string) string { return guiText(lang, pt, en) }
	r := report.Result{Started: start, Lang: t("pt", "en"), Title: t("Espaço ocupado", "Space used"), Status: t("Análise concluída", "Scan complete")}
	var total int64
	var count int
	partial := false
	for i, group := range groups {
		progress(guiProgress{i + 1, len(groups), group.name, 100 * i / len(groups)})
		part := previewCount{remaining: 60000, deadline: start.Add(12 * time.Second)}
		seen := map[string]bool{}
		for _, root := range group.roots {
			key := normPath(root)
			if seen[key] {
				continue
			}
			seen[key] = true
			part.walk(root, group.kind, 0)
		}
		if len(group.roots) == 0 {
			part.partial = true
		}
		total += part.bytes
		count += part.files
		value := fmt.Sprintf("%s · %d %s", previewBytes(part.bytes), part.files, t("ficheiros", "files"))
		if part.partial {
			partial = true
			if part.files == 0 {
				value = t("Leitura incompleta", "Incomplete scan")
			} else {
				value += t(" · parcial", " · partial")
			}
		}
		r.Rows = append(r.Rows, report.Row{Label: group.name, Value: value})
	}
	r.Title = previewBytes(total) + t(" identificados", " found")
	if partial {
		r.Status = t("Análise parcial", "Partial scan")
		if count == 0 {
			r.Title = t("Sem estimativa", "No estimate")
		}
	}
	progress(guiProgress{len(groups), len(groups), r.Status, 100})
	r.Duration = time.Since(start)
	return r
}
