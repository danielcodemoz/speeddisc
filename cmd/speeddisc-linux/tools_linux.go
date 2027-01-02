//go:build linux

package main

import (
	"context"
	"encoding/json"
	"fmt"
	"net/http"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"time"

	"github.com/danielcodemoz/speeddisc/internal/report"
	"golang.org/x/sys/unix"
)

// Only identifiers cross the execution boundary. Neither shell syntax, file
// names, environment variables nor arguments are accepted from the client.
type tool struct{ ID, Category, Command, PT, EN string }

var tools = []tool{
	{"space", "disk", "df -h /", "Capacidade e espaço livre do sistema de ficheiros principal.", "Space used and available on the root filesystem."},
	{"inodes", "disk", "df -i /", "Inodes disponíveis para novos ficheiros na raiz.", "Inodes available for new files on the root filesystem."},
	{"types", "disk", "df -hT -l", "Ocupação e formato dos sistemas de ficheiros locais.", "Usage and type of each local filesystem."},
	{"block", "disk", "lsblk -o NAME,TYPE,SIZE,RO,MOUNTPOINT", "Discos, partições e pontos de montagem.", "Disks, partitions and mount points."},
	{"media", "disk", "lsblk -d -o NAME,ROTA,SIZE,MODEL", "Modelos e tamanhos dos discos. ROTA 1 indica rotação.", "Drive models and sizes. ROTA 1 indicates rotational media."},
	{"root", "disk", "findmnt -n -o SOURCE,FSTYPE,TARGET /", "Dispositivo e formato da raiz do sistema.", "Device and filesystem type for the root mount."},
	{"mounts", "disk", "findmnt -l -o TARGET,FSTYPE", "Pastas montadas e tipos de sistemas de ficheiros.", "Mount points and filesystem types."},
	{"pages", "disk", "getconf PAGESIZE", "Tamanho de uma página de memória em bytes.", "Memory page size in bytes."},
	{"free", "memory", "free -h", "RAM livre, disponível e swap.", "Free and available RAM and swap."},
	{"swap", "memory", "cat /proc/swaps", "Áreas de swap activas, capacidade e utilização.", "Active swap areas, capacity and usage."},
	{"meminfo", "memory", "cat /proc/meminfo", "Detalhe da memória segundo o kernel.", "Detailed kernel memory counters."},
	{"vm", "memory", "vmstat", "Resumo dos processos, memória, E/S e CPU.", "Process, memory, I/O and CPU summary."},
	{"load", "memory", "cat /proc/loadavg", "Carga média nos últimos 1, 5 e 15 minutos.", "Average load over 1, 5 and 15 minutes."},
	{"ramps", "memory", "ps -eo pid,comm,rss --sort=-rss", "Processos por memória residente em KiB.", "Processes ranked by resident memory in KiB."},
	{"cpups", "memory", "ps -eo pid,comm,pcpu --sort=-pcpu", "Processos por percentagem média de CPU.", "Processes ranked by average CPU percentage."},
	{"states", "memory", "ps -eo pid,stat,comm", "Estado dos processos visíveis, sem argumentos.", "State of visible processes without their arguments."},
	{"kernel", "system", "uname -r", "Versão do kernel em uso.", "Running kernel release."},
	{"arch", "system", "uname -m", "Arquitectura do equipamento.", "Hardware architecture."},
	{"distro", "system", "cat /etc/os-release", "Distribuição Linux e respectiva versão.", "Linux distribution and release."},
	{"uptime", "system", "uptime -p", "Tempo desde o arranque.", "Time since system startup."},
	{"cpu", "system", "lscpu", "Modelo, núcleos e arquitectura do processador.", "Processor model, cores and architecture."},
	{"cores", "system", "nproc", "Unidades de processamento disponíveis.", "Available processing units."},
	{"bits", "system", "getconf LONG_BIT", "Número de bits do tipo long do sistema.", "Bit width of the system long type."},
	{"date", "system", "date -Iseconds", "Data, hora e desvio do fuso horário.", "Local date, time and UTC offset."},
	{"links", "network", "ip -brief link", "Estado das interfaces locais.", "Local interface status."},
	{"counters", "network", "ip -s link", "Dados recebidos, enviados e erros de cada interface.", "Received and transmitted data and errors by interface."},
	{"traffic", "network", "cat /proc/net/dev", "Pacotes, bytes e perdas por interface.", "Packets, bytes and drops by interface."},
	{"ipv4", "network", "ip -brief -4 address", "Endereços IPv4 deste computador.", "IPv4 addresses on this computer."},
	{"ipv6", "network", "ip -brief -6 address", "Endereços IPv6 deste computador.", "IPv6 addresses on this computer."},
	{"sockets", "network", "ss -s", "Totais de ligações locais por protocolo.", "Local socket counts by protocol."},
	{"protocols", "network", "cat /proc/net/protocols", "Protocolos disponíveis no kernel.", "Protocols available to the kernel."},
	{"netstat", "network", "cat /proc/net/snmp", "Contadores gerais de tráfego IP, TCP e UDP.", "IP, TCP and UDP traffic counters."},
}

func local(lang, pt, en string) string {
	if lang == "en" {
		return en
	}
	return pt
}

func executable(name string) string {
	for _, dir := range []string{"/usr/bin", "/bin", "/usr/sbin", "/sbin"} {
		p := filepath.Join(dir, name)
		if fi, e := os.Stat(p); e == nil && fi.Mode().IsRegular() && unix.Access(p, unix.X_OK) == nil {
			return p
		}
	}
	return ""
}

type boundedText struct {
	data []byte
	cut  bool
}

func (b *boundedText) Write(p []byte) (int, error) {
	n := len(p)
	space := 32768 - len(b.data)
	if n > space {
		b.cut = true
		p = p[:space]
	}
	b.data = append(b.data, p...)
	return n, nil
}

func runTool(ctx context.Context, t tool, lang string) report.Result {
	start := time.Now()
	res := report.Result{Started: start, Title: t.Command, Lang: lang, Status: local(lang, "Concluído", "Completed")}
	args := strings.Fields(t.Command)
	name := executable(args[0])
	var log boundedText
	var value string
	if name == "" {
		res.Status = local(lang, "Indisponível", "Unavailable")
		value = local(lang, "Utilitário em falta", "Missing utility") + ": " + args[0]
	} else {
		ctx, cancel := context.WithTimeout(ctx, 5*time.Second)
		defer cancel()
		cmd := exec.CommandContext(ctx, name, args[1:]...)
		cmd.Dir = "/"
		cmd.Env = []string{"LC_ALL=C", "PATH=/usr/bin:/bin:/usr/sbin:/sbin", "COLUMNS=132"}
		cmd.Stdout = &log
		cmd.Stderr = &log
		cmd.WaitDelay = time.Second
		err := cmd.Run()
		value = strings.TrimSpace(strings.ToValidUTF8(string(log.data), "�"))
		if err != nil {
			res.Status = local(lang, "Falhou", "Failed")
			if ctx.Err() != nil {
				value = local(lang, "Tempo esgotado.", "Time limit reached.")
			} else if value == "" {
				value = err.Error()
			}
		} else if log.cut {
			res.Status = local(lang, "Resultado parcial", "Partial output")
			value += "\n…"
		}
		if value == "" {
			value = local(lang, "Sem dados.", "No output.")
		}
	}
	res.Rows = []report.Row{{Label: local(lang, "Saída", "Output"), Value: value}}
	res.Duration = time.Since(start)
	return res
}

type reading struct{ Free, Total uint64 }

func overview(demo bool) map[string]any {
	var disk, ram reading
	if demo {
		disk = reading{92 << 30, 475 << 30}
		ram = reading{6 << 30, 16 << 30}
	} else {
		var s unix.Statfs_t
		if unix.Statfs("/", &s) == nil {
			unit := uint64(s.Bsize)
			if s.Frsize > 0 {
				unit = uint64(s.Frsize)
			}
			disk = reading{s.Bavail * unit, s.Blocks * unit}
		}
		if b, e := os.ReadFile("/proc/meminfo"); e == nil {
			var total, avail uint64
			found := false
			for _, line := range strings.Split(string(b), "\n") {
				if strings.HasPrefix(line, "MemTotal:") {
					fmt.Sscanf(line, "MemTotal: %d", &total)
				}
				if strings.HasPrefix(line, "MemAvailable:") {
					n, _ := fmt.Sscanf(line, "MemAvailable: %d", &avail)
					found = n == 1
				}
			}
			if found && avail <= total {
				ram = reading{avail * 1024, total * 1024}
			}
		}
	}
	return map[string]any{"disk": disk, "ram": ram, "version": version, "demo": demo}
}

type preferences struct {
	Zoom  int    `json:"zoom"`
	Theme string `json:"theme"`
	Lang  string `json:"lang"`
}

func (p preferences) valid() bool {
	return p.Zoom >= 60 && p.Zoom <= 500 && (p.Theme == "dark" || p.Theme == "light") && (p.Lang == "pt" || p.Lang == "en")
}
func settings(w http.ResponseWriter, r *http.Request) {
	base, err := os.UserConfigDir()
	if err != nil {
		problem(w, 500, "Config unavailable")
		return
	}
	dir := filepath.Join(base, "speeddisc")
	file := filepath.Join(dir, "appearance.json")
	var p preferences
	if r.Method == "GET" {
		if data, e := os.ReadFile(file); e == nil && json.Unmarshal(data, &p) == nil && p.valid() {
			jsonTo(w, 200, p)
		} else {
			jsonTo(w, 200, nil)
		}
		return
	}
	if r.Method != "POST" || r.Header.Get("Content-Type") != "application/json" {
		problem(w, 400, "Expected JSON")
		return
	}
	if json.NewDecoder(http.MaxBytesReader(w, r.Body, 512)).Decode(&p) != nil || !p.valid() {
		problem(w, 400, "Invalid preferences")
		return
	}
	if os.MkdirAll(dir, 0700) == nil {
		if f, e := os.CreateTemp(dir, ".appearance-"); e == nil {
			defer os.Remove(f.Name())
			e = json.NewEncoder(f).Encode(p)
			if f.Close() == nil && e == nil && os.Rename(f.Name(), file) == nil {
				jsonTo(w, 200, p)
				return
			}
		}
	}
	problem(w, 500, "Could not save preferences")
}
