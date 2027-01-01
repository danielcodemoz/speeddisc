//go:build windows

package main

import (
	"errors"
	"flag"
	"os"
	"path/filepath"
	"runtime"
	"strings"
	"syscall"
	"unsafe"
)

var (
	kernel32     = syscall.NewLazyDLL("kernel32.dll")
	user32       = syscall.NewLazyDLL("user32.dll")
	shell32      = syscall.NewLazyDLL("shell32.dll")
	createMutex  = kernel32.NewProc("CreateMutexW")
	closeHandle  = kernel32.NewProc("CloseHandle")
	snapshot     = kernel32.NewProc("CreateToolhelp32Snapshot")
	firstProcess = kernel32.NewProc("Process32FirstW")
	nextProcess  = kernel32.NewProc("Process32NextW")
	messageBox   = user32.NewProc("MessageBoxW")
	shellExecute = shell32.NewProc("ShellExecuteW")
)

const (
	info        = 0x40
	warning     = 0x30
	yesNo       = 0x104 // default No
	retryCancel = 0x105 // default Cancel
	idYes       = 6
	idRetry     = 4
)

type locale bool

func (l locale) text(pt, en string) string {
	if l {
		return en
	}
	return pt
}

func wide(s string) *uint16 { p, _ := syscall.UTF16PtrFromString(s); return p }
func prompt(text string, flags uintptr) uintptr {
	t, title := wide(text), wide("SpeedDisc Focus")
	result, _, _ := messageBox.Call(0, uintptr(unsafe.Pointer(t)), uintptr(unsafe.Pointer(title)), flags|0x10000)
	runtime.KeepAlive(t)
	runtime.KeepAlive(title)
	return result
}

// One updater per Windows session. Do not start a second network check.
func acquire() (uintptr, bool) {
	name := wide("Local\\DanielPro.SpeedDisc.Focus.Update")
	h, _, err := createMutex.Call(0, 0, uintptr(unsafe.Pointer(name)))
	runtime.KeepAlive(name)
	if h == 0 {
		return 0, false
	}
	if err == syscall.Errno(183) {
		closeHandle.Call(h)
		return 0, false
	}
	return h, true
}

type processEntry struct {
	Size            uint32
	Usage           uint32
	ProcessID       uint32
	DefaultHeap     uintptr
	ModuleID        uint32
	Threads         uint32
	ParentProcessID uint32
	Priority        int32
	Flags           uint32
	Exe             [260]uint16
}

func toolName(name string) bool {
	return strings.EqualFold(name, "SpeedDisc-Bambo.exe") || strings.EqualFold(name, "SpeedDisc-GUI.exe")
}

// A fresh local process snapshot. Names are compared only in memory; they
// are not logged or transmitted. Unknown/error state is not safe to install.
func toolsOpen() (bool, error) {
	h, _, e := snapshot.Call(0x2, 0) // TH32CS_SNAPPROCESS
	if h == ^uintptr(0) || h == 0 {
		return false, e
	}
	defer closeHandle.Call(h)
	var entry processEntry
	entry.Size = uint32(unsafe.Sizeof(entry))
	ok, _, e := firstProcess.Call(h, uintptr(unsafe.Pointer(&entry)))
	if ok == 0 {
		return false, e
	}
	for {
		if toolName(syscall.UTF16ToString(entry.Exe[:])) {
			return true, nil
		}
		ok, _, e = nextProcess.Call(h, uintptr(unsafe.Pointer(&entry)))
		if ok == 0 {
			if e == syscall.Errno(18) {
				return false, nil
			} // ERROR_NO_MORE_FILES
			return false, e
		}
	}
}

func verifyPath(path string, a asset) error {
	stat, err := os.Lstat(path)
	if err != nil {
		return err
	}
	if !stat.Mode().IsRegular() || stat.Size() != a.Size {
		return errors.New("unexpected installer file")
	}
	f, err := os.Open(path)
	if err != nil {
		return err
	}
	defer f.Close()
	return verifyFile(f, a)
}

func markInternet(file string) error {
	// Retain Mark of the Web and let Windows perform its normal protection
	// checks. If the filesystem cannot store an ADS, stop, do not launch.
	return os.WriteFile(file+":Zone.Identifier", []byte("[ZoneTransfer]\r\nZoneId=3\r\n"), 0600)
}

func prepare(o offer) (file string, dir string, err error) {
	dir, err = os.MkdirTemp("", "SpeedDisc-Focus-Update-")
	if err != nil {
		return
	}
	partial, final := filepath.Join(dir, installerName+".part"), filepath.Join(dir, installerName)
	committed := false
	defer func() {
		if !committed {
			_ = os.Remove(partial)
			_ = os.Remove(final)
			_ = os.Remove(dir)
		}
	}()
	f, err := os.OpenFile(partial, os.O_CREATE|os.O_EXCL|os.O_WRONLY, 0600)
	if err != nil {
		return "", dir, err
	}
	err = writeVerified(client(true), o, f)
	if err == nil {
		err = f.Sync()
	}
	closed := f.Close()
	if err == nil {
		err = closed
	}
	if err != nil {
		return "", dir, err
	}
	if _, err = os.Lstat(final); !os.IsNotExist(err) {
		return "", dir, errors.New("unexpected installer destination")
	}
	if err = os.Rename(partial, final); err != nil {
		return "", dir, err
	}
	if err = markInternet(final); err != nil {
		return "", dir, err
	}
	if err = verifyPath(final, o.Asset); err != nil {
		return "", dir, err
	}
	committed = true
	return final, dir, nil
}

func launchInstaller(file string) error {
	// Open normally through the Windows shell. No hidden launch, flags,
	// elevation request, silent options, or security-check overrides.
	verb, name, dir := wide("open"), wide(file), wide(filepath.Dir(file))
	result, _, _ := shellExecute.Call(0, uintptr(unsafe.Pointer(verb)), uintptr(unsafe.Pointer(name)), 0, uintptr(unsafe.Pointer(dir)), 1)
	runtime.KeepAlive(verb)
	runtime.KeepAlive(name)
	runtime.KeepAlive(dir)
	if result <= 32 {
		return errors.New("Windows did not open the installer")
	}
	return nil
}

func run() int {
	manual := flag.Bool("check", false, "check for a stable Focus update")
	quiet := flag.Bool("quiet", false, "remain silent when there is no available update or a network error")
	lang := flag.String("lang", "pt", "pt or en")
	installed := flag.String("version", installedDefault, "installed Focus stable version")
	flag.Parse()
	l := locale(*lang == "en")
	if *manual == *quiet || (*lang != "pt" && *lang != "en") || flag.NArg() != 0 {
		return 2
	}
	if _, ok := parseVersion(*installed); !ok {
		if *manual {
			prompt(l.text("Não foi possível identificar a versão instalada.", "Could not identify the installed version."), warning)
		}
		return 2
	}
	h, ok := acquire()
	if !ok {
		return 0
	}
	defer closeHandle.Call(h)
	o, err := check(client(false), *installed)
	if err != nil {
		if *manual {
			prompt(l.text("Não foi possível verificar as actualizações. A versão instalada foi mantida.", "Could not check for updates. The installed version was kept."), warning)
		}
		return 1
	}
	if o.Version == "" {
		if *manual {
			prompt(l.text("Não há uma versão estável do Focus mais recente.", "No newer stable Focus release is available."), info)
		}
		return 0
	}
	if prompt("SpeedDisc Focus "+o.Version+"\n\n"+l.text(
		"Está disponível uma nova versão estável. Descarregar do repositório oficial? O instalador será verificado e não será executado sem nova confirmação.",
		"A new stable version is available. Download from the official repository? The installer will be verified and will not run without another confirmation."), yesNo|info) != idYes {
		return 0
	}
	file, dir, err := prepare(o)
	if err != nil {
		prompt(l.text("A descarga ou verificação falhou. A versão instalada foi mantida.", "Download or verification failed. The installed version was kept."), warning)
		return 1
	}
	launched := false
	defer func() {
		if !launched {
			_ = os.Remove(file)
			_ = os.Remove(dir)
		}
		// After launch leave the verified EXE in the unique temporary
		// directory so Windows can use it; normal Temp cleanup can reclaim it.
	}()
	for {
		open, err := toolsOpen()
		if err != nil {
			prompt(l.text("Não foi possível confirmar que as ferramentas estão fechadas. A actualização foi cancelada.", "Could not confirm that the tools are closed. The update was cancelled."), warning)
			return 1
		}
		if !open {
			break
		}
		if prompt(l.text(
			"O instalador foi verificado. Termine qualquer trabalho e feche a janela Focus e as janelas das ferramentas SpeedDisc. Depois seleccione Repetir. Nada será fechado automaticamente.",
			"The installer has been verified. Finish any work and close Focus and the SpeedDisc tool windows. Then choose Retry. Nothing will be closed automatically."), retryCancel|info) != idRetry {
			return 0
		}
	}
	if prompt(l.text(
		"Abrir agora o instalador verificado? O Windows poderá apresentar as suas verificações normais de segurança. Complete a instalação na janela do Setup.",
		"Open the verified installer now? Windows may display its normal security checks. Complete the installation in the Setup window."), yesNo|info) != idYes {
		return 0
	}
	// Recheck immediately after consent, before handing off to the OS.
	open, err := toolsOpen()
	if err != nil || open || verifyPath(file, o.Asset) != nil || markInternet(file) != nil {
		prompt(l.text("A actualização não pôde avançar em segurança. Foi cancelada.", "The update could not proceed safely and was cancelled."), warning)
		return 1
	}
	if err := launchInstaller(file); err != nil {
		prompt(l.text("O Windows não abriu o instalador. A versão instalada foi mantida.", "Windows did not open the installer. The installed version was kept."), warning)
		return 1
	}
	launched = true
	return 0
}

func main() { os.Exit(run()) }
