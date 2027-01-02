package main

import (
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"net/http"
	"net/url"
	"regexp"
	"strconv"
	"strings"
	"time"
)

const (
	repository       = "danielcodemoz/speeddisc"
	installerName    = "SpeedDisc-Setup-Focus.exe"
	focusPrefix      = "windows-focus-v"
	releaseAPI       = "https://api.github.com/repos/" + repository + "/releases?per_page=100"
	installedDefault = "0.3.3"
	maxMetadata      = 8 << 20
	maxInstaller     = 256 << 20
)

type version [3]uint32

var stablePattern = regexp.MustCompile("^(0|[1-9][0-9]{0,5})\\.(0|[1-9][0-9]{0,5})\\.(0|[1-9][0-9]{0,5})$")
var digestPattern = regexp.MustCompile("^sha256:[a-f0-9]{64}$")

func parseVersion(s string) (version, bool) {
	var v version
	if !stablePattern.MatchString(s) {
		return v, false
	}
	for i, p := range strings.Split(s, ".") {
		n, err := strconv.ParseUint(p, 10, 32)
		if err != nil {
			return version{}, false
		}
		v[i] = uint32(n)
	}
	return v, true
}
func (v version) newer(other version) bool {
	for i := range v {
		if v[i] != other[i] {
			return v[i] > other[i]
		}
	}
	return false
}

type asset struct {
	Name   string `json:"name"`
	Digest string `json:"digest"`
	Size   int64  `json:"size"`
	URL    string `json:"browser_download_url"`
}
type release struct {
	Tag        string  `json:"tag_name"`
	Draft      bool    `json:"draft"`
	Prerelease bool    `json:"prerelease"`
	Assets     []asset `json:"assets"`
}
type offer struct {
	Version string
	Asset   asset
}

func canonicalURL(tag string) string {
	return "https://github.com/" + repository + "/releases/download/" + tag + "/" + installerName
}
func validAsset(tag string, a asset) bool {
	return a.Name == installerName && a.Size > 100000 && a.Size <= maxInstaller &&
		digestPattern.MatchString(a.Digest) && a.URL == canonicalURL(tag)
}

// Accept exactly one unambiguous, verified Focus asset in a stable release.
// Other SpeedDisc releases (CLI, native GUI, RCs, drafts) are never eligible.
func choose(releases []release, installed string) (offer, error) {
	best, ok := parseVersion(installed)
	if !ok {
		return offer{}, errors.New("invalid installed SpeedDisc version")
	}
	var result offer
	for _, r := range releases {
		s, ok := strings.CutPrefix(r.Tag, focusPrefix)
		if !ok || r.Draft || r.Prerelease {
			continue
		}
		v, ok := parseVersion(s)
		if !ok || !v.newer(best) {
			continue
		}
		var candidate asset
		count := 0
		for _, a := range r.Assets {
			if a.Name != installerName {
				continue
			}
			count++
			candidate = a
		}
		if count != 1 || !validAsset(r.Tag, candidate) {
			continue
		}
		best = v
		result = offer{s, candidate}
	}
	return result, nil
}

func redirectAllowed(download bool, target *url.URL, previous int) bool {
	if !download || previous > 3 || target == nil || target.Scheme != "https" ||
		target.User != nil || target.Fragment != "" || target.Opaque != "" {
		return false
	}
	return target.Host == "release-assets.githubusercontent.com" || target.Host == "objects.githubusercontent.com"
}
func client(download bool) *http.Client {
	timeout := 20 * time.Second
	if download {
		timeout = 3 * time.Minute
	}
	transport := http.DefaultTransport.(*http.Transport).Clone()
	transport.DisableCompression = true
	return &http.Client{
		Transport: transport,
		Timeout:   timeout,
		CheckRedirect: func(req *http.Request, via []*http.Request) error {
			if !redirectAllowed(download, req.URL, len(via)) {
				return errors.New("unexpected release redirect")
			}
			return nil
		},
	}
}
func readBounded(c *http.Client, target string, download bool, limit int64, out io.Writer) error {
	if limit < 1 {
		return errors.New("invalid response limit")
	}
	req, err := http.NewRequest(http.MethodGet, target, nil)
	if err != nil {
		return err
	}
	req.Header.Set("User-Agent", "SpeedDisc-Focus-Updater")
	if !download {
		req.Header.Set("Accept", "application/vnd.github+json")
	}
	res, err := c.Do(req)
	if err != nil {
		return err
	}
	defer res.Body.Close()
	if res.StatusCode != http.StatusOK || res.ContentLength > limit ||
		(download && res.ContentLength >= 0 && res.ContentLength != limit) {
		return errors.New("unexpected response")
	}
	n, err := io.Copy(out, io.LimitReader(res.Body, limit+1))
	if err != nil {
		return err
	}
	if n > limit || (download && n != limit) {
		return errors.New("response size mismatch")
	}
	return nil
}

func check(c *http.Client, installed string) (offer, error) {
	var body strings.Builder
	if err := readBounded(c, releaseAPI, false, maxMetadata, &body); err != nil {
		return offer{}, err
	}
	var releases []release
	if err := json.Unmarshal([]byte(body.String()), &releases); err != nil {
		return offer{}, err
	}
	return choose(releases, installed)
}

// The caller supplies a fresh exclusive destination and controls its cleanup.
func writeVerified(c *http.Client, o offer, out io.Writer) error {
	if _, ok := parseVersion(o.Version); !ok || !validAsset(focusPrefix+o.Version, o.Asset) {
		return errors.New("invalid release asset")
	}
	hash := sha256.New()
	if err := readBounded(c, o.Asset.URL, true, o.Asset.Size, io.MultiWriter(out, hash)); err != nil {
		return err
	}
	if "sha256:"+hex.EncodeToString(hash.Sum(nil)) != o.Asset.Digest {
		return errors.New("release checksum mismatch")
	}
	return nil
}

func verifyFile(in io.Reader, a asset) error {
	hash := sha256.New()
	n, err := io.Copy(hash, io.LimitReader(in, a.Size+1))
	if err != nil {
		return err
	}
	if n != a.Size || "sha256:"+fmt.Sprintf("%x", hash.Sum(nil)) != a.Digest {
		return errors.New("installer changed")
	}
	return nil
}
