//go:build windows && speeddiscgui

package main

import (
	"os"
	"testing"
)

// Explicit, opt-in real-machine smoke. This only invokes the read-only
// operation, writes no report, and never prints machine or path details.
// Use only with the owner's permission; CI leaves it disabled.
func TestGUIReadOnlyInspectionOptIn(t *testing.T) {
	if os.Getenv("SPEEDDISC_QA_READONLY") != "1" {
		t.Skip("owner-authorized, opt-in read-only inspection only")
	}
	result := guiRun("3", LangEN, guiOptions{})
	if result.Status == "Not run" || result.Status == "Failed" || len(result.Rows) == 0 {
		t.Fatalf("read-only inspection status=%s, rows=%d", result.Status, len(result.Rows))
	}
	t.Logf("read-only inspection returned %d rows; status=%s; duration=%s", len(result.Rows), result.Status, result.Duration)
}
