package main

import (
	"crypto/sha256"
	"errors"
	"io"
	"os"
	"path/filepath"
	"sort"
	"strings"
	"syscall"
	"time"
	"unsafe"
)

type focusStorageCategory struct {
	Name  string `json:"name"`
	Bytes uint64 `json:"bytes"`
	Count int    `json:"count"`
}
type focusStorageFile struct {
	Path  string `json:"path"`
	Bytes uint64 `json:"bytes"`
}
type focusStorageDuplicate struct {
	Bytes uint64   `json:"bytes"`
	Files []string `json:"files"`
}
type focusStorageResult struct {
	Root            string                  `json:"root"`
	ScannedFiles    int                     `json:"scannedFiles"`
	ScannedBytes    uint64                  `json:"scannedBytes"`
	Skipped         int                     `json:"skipped"`
	Partial         bool                    `json:"partial"`
	Reason          string                  `json:"reason"`
	Categories      []focusStorageCategory  `json:"categories"`
	Largest         []focusStorageFile      `json:"largest"`
	Duplicates      []focusStorageDuplicate `json:"duplicates"`
	DuplicateGroups int                     `json:"duplicateGroups"`
	HashedBytes     uint64                  `json:"hashedBytes"`
}

type focusStorageLimits struct {
	duration                 time.Duration
	entries                  int
	hashBytes, hashFileBytes uint64
	hashFiles                int
}

func focusStorageScan(root string, progress func(int, int, string, int)) (focusStorageResult, error) {
	return focusStorageScanLimits(root, progress, focusStorageLimits{12 * time.Second, 50000, 512 << 20, 64 << 20, 250})
}

var focusStorageCategories = []string{"Documents", "Images", "Video", "Audio", "Archives", "Applications", "Code", "Other"}

var focusStorageExtensions = map[string]string{
	".pdf": "Documents", ".doc": "Documents", ".docx": "Documents", ".txt": "Documents", ".md": "Documents", ".rtf": "Documents", ".xls": "Documents", ".xlsx": "Documents", ".ppt": "Documents", ".pptx": "Documents", ".csv": "Documents", ".odt": "Documents", ".ods": "Documents", ".odp": "Documents",
	".png": "Images", ".jpg": "Images", ".jpeg": "Images", ".gif": "Images", ".webp": "Images", ".bmp": "Images", ".tif": "Images", ".tiff": "Images", ".svg": "Images", ".heic": "Images", ".ico": "Images",
	".mp4": "Video", ".mov": "Video", ".mkv": "Video", ".avi": "Video", ".webm": "Video", ".wmv": "Video",
	".mp3": "Audio", ".wav": "Audio", ".flac": "Audio", ".m4a": "Audio", ".aac": "Audio", ".ogg": "Audio",
	".zip": "Archives", ".rar": "Archives", ".7z": "Archives", ".tar": "Archives", ".gz": "Archives",
	".exe": "Applications", ".msi": "Applications", ".msix": "Applications", ".apk": "Applications",
	".go": "Code", ".py": "Code", ".js": "Code", ".ts": "Code", ".html": "Code", ".css": "Code", ".cpp": "Code", ".c": "Code", ".java": "Code", ".cs": "Code", ".rs": "Code",
}

func focusStorageCategoryFor(path string) string {
	if name, ok := focusStorageExtensions[strings.ToLower(filepath.Ext(path))]; ok {
		return name
	}
	return "Other"
}

func focusStorageExcluded(name string) bool {
	s := strings.ToLower(name)
	if strings.HasPrefix(s, ".") || strings.HasPrefix(s, "$") {
		return true
	}
	switch s {
	case "windows", "program files", "program files (x86)", "programdata", "appdata", "system volume information", "recovery", "credentials", "secrets", "passwords", "keystores", "node_modules", "private keys", "id_rsa", "id_ed25519":
		return true
	}
	for _, sensitive := range []string{"password", "passwd", "secret", "credential", "token", "keystore", "private_key", "private-key", "api_key", "api-key", "backup-pass", "restic-pass", "senha", "id_rsa", "id_ed25519"} {
		if strings.Contains(s, sensitive) {
			return true
		}
	}
	switch strings.ToLower(filepath.Ext(s)) {
	case ".env", ".key", ".pem", ".pfx", ".p12", ".kdbx", ".ppk", ".crt", ".cer", ".der", ".gpg", ".pgp":
		return true
	}
	return false
}

const focusStorageExcludedAttributes uint32 = 0x2 | 0x4 | 0x400 | 0x1000 | 0x40000 | 0x400000 // hidden, system, reparse, offline, recall on open/data access

func focusStorageAttributes(path string) (uint32, error) {
	p, err := syscall.UTF16PtrFromString(path)
	if err != nil {
		return 0, err
	}
	return syscall.GetFileAttributes(p)
}
func focusStorageSafePath(path string) bool {
	for cur := path; ; cur = filepath.Dir(cur) {
		if cur != filepath.VolumeName(cur)+string(filepath.Separator) && focusStorageExcluded(filepath.Base(cur)) {
			return false
		}
		a, err := focusStorageAttributes(cur)
		mask := focusStorageExcludedAttributes
		if cur == filepath.VolumeName(cur)+string(filepath.Separator) {
			mask &^= 0x2 | 0x4
		}
		if err != nil || a&mask != 0 {
			return false
		}
		if parent := filepath.Dir(cur); parent == cur {
			return true
		}
	}
}
func focusStorageRoot(root string) (string, error) {
	if strings.TrimSpace(root) == "" || !filepath.IsAbs(root) {
		return "", errors.New("select a local folder")
	}
	root = filepath.Clean(root)
	vol := filepath.VolumeName(root)
	if len(vol) != 2 || vol[1] != ':' || root == vol+string(filepath.Separator) || strings.Contains(root[2:], ":") {
		return "", errors.New("select a local folder, not a drive root or network location")
	}
	p, err := syscall.UTF16PtrFromString(vol + string(filepath.Separator))
	if err != nil {
		return "", err
	}
	drive, _, _ := focusNativeGetDriveType.Call(uintptr(unsafe.Pointer(p)))
	if drive != 2 && drive != 3 && drive != 6 {
		return "", errors.New("select a folder on a local drive")
	}
	if !focusStorageSafePath(root) {
		return "", errors.New("folder is protected, inaccessible or redirected")
	}
	info, err := os.Lstat(root)
	if err != nil || !info.IsDir() || info.Mode()&os.ModeSymlink != 0 {
		return "", errors.New("select an accessible local folder")
	}
	return root, nil
}

type focusStorageCandidate struct {
	path string
	info os.FileInfo
}

// Only hash selected document/media files. Skip scripts, executables and unknown data;
// no file content, digest or telemetry is exposed to the UI.
func focusStorageHashEligible(category string) bool {
	return category == "Documents" || category == "Images" || category == "Video" || category == "Audio" || category == "Archives"
}

func focusStorageDigest(c focusStorageCandidate, deadline time.Time, remaining uint64) ([32]byte, uint64, error) {
	var empty [32]byte
	if !focusStorageSafePath(c.path) || !time.Now().Before(deadline) {
		return empty, 0, errors.New("file unavailable")
	}
	current, err := os.Lstat(c.path)
	if err != nil || !os.SameFile(c.info, current) || current.Size() != c.info.Size() || !current.ModTime().Equal(c.info.ModTime()) {
		return empty, 0, errors.New("file changed")
	}
	p, err := syscall.UTF16PtrFromString(c.path)
	if err != nil {
		return empty, 0, err
	}
	// Do not follow a final-component junction/symlink, or share with writers.
	h, err := syscall.CreateFile(p, syscall.GENERIC_READ, syscall.FILE_SHARE_READ, nil, syscall.OPEN_EXISTING, 0x00200000|0x08000000, 0)
	if err != nil {
		return empty, 0, err
	}
	f := os.NewFile(uintptr(h), c.path)
	if f == nil {
		syscall.CloseHandle(h)
		return empty, 0, errors.New("file unavailable")
	}
	defer f.Close()
	var attrs syscall.ByHandleFileInformation
	if syscall.GetFileInformationByHandle(h, &attrs) != nil || attrs.FileAttributes&focusStorageExcludedAttributes != 0 || attrs.NumberOfLinks != 1 {
		return empty, 0, errors.New("file excluded")
	}
	opened, err := f.Stat()
	if err != nil || !opened.Mode().IsRegular() || !os.SameFile(current, opened) || opened.Size() != current.Size() || !opened.ModTime().Equal(current.ModTime()) || !focusStorageSafePath(c.path) {
		return empty, 0, errors.New("file changed")
	}
	hash := sha256.New()
	buf := make([]byte, 128<<10)
	var read uint64
	need := uint64(opened.Size())
	if need > remaining {
		return empty, 0, errors.New("hash budget")
	}
	for read < need {
		if !time.Now().Before(deadline) {
			return empty, read, errors.New("time budget")
		}
		next := uint64(len(buf))
		if next > need-read {
			next = need - read
		}
		n, readErr := f.Read(buf[:int(next)])
		read += uint64(n)
		if n > 0 {
			hash.Write(buf[:n])
		}
		if readErr != nil && !(readErr == io.EOF && read == need) {
			return empty, read, readErr
		}
		if n == 0 {
			return empty, read, io.ErrUnexpectedEOF
		}
	}
	again, err := f.Stat()
	if err != nil || again.Size() != opened.Size() || !again.ModTime().Equal(opened.ModTime()) || !focusStorageSafePath(c.path) {
		return empty, read, errors.New("file changed")
	}
	copy(empty[:], hash.Sum(nil))
	return empty, read, nil
}

func focusStorageScanLimits(root string, progress func(int, int, string, int), limits focusStorageLimits) (focusStorageResult, error) {
	r := focusStorageResult{Categories: make([]focusStorageCategory, 0, 8), Largest: make([]focusStorageFile, 0), Duplicates: make([]focusStorageDuplicate, 0)}
	var err error
	r.Root, err = focusStorageRoot(root)
	if err != nil {
		return r, err
	}
	deadline := time.Now().Add(limits.duration)
	reasons := map[string]bool{}
	mark := func(reason string) { reasons[reason] = true }
	cats := map[string]*focusStorageCategory{}
	for _, name := range focusStorageCategories {
		cats[name] = &focusStorageCategory{Name: name}
	}
	groups := map[uint64][]focusStorageCandidate{}
	entries := 0
	if progress != nil {
		progress(1, 2, "Scanning files", 0)
	}
	var scan func(string, int)
	scan = func(path string, depth int) {
		if !time.Now().Before(deadline) {
			mark("time_limit")
			return
		}
		if entries >= limits.entries {
			mark("entry_limit")
			return
		}
		if depth > 64 {
			mark("depth_limit")
			r.Skipped++
			return
		}
		if !focusStorageSafePath(path) {
			mark("excluded_entries")
			r.Skipped++
			return
		}
		f, err := os.Open(path)
		if err != nil {
			mark("inaccessible_entries")
			r.Skipped++
			return
		}
		defer f.Close()
		for {
			if !time.Now().Before(deadline) {
				mark("time_limit")
				return
			}
			if entries >= limits.entries {
				mark("entry_limit")
				return
			}
			batch, e := f.ReadDir(128)
			for _, entry := range batch {
				if !time.Now().Before(deadline) {
					mark("time_limit")
					return
				}
				if entries >= limits.entries {
					mark("entry_limit")
					return
				}
				entries++
				if focusStorageExcluded(entry.Name()) {
					r.Skipped++
					mark("excluded_entries")
					continue
				}
				child := filepath.Join(path, entry.Name())
				attr, ae := focusStorageAttributes(child)
				if ae != nil || attr&focusStorageExcludedAttributes != 0 || entry.Type()&os.ModeSymlink != 0 {
					r.Skipped++
					mark("excluded_entries")
					continue
				}
				info, ie := entry.Info()
				if ie != nil {
					r.Skipped++
					mark("inaccessible_entries")
					continue
				}
				if info.IsDir() {
					scan(child, depth+1)
					continue
				}
				if !info.Mode().IsRegular() || info.Size() < 0 {
					r.Skipped++
					mark("excluded_entries")
					continue
				}
				size := uint64(info.Size())
				category := focusStorageCategoryFor(child)
				cats[category].Bytes += size
				cats[category].Count++
				r.ScannedFiles++
				r.ScannedBytes += size
				r.Largest = append(r.Largest, focusStorageFile{child, size})
				sort.Slice(r.Largest, func(i, j int) bool {
					if r.Largest[i].Bytes == r.Largest[j].Bytes {
						return r.Largest[i].Path < r.Largest[j].Path
					}
					return r.Largest[i].Bytes > r.Largest[j].Bytes
				})
				if len(r.Largest) > 20 {
					r.Largest = r.Largest[:20]
				}
				if size > 0 && focusStorageHashEligible(category) {
					groups[size] = append(groups[size], focusStorageCandidate{child, info})
				}
				if progress != nil && entries%256 == 0 {
					progress(1, 2, "Scanning files", int(float64(entries)/float64(limits.entries)*49))
				}
			}
			if e == io.EOF {
				return
			}
			if e != nil {
				mark("inaccessible_entries")
				r.Skipped++
				return
			}
		}
	}
	scan(r.Root, 0)
	for _, name := range focusStorageCategories {
		r.Categories = append(r.Categories, *cats[name])
	}
	if progress != nil {
		progress(2, 2, "Verifying duplicates", 50)
	}
	sizes := make([]uint64, 0, len(groups))
	for size, items := range groups {
		if len(items) > 1 {
			sizes = append(sizes, size)
		}
	}
	sort.Slice(sizes, func(i, j int) bool { return sizes[i] > sizes[j] })
	hashFiles := 0
	for _, size := range sizes {
		if !time.Now().Before(deadline) {
			mark("time_limit")
			break
		}
		if size > limits.hashFileBytes {
			mark("hash_budget")
			continue
		}
		matches := map[[32]byte][]string{}
		for _, c := range groups[size] {
			if !time.Now().Before(deadline) {
				mark("time_limit")
				break
			}
			if hashFiles >= limits.hashFiles || size > limits.hashBytes-r.HashedBytes {
				mark("hash_budget")
				break
			}
			hashFiles++
			h, n, e := focusStorageDigest(c, deadline, limits.hashBytes-r.HashedBytes)
			r.HashedBytes += n
			if e != nil {
				mark("hash_unavailable")
				continue
			}
			matches[h] = append(matches[h], c.path)
			if progress != nil && hashFiles%8 == 0 {
				progress(2, 2, "Verifying duplicates", 50+int(float64(hashFiles)/float64(limits.hashFiles)*49))
			}
		}
		for _, paths := range matches {
			if len(paths) < 2 {
				continue
			}
			r.DuplicateGroups++
			sort.Strings(paths)
			if len(paths) > 12 {
				paths = paths[:12]
				mark("result_limit")
			}
			r.Duplicates = append(r.Duplicates, focusStorageDuplicate{size, paths})
		}
	}
	sort.Slice(r.Duplicates, func(i, j int) bool {
		if r.Duplicates[i].Bytes == r.Duplicates[j].Bytes {
			return r.Duplicates[i].Files[0] < r.Duplicates[j].Files[0]
		}
		return r.Duplicates[i].Bytes > r.Duplicates[j].Bytes
	})
	if len(r.Duplicates) > 20 {
		r.Duplicates = r.Duplicates[:20]
		mark("result_limit")
	}
	if len(reasons) > 0 {
		r.Partial = true
		keys := make([]string, 0, len(reasons))
		for key := range reasons {
			keys = append(keys, key)
		}
		sort.Strings(keys)
		r.Reason = strings.Join(keys, ",")
	}
	if progress != nil {
		progress(2, 2, "Storage analysis complete", 100)
	}
	return r, nil
}
