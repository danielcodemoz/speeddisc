//go:build windows && speeddiscgui

package main

import (
	"os"
	"path/filepath"
	"testing"
	"time"
)

func TestPreviewNeverAuthorizesChanges(t *testing.T) {
	for _, id := range []string{"1", "2", "4", "5", "6", "7", "8", "10", "18"} {
		if len(previewTargets(id, LangEN)) == 0 {
			t.Fatal(id)
		}
	}
	for _, id := range []string{"3", "11", "12", "13", "14", "15", "16", "17", "19", "01"} {
		if len(previewTargets(id, LangEN)) > 0 {
			t.Fatal(id)
		}
	}
	f := focusFixture{}
	for _, key := range []string{"path", "confirmed", "winsock", "startupIDs"} {
		if _, err := decodeFocusRequest([]byte(`{"action":"preview","id":"5","lang":"pt","` + key + `":null}`)); err == nil {
			t.Fatal(key)
		}
	}
	dir := t.TempDir()
	t.Setenv("LOCALAPPDATA", dir)
	thumb := filepath.Join(thumbDir(), "thumbcache_32.db")
	if err := os.MkdirAll(thumbDir(), 0700); err != nil {
		t.Fatal(err)
	}
	for _, file := range []string{thumb, filepath.Join(thumbDir(), "other.db")} {
		if err := os.WriteFile(file, []byte("test"), 0600); err != nil {
			t.Fatal(err)
		}
	}
	events := f.serve(t, `{"action":"preview","id":"7","lang":"en"}`)
	var done bool
	for _, e := range events {
		if e["event"] == "result" {
			done = true
			if e["title"] != "4 B found" || e["bytesFreed"] != float64(-1) {
				t.Fatal(e)
			}
		}
	}
	if !done || f.runs != 0 {
		t.Fatal(events)
	}
	if data, err := os.ReadFile(thumb); err != nil || string(data) != "test" {
		t.Fatal("preview changed contents")
	}
	limited := previewCount{remaining: 1, deadline: time.Now().Add(time.Minute)}
	limited.walk(thumbDir(), CleanThumb, 0)
	if !limited.partial {
		t.Fatal("incomplete result must be flagged")
	}
}
