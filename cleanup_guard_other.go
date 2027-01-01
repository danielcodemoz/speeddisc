//go:build !windows

package main

import "path/filepath"

func cleanupPathUnsafe(path string) bool {
	absolute, err := filepath.Abs(path)
	if err != nil {
		return true
	}
	resolved, err := filepath.EvalSymlinks(absolute)
	return err != nil || filepath.Clean(resolved) != filepath.Clean(absolute)
}
