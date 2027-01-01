package main

import (
	"path/filepath"
	"syscall"
	"unsafe"
)

type focusHardwareResult struct {
	MemoryTotal     uint64 `json:"memoryTotal"`
	MemoryAvailable uint64 `json:"memoryAvailable"`
	MemoryLoad      uint32 `json:"memoryLoad"`
	MemoryKnown     bool   `json:"memoryKnown"`
	DiskRoot        string `json:"diskRoot"`
	DiskTotal       uint64 `json:"diskTotal"`
	DiskFree        uint64 `json:"diskFree"`
	DiskKnown       bool   `json:"diskKnown"`
	BatteryKnown    bool   `json:"batteryKnown"`
	BatteryPresent  bool   `json:"batteryPresent"`
	BatteryPercent  int    `json:"batteryPercent"`
	BatteryCharging bool   `json:"batteryCharging"`
	PowerSource     string `json:"powerSource"`
	DiskHealthKnown bool   `json:"diskHealthKnown"`
}

var focusNativeKernel32 = syscall.NewLazyDLL("kernel32.dll")
var focusNativeGetDriveType = focusNativeKernel32.NewProc("GetDriveTypeW")
var focusNativeMemory = focusNativeKernel32.NewProc("GlobalMemoryStatusEx")
var focusNativeWindowsDir = focusNativeKernel32.NewProc("GetWindowsDirectoryW")
var focusNativeDisk = focusNativeKernel32.NewProc("GetDiskFreeSpaceExW")
var focusNativePower = focusNativeKernel32.NewProc("GetSystemPowerStatus")

type focusNativeMemoryStatus struct {
	Length, Load                                                                                         uint32
	TotalPhys, AvailPhys, TotalPageFile, AvailPageFile, TotalVirtual, AvailVirtual, AvailExtendedVirtual uint64
}
type focusNativePowerStatus struct {
	ACLineStatus, BatteryFlag, BatteryLifePercent, SystemStatusFlag uint8
	BatteryLifeTime, BatteryFullLifeTime                            uint32
}

// Public Windows telemetry only: memory and system-volume capacity, battery charge.
// Disk capacity is not SMART/physical health; never claim a healthy disk.
func focusHardware() focusHardwareResult {
	r := focusHardwareResult{BatteryPercent: -1, PowerSource: "unknown"}
	var mem focusNativeMemoryStatus
	mem.Length = uint32(unsafe.Sizeof(mem))
	if ok, _, _ := focusNativeMemory.Call(uintptr(unsafe.Pointer(&mem))); ok != 0 && mem.TotalPhys > 0 && mem.AvailPhys <= mem.TotalPhys && mem.Load <= 100 {
		r.MemoryKnown = true
		r.MemoryTotal = mem.TotalPhys
		r.MemoryAvailable = mem.AvailPhys
		r.MemoryLoad = mem.Load
	}
	dir := make([]uint16, 32768)
	if n, _, _ := focusNativeWindowsDir.Call(uintptr(unsafe.Pointer(&dir[0])), uintptr(len(dir))); n > 0 && n < uintptr(len(dir)) {
		vol := filepath.VolumeName(syscall.UTF16ToString(dir[:int(n)]))
		if len(vol) == 2 && vol[1] == ':' {
			root := vol + string(filepath.Separator)
			p, e := syscall.UTF16PtrFromString(root)
			if e == nil {
				var available, total, free uint64
				if ok, _, _ := focusNativeDisk.Call(uintptr(unsafe.Pointer(p)), uintptr(unsafe.Pointer(&available)), uintptr(unsafe.Pointer(&total)), uintptr(unsafe.Pointer(&free))); ok != 0 && total > 0 && free <= total {
					r.DiskRoot = root
					r.DiskKnown = true
					r.DiskTotal = total
					r.DiskFree = free
				}
			}
		}
	}
	var power focusNativePowerStatus
	if ok, _, _ := focusNativePower.Call(uintptr(unsafe.Pointer(&power))); ok != 0 {
		switch power.ACLineStatus {
		case 0:
			r.PowerSource = "battery"
		case 1:
			r.PowerSource = "ac"
		}
		if power.BatteryFlag != 255 {
			r.BatteryKnown = true
			r.BatteryPresent = power.BatteryFlag&128 == 0
			if r.BatteryPresent {
				r.BatteryCharging = power.BatteryFlag&8 != 0
				if power.BatteryLifePercent <= 100 {
					r.BatteryPercent = int(power.BatteryLifePercent)
				}
			}
		}
	}
	return r
}
