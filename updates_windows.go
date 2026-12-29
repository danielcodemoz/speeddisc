//go:build windows && speeddiscgui

package main

import (
	"crypto/sha256"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"net/http"
	"os"
	"path/filepath"
	"regexp"
	"runtime"
	"strconv"
	"strings"
	"time"
)

const updateCommand = 0x1560
const updateEvent = 0x8051
const guiRepo = "danielcodemoz/speeddisc"
const guiName = "SpeedDisc-GUI.exe"

type guiAsset struct {
	Name   string
	Digest string
	Size   int64
	URL    string `json:"browser_download_url"`
}

type guiRelease struct {
	Tag string `json:"tag_name"`
	Draft, Prerelease bool
	Assets []guiAsset
}

type guiResult struct {
	file guiAsset
	tag, path string
	err error
}

var updateResults = make(chan guiResult, 1)
var checkingUpdate bool // UI thread only
var guiStable = regexp.MustCompile(`^(0|[1-9][0-9]{0,5})\.(0|[1-9][0-9]{0,5})\.(0|[1-9][0-9]{0,5})$`)
var guiDigest = regexp.MustCompile("^sha256:[a-f0-9]{64}$")

func guiNumber(v string) int64 {
	if !guiStable.MatchString(v) { return -1 }
	var out int64
	for _, part := range strings.Split(v, ".") {
		n, _ := strconv.ParseInt(part, 10, 64)
		out = out*1000000+n
	}
	return out
}

func guiOffer(items []guiRelease, installed string) guiResult {
	best := guiNumber(installed)
	var result guiResult
	if best < 0 { return result }
	for _, item := range items {
		num, ok := strings.CutPrefix(item.Tag, "windows-gui-v")
		if !ok || item.Draft || item.Prerelease || guiNumber(num) <= best { continue }
		for _, a := range item.Assets {
			if a.Name == guiName && a.Size > 100000 && a.Size <= 256<<20 && guiDigest.MatchString(a.Digest) &&
				a.URL == "https://github.com/"+guiRepo+"/releases/download/"+item.Tag+"/"+guiName {
				result = guiResult{tag:num, file:a}
				best = guiNumber(num)
			}
		}
	}
	return result
}

func guiRead(url string, binary bool, limit int64, out io.Writer) error {
	c := &http.Client{Timeout:90*time.Second, CheckRedirect:func(r *http.Request, via []*http.Request) error {
		if !binary || len(via)>3 || r.URL.Scheme!="https" || r.URL.User!=nil ||
			(r.URL.Host!="release-assets.githubusercontent.com" && r.URL.Host!="objects.githubusercontent.com") {
			return errors.New("unexpected redirect")
		}
		return nil
	}}
	res, err := c.Get(url)
	if err!=nil {return err}
	defer res.Body.Close()
	if res.StatusCode!=200 || res.ContentLength>limit {return errors.New("unexpected response")}
	n,err:=io.Copy(out,io.LimitReader(res.Body,limit+1))
	if err!=nil {return err}
	if n>limit || (binary && n!=limit) {return errors.New("size mismatch")}
	return nil
}

func guiCheck() guiResult {
	var data strings.Builder
	err:=guiRead("https://api.github.com/repos/"+guiRepo+"/releases?per_page=50",false,4<<20,&data)
	if err!=nil {return guiResult{err:err}}
	var releases []guiRelease
	if err=json.Unmarshal([]byte(data.String()),&releases);err!=nil {return guiResult{err:err}}
	return guiOffer(releases,version)
}

// Portable builds are kept side by side. Never replace or run downloaded code.
func guiSave(a guiAsset) (string,error) {
	root,err:=os.UserHomeDir()
	if err!=nil {return "",err}
	dir,err:=os.MkdirTemp(root,"SpeedDisc-Update-")
	if err!=nil {return "",err}
	partial:=filepath.Join(dir,guiName+".part")
	f,err:=os.OpenFile(partial,os.O_CREATE|os.O_EXCL|os.O_WRONLY,0600)
	if err!=nil {return "",err}
	defer os.Remove(partial)
	sum:=sha256.New()
	err=guiRead(a.URL,true,a.Size,io.MultiWriter(f,sum))
	closed:=f.Close()
	if err!=nil {return "",err}
	if closed!=nil {return "",closed}
	if "sha256:"+fmt.Sprintf("%x",sum.Sum(nil))!=a.Digest {return "",errors.New("checksum mismatch")}
	if err=os.WriteFile(partial+":Zone.Identifier",[]byte("[ZoneTransfer]\r\nZoneId=3\r\n"),0600);err!=nil{return "",err}
	path:=filepath.Join(dir,guiName)
	return path,os.Rename(partial,path)
}

func (s *deskState) updateMenu() {
	if s.admin || s.demo || s.demoRunning {return}
	m,_,_:=dUser.NewProc("GetSystemMenu").Call(s.win,0)
	if m==0 {return}
	title:=u16(s.l("Procurar actualizações…","Check for updates…"))
	dUser.NewProc("AppendMenuW").Call(m,0,updateCommand,ptr(title))
	runtime.KeepAlive(title)
}

func (s *deskState) requestUpdate() {
	if s.admin || s.demo || s.demoRunning || s.preparing || s.busy || checkingUpdate {return}
	if s.message(s.l("Consultar as versões públicas do SpeedDisc no GitHub?","Check public SpeedDisc releases on GitHub?"),"SpeedDisc",0x124)!=6 {return}
	checkingUpdate=true
	go updateWorker(s.win,guiAsset{})
}

func updateWorker(win uintptr,a guiAsset) {
	var result guiResult
	if a.Name=="" {result=guiCheck()} else {result.path,result.err=guiSave(a)}
	updateResults<-result
	dUser.NewProc("PostMessageW").Call(win,updateEvent,0,0)
}

func (s *deskState) updateResult() {
	select {
	case r:=<-updateResults:
		checkingUpdate=false
		switch {
		case r.err!=nil:
			s.message(s.l("Verificação ou descarga falhou. A versão actual foi mantida.","Check or download failed. The existing version was preserved."),"SpeedDisc",0x30)
		case r.path!="":
			s.message(s.l("Versão portátil verificada. Fecha esta janela e abre o novo ficheiro em:\n","Portable version verified. Close this window and open the new file at:\n")+r.path,"SpeedDisc",0x40)
		case r.tag=="":
			s.message(s.l("Não foi encontrada uma versão gráfica estável mais recente.","No newer stable graphical release was found."),"SpeedDisc",0x40)
		case s.message("SpeedDisc "+r.tag+"\n"+s.l("Descarregar uma cópia portátil?","Download a portable copy?"),"SpeedDisc",0x124)==6:
			checkingUpdate=true
			go updateWorker(s.win,r.file)
		}
	default:
	}
}
