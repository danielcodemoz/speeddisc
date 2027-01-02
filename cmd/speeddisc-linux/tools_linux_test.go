//go:build linux

package main

import (
	"context"
	"encoding/json"
	"os"
	"strings"
	"testing"
)

func TestCommandLibrary(t *testing.T) {
	seen := map[string]bool{}
	for _, cmd := range tools {
		if cmd.ID == "" || cmd.PT == "" || cmd.EN == "" || seen[cmd.ID] || seen[cmd.Command] || strings.ContainsAny(cmd.Command, ";|&$\n\r") {
			t.Fatal(cmd.ID)
		}
		seen[cmd.ID] = true
		seen[cmd.Command] = true
		if os.Getenv("SPEEDDISC_CI_LIVE") == "1" {
			res := runTool(context.Background(), cmd, "en")
			if (res.Status != "Completed" && res.Status != "Partial output") || len(res.Rows) != 1 || res.Rows[0].Value == "" {
				t.Errorf("%s: %s", cmd.ID, res.Status)
			}
		}
	}
	if len(tools) != 32 {
		t.Fatal(len(tools))
	}
	d := newTestDesk(false)
	for _, id := range []string{"cmd-unknown", "cmd-kernel -a", "cmd-space;id"} {
		if makeRequest(t, d, "POST", testPrefix+"api/run", `{"id":"`+id+`"}`, testHost, "", "127.0.0.1:1").Code != 404 {
			t.Fatal(id)
		}
	}
	if makeRequest(t, d, "POST", testPrefix+"api/run", `{"id":"cmd-space","args":["-a"]}`, testHost, "", "127.0.0.1:1").Code != 400 {
		t.Fatal("accepted custom args")
	}
	var b boundedText
	b.Write(make([]byte, 40000))
	if len(b.data) != 32768 || !b.cut {
		t.Fatal("unbounded output")
	}
}
func TestSettingsAndDemo(t *testing.T) {
	t.Setenv("XDG_CONFIG_HOME", t.TempDir())
	d := newTestDesk(false)
	post := func(b string) int {
		return makeRequest(t, d, "POST", testPrefix+"api/preferences", b, testHost, "", "127.0.0.1:1").Code
	}
	if post(`{"lang":"pt","theme":"dark","zoom":500}`) != 200 || post(`{"lang":"pt","theme":"dark","zoom":501}`) != 400 {
		t.Fatal("zoom")
	}
	var p preferences
	r := makeRequest(t, d, "GET", testPrefix+"api/preferences", "", testHost, "", "127.0.0.1:1")
	if json.Unmarshal(r.Body.Bytes(), &p) != nil || p.Zoom != 500 {
		t.Fatal("persistence")
	}
	d.demo = true
	if post(`{"lang":"pt","theme":"dark","zoom":60}`) == 200 {
		t.Fatal("demo must not write")
	}
}
