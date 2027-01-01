package main

import (
	"bytes"
	"crypto/sha256"
	"fmt"
	"io"
	"net/http"
	"net/url"
	"strings"
	"testing"
)

func validFixture(v string, payload []byte) release {
	return release{Tag: focusPrefix + v, Assets: []asset{{
		Name:   installerName,
		Digest: fmt.Sprintf("sha256:%x", sha256.Sum256(payload)),
		Size:   int64(len(payload)),
		URL:    canonicalURL(focusPrefix + v),
	}}}
}
func TestChooseFocusOnly(t *testing.T) {
	body := bytes.Repeat([]byte("fixture"), 20000)
	older := validFixture("0.1.9", body)
	equal := validFixture("0.2.0", body)
	newest := validFixture("0.3.0", body)
	nearer := validFixture("0.2.9", body)
	rc := validFixture("0.4.0-rc.1", body)
	draft := validFixture("0.5.0", body)
	draft.Draft = true
	pre := validFixture("0.6.0", body)
	pre.Prerelease = true
	native := validFixture("0.7.0", body)
	native.Tag = "windows-gui-v0.7.0"
	malformed := validFixture("01.8.0", body)
	got, err := choose([]release{older, equal, newest, nearer, rc, draft, pre, native, malformed}, "0.2.0")
	if err != nil || got.Version != "0.3.0" {
		t.Fatalf("got %+v, %v", got, err)
	}
	got, err = choose([]release{equal, older, rc, draft, pre, native, malformed}, "0.2.0")
	if err != nil || got.Version != "" {
		t.Fatalf("unexpected update %+v, %v", got, err)
	}
	if _, err = choose(nil, "0.2.0-preview"); err == nil {
		t.Fatal("invalid baseline accepted")
	}
}

func TestChooseRejectsBadAssets(t *testing.T) {
	data := bytes.Repeat([]byte{1}, 120000)
	cases := []struct {
		name   string
		mutate func(*release)
	}{
		{"bad url", func(r *release) { r.Assets[0].URL = "https://example.invalid/" + installerName }},
		{"bad digest", func(r *release) { r.Assets[0].Digest = "sha256:foo" }},
		{"missing digest", func(r *release) { r.Assets[0].Digest = "" }},
		{"size small", func(r *release) { r.Assets[0].Size = 12 }},
		{"size huge", func(r *release) { r.Assets[0].Size = maxInstaller + 1 }},
		{"wrong name", func(r *release) { r.Assets[0].Name = "SpeedDisc-GUI.exe" }},
		{"duplicate", func(r *release) { r.Assets = append(r.Assets, r.Assets[0]) }},
		{"non https", func(r *release) { r.Assets[0].URL = strings.Replace(r.Assets[0].URL, "https:", "http:", 1) }},
		{"different repo", func(r *release) { r.Assets[0].URL = strings.Replace(r.Assets[0].URL, repository, "other/speeddisc", 1) }},
	}
	for _, tc := range cases {
		t.Run(tc.name, func(t *testing.T) {
			r := validFixture("0.2.1", data)
			tc.mutate(&r)
			got, err := choose([]release{r}, "0.2.0")
			if err != nil || got.Version != "" {
				t.Fatalf("accepted %+v, %v", got, err)
			}
		})
	}
}

func TestRedirectAllowlist(t *testing.T) {
	cases := []struct {
		raw      string
		download bool
		n        int
		want     bool
	}{
		{"https://release-assets.githubusercontent.com/abc?key=fixture", true, 1, true},
		{"https://objects.githubusercontent.com/abc", true, 3, true},
		{"https://objects.githubusercontent.com/abc", false, 1, false},
		{"https://objects.githubusercontent.com/abc", true, 4, false},
		{"http://objects.githubusercontent.com/abc", true, 1, false},
		{"https://objects.githubusercontent.com:444/abc", true, 1, false},
		{"https://objects.githubusercontent.com.evil.invalid/abc", true, 1, false},
		{"https://user@objects.githubusercontent.com/abc", true, 1, false},
		{"https://objects.githubusercontent.com/abc#fragment", true, 1, false},
	}
	for _, tc := range cases {
		u, err := url.Parse(tc.raw)
		if err != nil {
			t.Fatal(err)
		}
		if got := redirectAllowed(tc.download, u, tc.n); got != tc.want {
			t.Fatalf("%s: %v", tc.raw, got)
		}
	}
}

type roundTrip func(*http.Request) (*http.Response, error)

func (f roundTrip) RoundTrip(r *http.Request) (*http.Response, error) { return f(r) }

func fakeClient(t *testing.T, target string, data []byte, length int64, status int) *http.Client {
	t.Helper()
	return &http.Client{Transport: roundTrip(func(r *http.Request) (*http.Response, error) {
		if r.URL.String() != target || r.Method != http.MethodGet || r.Header.Get("Authorization") != "" {
			t.Fatalf("unexpected request %v", r)
		}
		return &http.Response{StatusCode: status, ContentLength: length, Body: io.NopCloser(bytes.NewReader(data)), Header: make(http.Header)}, nil
	})}
}

func TestVerifiedDownloads(t *testing.T) {
	data := bytes.Repeat([]byte{2}, 120000)
	r := validFixture("0.2.1", data)
	o := offer{"0.2.1", r.Assets[0]}
	var dst bytes.Buffer
	if err := writeVerified(fakeClient(t, o.Asset.URL, data, int64(len(data)), 200), o, &dst); err != nil || !bytes.Equal(dst.Bytes(), data) {
		t.Fatalf("valid: %v", err)
	}
	cases := []struct {
		name   string
		data   []byte
		length int64
		code   int
	}{
		{"wrong digest", bytes.Repeat([]byte{3}, len(data)), int64(len(data)), 200},
		{"short declared", data[:len(data)-1], int64(len(data) - 1), 200},
		{"short stream", data[:len(data)-1], -1, 200},
		{"overlong stream", append(append([]byte{}, data...), 0), -1, 200},
		{"wrong status", data, int64(len(data)), 404},
	}
	for _, tc := range cases {
		t.Run(tc.name, func(t *testing.T) {
			dst.Reset()
			if err := writeVerified(fakeClient(t, o.Asset.URL, tc.data, tc.length, tc.code), o, &dst); err == nil {
				t.Fatal("accepted damaged download")
			}
		})
	}
	if err := verifyFile(bytes.NewReader(data), o.Asset); err != nil {
		t.Fatal(err)
	}
	if err := verifyFile(bytes.NewReader(append(append([]byte{}, data...), 0)), o.Asset); err == nil {
		t.Fatal("changed installer accepted")
	}
}

func TestCheckMetadataBounds(t *testing.T) {
	if _, err := check(fakeClient(t, releaseAPI, []byte("not json"), -1, 200), "0.2.0"); err == nil {
		t.Fatal("invalid json accepted")
	}
	if _, err := check(fakeClient(t, releaseAPI, []byte("[]"), maxMetadata+1, 200), "0.2.0"); err == nil {
		t.Fatal("unbounded metadata accepted")
	}
	if o, err := check(fakeClient(t, releaseAPI, []byte("[]"), 2, 200), "0.2.0"); err != nil || o.Version != "" {
		t.Fatalf("empty stable list: %v, %v", o, err)
	}
}

func TestSpeedDiscVersionTransition(t *testing.T) {
	body := bytes.Repeat([]byte("fixture"), 20000)
	previous := validFixture("0.3.0", body)
	current := validFixture("0.3.1", body)
	next := validFixture("0.3.2", body)
	got, err := choose([]release{previous, current}, "0.3.0")
	if err != nil || got.Version != "0.3.1" {
		t.Fatalf("previous install cannot upgrade: %+v %v", got, err)
	}
	got, err = choose([]release{previous, current}, installedDefault)
	if installedDefault != "0.3.1" || err != nil || got.Version != "" {
		t.Fatalf("installed version offered again: %+v %v", got, err)
	}
	got, err = choose([]release{previous, current, next}, installedDefault)
	if err != nil || got.Version != "0.3.2" {
		t.Fatalf("next version not offered: %+v %v", got, err)
	}
}
