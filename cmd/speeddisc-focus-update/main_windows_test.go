//go:build windows

package main

import "testing"

func TestToolProcessLabels(t *testing.T) {
	for _, name := range []string{"SpeedDisc-Bambo.exe", "SPEEDDISC-BAMBO.EXE", "SpeedDisc-GUI.exe"} {
		if !toolName(name) {
			t.Errorf("missed %s", name)
		}
	}
	for _, name := range []string{"SpeedDisc-Focus-Update.exe", "SpeedDisc.exe", "other.exe", "SpeedDisc-GUI.exe.old"} {
		if toolName(name) {
			t.Errorf("unexpected match %s", name)
		}
	}
}
