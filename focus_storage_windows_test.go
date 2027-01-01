package main

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"
)

func TestFocusStorageSynthetic(t *testing.T) {
	root := t.TempDir()
	write := func(name, body string) {
		t.Helper()
		if e := os.WriteFile(filepath.Join(root, name), []byte(body), 0600); e != nil {
			t.Fatal(e)
		}
	}
	write("a.txt", "duplicate")
	write("b.txt", "duplicate")
	write("c.txt", "different")
	write("sample.png", "123456789012345")
	write(".hidden.txt", "duplicate")
	write("password.txt", "duplicate")
	result, err := focusStorageScan(root, nil)
	if err != nil {
		t.Fatal(err)
	}
	if result.ScannedFiles != 4 || result.ScannedBytes != 42 || result.Skipped != 2 {
		t.Fatalf("unexpected coverage files=%d bytes=%d skipped=%d", result.ScannedFiles, result.ScannedBytes, result.Skipped)
	}
	if len(result.Duplicates) != 1 || len(result.Duplicates[0].Files) != 2 || result.Duplicates[0].Bytes != 9 {
		t.Fatal("duplicate classification")
	}
	if !strings.HasSuffix(result.Largest[0].Path, "sample.png") {
		t.Fatal("largest file ordering")
	}
	if result.HashedBytes != 27 {
		t.Fatalf("hash accounting: %d", result.HashedBytes)
	}
	if result.Categories[0].Count != 3 || result.Categories[1].Count != 1 {
		t.Fatal("category totals")
	}
}
func TestFocusStorageLimits(t *testing.T) {
	root := t.TempDir()
	for _, name := range []string{"a.txt", "b.txt", "c.txt"} {
		if e := os.WriteFile(filepath.Join(root, name), []byte("same"), 0600); e != nil {
			t.Fatal(e)
		}
	}
	r, e := focusStorageScanLimits(root, nil, focusStorageLimits{time.Second * 3, 2, 4, 4, 10})
	if e != nil {
		t.Fatal(e)
	}
	if r.ScannedFiles > 2 || !r.Partial || !strings.Contains(r.Reason, "entry_limit") || r.HashedBytes > 4 || len(r.Duplicates) != 0 {
		t.Fatalf("limit failure")
	}
	if _, e = focusStorageScan(filepath.VolumeName(root)+string(filepath.Separator), nil); e == nil {
		t.Fatal("drive root accepted")
	}
	if _, e = focusStorageScan("relative", nil); e == nil {
		t.Fatal("relative accepted")
	}
}
func TestFocusStorageLinks(t *testing.T) {
	root := t.TempDir()
	if e := os.WriteFile(filepath.Join(root, "a.txt"), []byte("same"), 0600); e != nil {
		t.Fatal(e)
	}
	if e := os.Link(filepath.Join(root, "a.txt"), filepath.Join(root, "hard.txt")); e != nil {
		t.Skip("hard links unavailable")
	}
	r, e := focusStorageScan(root, nil)
	if e != nil {
		t.Fatal(e)
	}
	if len(r.Duplicates) > 0 {
		t.Fatal("hardlinks must not count as copies")
	}
}
func TestFocusHardwareRanges(t *testing.T) {
	r := focusHardware()
	if r.DiskHealthKnown {
		t.Fatal("must not infer SMART from capacity")
	}
	if r.MemoryKnown && (r.MemoryLoad > 100 || r.MemoryTotal < r.MemoryAvailable) {
		t.Fatal("memory range")
	}
	if r.DiskKnown && (r.DiskTotal == 0 || r.DiskFree > r.DiskTotal) {
		t.Fatal("disk range")
	}
	if r.BatteryPercent < -1 || r.BatteryPercent > 100 {
		t.Fatal("battery range")
	}
	if !r.BatteryPresent && r.BatteryPercent != -1 {
		t.Fatal("battery absent")
	}
}
