# SpeedDisc Linux · 0.3.3 · x86-64

Escolha .deb no Debian/Ubuntu, .AppImage para execução directa (dar permissão de execução) ou .tar.gz portátil. Para instalar o pacote local use `sudo apt install ./SpeedDisc-Linux-amd64.deb`. Abra o SpeedDisc pelo menu ou com `speeddisc`. A aplicação corre sem sudo. A AppImage também pode ser iniciada com `./SpeedDisc-Linux-x86_64.AppImage --appimage-extract-and-run`. O executável abre uma interface no navegador
local. Não precisa de Internet e não escuta na rede: liga-se apenas a
`127.0.0.1`, numa sessão temporária. Execute com a sua conta normal, **sem sudo**.
Para a versão portátil descarregue o arquivo para a arquitectura certa, extraia-o e abra o executável.
Se o gestor de ficheiros não abrir o programa, execute-o no terminal, a partir
da pasta extraída: `./SpeedDisc-Linux`.

Use the .deb package on Debian/Ubuntu, mark the AppImage executable, or extract the portable .tar.gz. The executable opens a local browser workbench. It needs no installer
or Internet connection. Run as your normal user, not as root. Use
`./SpeedDisc-Linux --no-browser` to print the workbench URL instead. Do not share
that URL: it is specific to the running session. Close the session in the
workbench or by pressing Ctrl+C in the terminal. Idle sessions stop
automatically.

## O que esta edição inclui / Scope

- Unprivileged, read-only Linux diagnostics: disk space, memory, processes,
  local interfaces, large files and an estimate for temporary directories.
- The scans are bounded. Their results are not a complete disk inventory.
  No caches, processes, services or other resources are deleted or changed.
- Comandos inclui 32 consultas locais. Clique no comando para copiar ou em Executar para obter o resultado. Não são aceites argumentos adicionais. Os relatórios das últimas oito operações ficam em memória. As preferências (idioma, tema e escala de 60 a 500%) ficam em `$XDG_CONFIG_HOME/speeddisc/appearance.json` ou `~/.config/speeddisc/appearance.json`.
- Click to copy or use Run to execute a fixed local read-only command. No shell input is accepted. Missing tools are identified. Outputs are limited to 32 KiB and five seconds. Requires coreutils, procps, iproute2, util-linux and getconf for all 32 commands. The last eight reports stay in memory.  TXT and
  branded PDF reports can contain local paths and names; review before sharing.
- PT/EN and light/dark. Use `--demo --no-browser` for fictional data only.

## Build

Run `bash scripts/package-linux.sh` in Linux x64 with desktop-file-utils, curl, dpkg and squashfs-tools to package all three formats. The AppImage includes the [Type 2 runtime](https://github.com/AppImage/type2-runtime), verified by digest. The following builds a single portable executable.


```sh
CGO_ENABLED=0 GOOS=linux GOARCH=amd64 go build -trimpath -ldflags='-s -w' -o SpeedDisc-Linux ./cmd/speeddisc-linux
go test ./...
```

Use `GOARCH=arm64` for 64-bit ARM. A desktop web browser is required to open the
workbench. No WebView is embedded and no Windows maintenance command is used.
