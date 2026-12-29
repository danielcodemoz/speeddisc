//go:build windows && speeddiscgui

package main

import (
	"strings"
	"testing"
)

func TestGuiStableRelease(t *testing.T) {
	a := guiAsset{Name:guiName,Size:3000000,Digest:"sha256:"+strings.Repeat("0",64),URL:"https://github.com/"+guiRepo+"/releases/download/windows-gui-v0.10.0/"+guiName}
	items:=[]guiRelease{{Tag:"windows-gui-v0.10.0",Assets:[]guiAsset{a}}}
	if guiOffer(items,"0.9.0").tag!="0.10.0" || guiOffer(items,"0.10.0").tag!="" {t.Fatal("version")}
	items[0].Prerelease=true
	if guiOffer(items,"0.9.0").tag!="" {t.Fatal("preview")}
	items[0].Prerelease=false
	items[0].Assets[0].URL+=".other"
	if guiOffer(items,"0.9.0").tag!="" {t.Fatal("URL")}
}
