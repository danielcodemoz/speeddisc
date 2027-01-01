//go:build windows

package main

// Reuse the existing conservative, ancestor-aware Windows reparse guard.
func cleanupPathUnsafe(path string) bool { return unsafePathHasReparse(path, false) }
