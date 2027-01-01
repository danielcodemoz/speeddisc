//go:build windows

package main

import (
	"errors"
	"os"
	"os/exec"
	"path/filepath"
	"testing"
)

// Junctions can be created without changing the account's symlink privilege.
// Everything created, scanned or removed is under t.TempDir.
func TestCleanupRejectsWindowsJunctions(t *testing.T) {
	base := t.TempDir()
	root := filepath.Join(base, "root")
	outside := filepath.Join(base, "outside")
	for _, p := range []string{root, outside} {
		if err := os.Mkdir(p, 0700); err != nil {
			t.Fatal(err)
		}
	}
	keep := filepath.Join(outside, "keep.txt")
	if err := os.WriteFile(keep, []byte("preserve"), 0600); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(root, "remove.txt"), []byte("abc"), 0600); err != nil {
		t.Fatal(err)
	}
	junction := filepath.Join(root, "junction")
	output, err := exec.Command(sysExe("cmd.exe"), "/d", "/c", "mklink", "/J", junction, outside).CombinedOutput()
	if err != nil {
		t.Fatalf("synthetic junction setup: %v %s", err, output)
	}
	t.Cleanup(func() { _ = os.Remove(junction) })
	if _, err := cleanTree(junction); !errors.Is(err, ErrSymlink) {
		t.Fatalf("root guard: %v", err)
	}
	if _, err := measureTree(junction); !errors.Is(err, ErrSymlink) {
		t.Fatalf("measurement guard: %v", err)
	}
	if n, err := measureTree(root); err != nil || n != 3 {
		t.Fatalf("measurement: %d %v", n, err)
	}
	st, err := cleanTree(root)
	if err != nil || st.Removed != 1 || st.Freed != 3 {
		t.Fatalf("clean: %+v %v", st, err)
	}
	if data, err := os.ReadFile(keep); err != nil || string(data) != "preserve" {
		t.Fatalf("outside fixture changed: %v", err)
	}
	if _, err := os.Lstat(junction); err != nil {
		t.Fatalf("junction unexpectedly removed: %v", err)
	}
}
