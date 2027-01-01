//go:build windows && speeddiscgui

package main

func init() {
	focusStorageHandler = func(path string, progress func(int, int, string, int)) (any, error) {
		return focusStorageScan(path, progress)
	}
	focusHardwareHandler = func() any { return focusHardware() }
}
