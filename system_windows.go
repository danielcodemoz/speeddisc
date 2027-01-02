//go:build windows

package main

import (
	"errors"
	"io"
	"os/exec"
	"path/filepath"
	"regexp"
	"strings"

	"golang.org/x/sys/windows"
)

func exitCode(err error) int {
	if err == nil {
		return 0
	}
	var ee *exec.ExitError
	if errors.As(err, &ee) {
		return ee.ExitCode()
	}
	return -1
}

// withoutParentConsole keeps helper tools off this console.
// Inheriting it lets PowerShell, SFC, and DISM resize the buffer, which makes Windows shrink the font.
func withoutParentConsole(cmd *exec.Cmd) {
	cmd.SysProcAttr = &windows.SysProcAttr{CreationFlags: windows.DETACHED_PROCESS}
}

func runCapture(name string, args ...string) (string, error) {
	cmd := exec.Command(name, args...)
	cmd.Stdin = nil
	withoutParentConsole(cmd)
	out, err := cmd.CombinedOutput()
	return string(out), err
}

func runScan(out io.Writer, label string, max int, paint func(string) string, working string, utf8 bool, actualPercent func(int), name string, args ...string) (int, string, *scanLine) {
	// The live row is drawn by setPercent. The filter must not also call show(),
	// or the spinner and the plain percent fight over the same row.
	live := startLive(out, label, working, "", max, paint, utf8)
	filt := newPercentFilter(nil)
	filt.onPercent = scanPercentSink(live.setPercent, actualPercent)
	code, err := runToolOutput(name, args, filt)
	filt.flush()
	live.stop()
	tail := clip(filt.rawText(), 240)
	if tail == "" && err != nil {
		tail = clip(err.Error(), 240)
	}
	if err != nil && code == 0 {
		code = -1
	}
	return code, tail, live.line
}

// Tee only validated numeric updates from the existing helper-output parser.
func scanPercentSink(console, notify func(int)) func(int) {
	return func(n int) {
		console(n)
		if notify != nil {
			notify(n)
		}
	}
}

var guidRe = regexp.MustCompile(`(?i)[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}`)

func firstGUID(s string) string {
	return guidRe.FindString(s)
}

const highPerformanceGUID = "8c5e7fda-e8bf-4a96-9a85-a6e23a8c635c"

func powercfg(args ...string) (string, error) {
	return runCapture(sysExe("powercfg.exe"), args...)
}

func activeSchemeHas(guid string) bool {
	out, err := powercfg("/getactivescheme")
	if err != nil {
		return false
	}
	return strings.Contains(strings.ToLower(out), strings.ToLower(guid))
}

func setHighPerformance() (string, error) {
	out, err := powercfg("/setactive", highPerformanceGUID)
	if err == nil && activeSchemeHas(highPerformanceGUID) {
		return highPerformanceGUID, nil
	}
	out2, err2 := powercfg("/duplicatescheme", highPerformanceGUID)
	guid := firstGUID(out2)
	detail := clip(strings.TrimSpace(out+" "+out2), 220)
	if err2 != nil || guid == "" {
		if err2 != nil && detail == "" {
			return "", err2
		}
		if detail == "" && err != nil {
			return "", err
		}
		if detail == "" {
			return "", ErrPowercfg
		}
		return "", errors.New(detail)
	}
	if _, err := powercfg("/setactive", guid); err != nil {
		return "", err
	}
	if !activeSchemeHas(guid) {
		return "", ErrScheme
	}
	return guid, nil
}

func createRestorePoint() error {
	ps := sysExe("WindowsPowerShell/v1.0/powershell.exe")
	out, err := runCapture(ps,
		"-NoProfile",
		"-NonInteractive",
		"-Command",
		"Checkpoint-Computer -Description 'SpeedDisc' -RestorePointType 'MODIFY_SETTINGS' -ErrorAction Stop -WarningAction Stop",
	)
	if err != nil {
		detail := clip(strings.TrimSpace(out), 220)
		if detail == "" {
			return err
		}
		return errors.New(detail)
	}
	return nil
}

func runSFC(out io.Writer, max int, paint func(string) string, working string, utf8 bool, actualPercent func(int)) (int, string, *scanLine) {
	return runScan(out, "SFC", max, paint, working, utf8, actualPercent, sysExe("sfc.exe"), "/scannow")
}

func runDISM(out io.Writer, max int, paint func(string) string, working string, utf8 bool, actualPercent func(int)) (int, string, *scanLine) {
	return runScan(out, "DISM", max, paint, working, utf8, actualPercent, sysExe("dism.exe"), "/Online", "/Cleanup-Image", "/RestoreHealth")
}

func runComponentCleanup(out io.Writer, max int, paint func(string) string, working string, utf8 bool, actualPercent func(int)) (int, string, *scanLine) {
	return runScan(out, "DISM", max, paint, working, utf8, actualPercent, sysExe("dism.exe"), "/Online", "/Cleanup-Image", "/StartComponentCleanup")
}

func getSystemDriveFree() (uint64, error) {
	disks, err := fixedDisks()
	if err != nil {
		return 0, err
	}
	if len(disks) == 0 {
		return 0, ErrNoDisk
	}
	systemDrive := strings.ToUpper(filepath.VolumeName(systemDriveRoot()))
	for _, d := range disks {
		if strings.ToUpper(d.Letter) == systemDrive {
			return d.Free, nil
		}
	}
	return 0, ErrNoDisk
}

func flushDNS() error {
	out, err := runCapture(sysExe("ipconfig.exe"), "/flushdns")
	if err != nil {
		detail := clip(strings.TrimSpace(out), 220)
		if detail == "" {
			return err
		}
		return errors.New(detail)
	}
	return nil
}

func resetWinsock() error {
	out, err := runCapture(sysExe("netsh.exe"), "winsock", "reset")
	if err != nil {
		detail := clip(strings.TrimSpace(out), 220)
		if detail == "" {
			return err
		}
		return errors.New(detail)
	}
	return nil
}

// systemDriveRoot derives the drive from the Windows directory without indexing
// short/invalid environment strings. A UNC path is not a local system drive.
func systemDriveRoot() string {
	volume := filepath.VolumeName(windowsRoot())
	if len(volume) == 2 && volume[1] == ':' &&
		((volume[0] >= 'A' && volume[0] <= 'Z') || (volume[0] >= 'a' && volume[0] <= 'z')) {
		return volume + `\`
	}
	return `C:\`
}
