# SpeedDisc

Ferramentas de diagnóstico e manutenção do computador, com edições distintas para Windows e Linux. Não há percentagens de ganho inventadas.

Sítio: https://speeddisc.danielpro.dev
Código: https://github.com/danielcodemoz/speeddisc
Licença: [MIT](LICENSE)

## Escolher a edição

| Edição | Versão | Transferência |
| --- | --- | --- |
| Windows x64, interface gráfica (recomendada) | 0.3.3 | [Instalador](https://github.com/danielcodemoz/speeddisc/releases/tag/windows-focus-v0.3.3) |
| Linux x64, interface no navegador local | 0.3.3 | [DEB, AppImage e portátil](https://github.com/danielcodemoz/speeddisc/releases/tag/linux-v0.3.3) |
| Windows x64, consola portátil para técnicos | 0.4.0 | [Executável e perfis](https://github.com/danielcodemoz/speeddisc/releases/tag/v0.4.0) |

Na edição gráfica para Windows, a análise inicial não exige administrador; intervenções que alterem o sistema exigem confirmação e, quando necessário, a autorização normal do Windows. A edição Linux oferece ferramentas de leitura e diagnóstico locais. A consola portátil pede administrador antes do menu: o número de versão 0.4.0 não é uma actualização da interface gráfica.

O instalador Windows não tem assinatura digital. Confirma a origem, a versão e o SHA-256 na [página oficial](https://speeddisc.danielpro.dev/#obter). Uma correspondência de SHA-256 confirma a integridade face ao ficheiro publicado, não substitui uma assinatura digital nem comprova que o ficheiro é seguro. Se o Windows ou a tua organização bloquear o ficheiro, não prossigas. Mantém as protecções activas e contacta o suporte.

## Guia da consola portátil (v0.4.0)

As secções seguintes descrevem **apenas a consola para técnicos**.

## O que faz

- Pede administrador **antes** do menu, pelo manifesto `requireAdministrator` embutido no executável.
- Menu de consola (não é uma janela gráfica nem um `.bat`), com título **SpeedDisc**, cor quando o terminal aceita ANSI, e texto simples se a cor falhar. As colunas seguem a largura da janela: uma se for estreita, duas ou três se for larga. O programa não muda o tamanho da letra nem encolhe a janela.
- Português e English. A opção `L` muda o idioma do ecrã, dos avisos e do relatório.
- O SFC e o DISM mostram uma só linha de progresso, em percentagem inteira, atualizada no lugar (27% e depois 28%, não uma linha nova por cada número). A percentagem é a do próprio Windows: o programa corre-os numa consola virtual, para não herdarem esta janela nem lhe mudarem a letra. Enquanto ainda não há percentagem, a mesma linha mostra que o passo está a trabalhar. No fim fica uma linha, por exemplo «SFC concluído». Os passos sem percentagem real (apagar ficheiros, ponto de restauro, plano de energia) atualizam no lugar um contador ou um indicador, sem percentagem inventada.
- Dá para escolher várias ações de uma vez (`5, 9, 14`) ou um pacote.

Pacotes:

1. **Rápido** — ficheiros temporários, cache de transferências do Windows Update (`SoftwareDistribution\Download` apenas), cache de miniaturas, plano de energia Alto desempenho.
2. **Profundo** — o conjunto rápido, mais cache do Delivery Optimization e relatórios de erros do Windows, `sfc /scannow` e `DISM /Online /Cleanup-Image /RestoreHealth`. Cria um ponto de restauro se o Windows deixar. Se o ponto falhar, o resto continua e o relatório diz-o. **Não desativa o arranque e não esvazia a Reciclagem.**
3. **Só ver** — sistema, processador, memória, espaço em disco, número de entradas de arranque e uma estimativa dos temporários. Não altera nada.
4. **Completo** — temporários, cache de transferências do Windows Update, miniaturas, cache do Delivery Optimization, relatórios de erros, plano Alto desempenho, SFC e DISM. O ponto de restauro corre primeiro, se o Windows deixar. **Não desativa programas de arranque e não esvazia a Reciclagem.**

Ações individuais repetem estas peças. Em **Arranque**, o programa lista as chaves Run (HKLM, incluindo a vista de 32 bits, e HKCU) e as pastas Startup. Nada é desativado sem escolha e segunda confirmação. O valor anterior fica no relatório. Atalhos são movidos para `_SpeedDisc_disabled` dentro da própria pasta Startup; o destino do atalho não é apagado.

Ficheiros em uso são ignorados, não forçados.

## O que não faz

- Não desativa serviços do Windows, nem o SysMain / Superfetch.
- Não apaga a prefetch.
- Não esvazia a Reciclagem.
- Não fecha processos ao calhas.
- Não traz um limpa-registo. Só mexe numa entrada Run que o técnico tenha escolhido.
- Não mostra uma percentagem de “ganho”.
- Não instala nada. É um `.exe` para copiar para uma pen.

## Como correr

### Modo interativo

1. Transfira `SpeedDisc.exe` (ou compile). Um ficheiro chega.
2. Duplo clique. O Windows pede administrador antes de aparecer o menu.
3. Escolha um pacote ou números separados por vírgulas. `Q` sai.
4. Leia `SpeedDisc-report-*.txt` ao lado do executável (ou na pasta atual, se ali não der para escrever). O ficheiro é UTF-8.

### Modo não-interativo (novo em 0.4.0)

Para correr sem o menu, a partir da linha de comandos ou de uma pen USB:

```cmd
SpeedDisc.exe -q quick
SpeedDisc.exe -q deep
SpeedDisc.exe -q full
```

Também aceita números de pacote:

```cmd
SpeedDisc.exe -q 1
SpeedDisc.exe -q 2
```

No modo não-interativo:
- Não há avisos nem pedidos de confirmação (exceto se a ação normalmente pedir escolhas, como Arranque)
- Se o ponto de restauro falhar, o resto continua e fica registado no relatório
- O código de saída é 0 quando tudo corre bem, diferente de 0 se houver erros graves

### Verificação de transferências e SmartScreen

A consola portátil também não tem assinatura digital. Usa as [Releases oficiais](https://github.com/danielcodemoz/speeddisc/releases/tag/v0.4.0), confirma o nome, a versão e o SHA-256 indicado na [página oficial](https://speeddisc.danielpro.dev/#obter) e mantém as protecções activas. Se houver um aviso de perigo, bloqueio ou dúvida sobre a origem, não abras o ficheiro e contacta o suporte.

#### Kits e perfis

O SpeedDisc oferece **launchers pré-configurados** (`.cmd`) para diferentes contextos de uso. Todos chamam o mesmo `SpeedDisc.exe` com opções `-q` diferentes:

| Launcher | Perfil | Pacote | Demora |
|----------|--------|--------|--------|
| **SpeedDisc-Escola.cmd** | Escolas: limpeza rápida sem operações longas | Quick | ~2-5 min |
| **SpeedDisc-PosFormatacao.cmd** | Pós-instalação: manutenção profunda com SFC+DISM | Deep | ~20-40 min |
| **SpeedDisc-SoVer.cmd** | Inventário apenas: **não altera nada** | Look | ~1 min |
| **SpeedDisc-USB.cmd** | Pen de técnico: limpeza rápida | Quick | ~2-5 min |

**Como usar:**
1. Copie o launcher `.cmd` + `SpeedDisc.exe` para a mesma pasta
2. Duplo clique no launcher `.cmd`
3. Leia o relatório `SpeedDisc-report-*.txt`

Todos os launchers estão nas [Releases do GitHub](https://github.com/danielcodemoz/speeddisc/releases).

#### Capacidades de diagnóstico

O SpeedDisc (menu interativo ou via `-q`) oferece:

**Diagnóstico (sem alterar o sistema):**
- Inventário: OS, CPU, memória, discos, arranque (pacote Só ver)
- Ficheiros maiores: lista top 20 ficheiros da unidade do sistema
- Arranque: lista Run keys e pastas Startup (sem desativar)
- Rede: *(planeado)* snapshot IP, DNS, gateway, ping
- Bateria: *(planeado)* relatório powercfg

**Manutenção (com confirmação):**
- Limpeza segura: temporários, cache WU/DO, miniaturas, relatórios de erros
- Reparação: SFC, DISM, limpeza Component Store (WinSxS)
- Rede: Flush DNS, Winsock reset (segunda confirmação)

**Não oferece:** limpa-registo, percentagens falsas de velocidade, matar processos, esvaziar Reciclagem por omissão, desativar SysMain.

### Opcional: Launcher explicativo

O ficheiro `SpeedDisc-launch.ps1` é um script PowerShell opcional que explica o aviso do SmartScreen e descarrega/executa o SpeedDisc.exe. **Não é necessário** — pode executar `SpeedDisc.exe` diretamente ou usar os launchers de perfil acima. É apenas uma ajuda para utilizadores que veem o aviso pela primeira vez.

```powershell
.\SpeedDisc-launch.ps1 -Help
```

#### Para escolas e secretárias de IT

Frase de suporte para técnicos que entregam uma pen USB com o SpeedDisc a um utilizador final:

> "A consola não tem assinatura digital. Confirma a origem, a versão e o SHA-256 oficial. Se houver bloqueio, perigo ou dúvida, não abras o ficheiro e contacta o suporte. O relatório fica ao lado do ficheiro."

## Arquitetura

**A edição portátil para técnicos é um executável de consola Go compilado.**

Não é um `.bat`, não é um `.ps1`, não é um instalador. O ficheiro principal desta edição é `SpeedDisc.exe` (ferramenta de consola Go). O launcher `SpeedDisc-launch.ps1` é opcional e apenas explica o SmartScreen — não substitui nem reimplementa a ferramenta.

## Como compilar

É preciso Go 1.24 e [go-winres](https://github.com/tc-hib/go-winres) v0.3.3. A partir de Linux ou macOS:

```sh
go install github.com/tc-hib/go-winres@v0.3.3
./build.sh
```

`build.sh` gera o recurso Windows, compila `SpeedDisc.exe` (`GOOS=windows GOARCH=amd64`, sem CGO) e corre `verify_pe.py`, que confirma:

- arquitetura amd64
- subsistema de consola (não GUI)
- a frase `requireAdministrator` dentro do executável

No Windows, os mesmos passos:

```powershell
go install github.com/tc-hib/go-winres@v0.3.3
go-winres make --arch amd64 --in winres/winres.json --out rsrc
$env:CGO_ENABLED="0"; $env:GOOS="windows"; $env:GOARCH="amd64"
go build -trimpath -ldflags "-s -w" -o SpeedDisc.exe .
python verify_pe.py SpeedDisc.exe
```

Um workflow de GitHub Actions pode chamar `./build.sh` e publicar `SpeedDisc.exe` como artefacto. O ficheiro previsto é `.github/workflows/build.yml`.

A pasta `site/` é a página estática para https://speeddisc.danielpro.dev. Não faz parte do executável.

## Notas de lançamento

### v0.4.0 (2026-10-26)

**Novidades:**
- Resumo de espaço em disco antes/depois de qualquer operação que altere o sistema
- Modo não-interativo (`-q` / `--quiet`) com nome ou número de pacote para automatização
- Nova ação: Limpeza do Component Store (DISM /StartComponentCleanup)
- Nova ação: Lista dos 20 ficheiros maiores na unidade do sistema (apenas informativo)
- Nova ação: Limpeza de cache de navegadores (Chrome, Edge, Firefox) com aviso
- Nova ação: Flush DNS e opcionalmente Winsock reset (com confirmação)
- Launcher opcional `SpeedDisc-launch.ps1` que explica o SmartScreen (não substitui o .exe)

**Distribuição e Kits:**
- **Kits pré-configurados:** 4 launchers (.cmd) para diferentes perfis (Escola, Pós-Formatação, Só Ver, USB)
- Todos os kits chamam o MESMO SpeedDisc.exe com opções `-q` diferentes
- Documentação de capacidades de diagnóstico: inventário, ficheiros maiores, arranque, rede, bateria
- Secção "Kits / Perfis" no site com cards para cada perfil
- Documentação clara sobre SmartScreen no site e README (PT + EN)
- Distribuição da consola como um .exe Go, sem depender de .bat/.ps1
- Assinatura de código ADIADA até certificado OV pago estar disponível (por escolha)
- A orientação de segurança actual está na secção de verificação de transferências acima.
- Frase de suporte para técnicos de IT que entregam o ficheiro em pen USB

**Mantém:**
- Filosofia do produto: sem percentagens falsas, sem esvaziar Reciclagem, sem matar processos, sem limpa-registo
- Ignora ficheiros em uso, pede segunda confirmação para ações destrutivas
- i18n PT-PT + EN para todas as novas funcionalidades
- Relatório UTF-8 junto ao executável

### v0.3.1 e anteriores

Versões iniciais com pacotes Rápido/Profundo/Completo, SFC, DISM, arranque, temporários, cache do Windows Update, miniaturas, Delivery Optimization, relatórios de erros, plano de energia Alto desempenho.

## Licença

MIT. Copyright (c) 2026 Daniel Marcos.

---

# English

Computer diagnostics and maintenance tools, with separate Windows and Linux editions. No invented speed-gain percentages.

Site: https://speeddisc.danielpro.dev/en/
Code: https://github.com/danielcodemoz/speeddisc
License: [MIT](LICENSE)

## Choose your edition

| Edition | Version | Download |
| --- | --- | --- |
| Windows x64 graphical interface (recommended) | 0.3.3 | [Installer](https://github.com/danielcodemoz/speeddisc/releases/tag/windows-focus-v0.3.3) |
| Linux x64, local browser interface | 0.3.3 | [DEB, AppImage and portable packages](https://github.com/danielcodemoz/speeddisc/releases/tag/linux-v0.3.3) |
| Windows x64 portable technician console | 0.4.0 | [Executable and profiles](https://github.com/danielcodemoz/speeddisc/releases/tag/v0.4.0) |

In the Windows graphical edition, initial scans do not require administrator privileges; operations that change the system require confirmation and normal Windows authorization when necessary. The Linux edition provides local read-only diagnostic tools. The portable console requests administrator privileges before the menu opens: version 0.4.0 is not an upgrade to the graphical edition.

The Windows installer is unsigned. Check the source, version and SHA-256 on the [official download page](https://speeddisc.danielpro.dev/en/#obter). A matching SHA-256 confirms integrity against the published artifact; it is not a digital signature or proof of safety. If Windows or your organization blocks the file, stop. Keep protections enabled and contact support.

## Portable console guide (v0.4.0)

The following sections describe **only the technician console**.

## What it does

- Asks for administrator **before** the menu, through an embedded `requireAdministrator` manifest.
- A console menu (not a GUI window and not a `.bat`), window title **SpeedDisc**, colour when the terminal accepts ANSI, and plain text if colour fails. Columns follow the window width: one when it is narrow, two or three when it is wide. The program does not change the font size or shrink the window.
- Portuguese and English. `L` switches the language of the screen, the prompts, and the report.
- SFC and DISM show one progress line, in whole percents, updated in place (27% then 28%, not a new line per number). The percent is Windows' own: the tools run in a pseudoconsole so they do not inherit this window or change its font. Until a percent exists, that same line shows the step is working. When the step ends, one line remains, for example “SFC finished”. Steps with no real percent (file deletes, restore point, power plan) update a count or an indicator in place, and never an invented percent.
- Several actions can be chosen at once (`5, 9, 14`), or a named package.

Packages:

1. **Quick** — temp files, the Windows Update download cache (`SoftwareDistribution\Download` only), the thumbnail cache, and the High performance power plan.
2. **Deep** — the quick set, plus the Delivery Optimization cache and Windows error reports, `sfc /scannow` and `DISM /Online /Cleanup-Image /RestoreHealth`. It creates a restore point when Windows allows it. If that fails, the rest continues and the report says so. **It does not disable startup items and it does not empty the Recycle Bin.**
3. **Look only** — OS, CPU, memory, free disk space, startup-entry count, and a temp-size estimate. It changes nothing.
4. **Full** — temp files, the Windows Update download cache, thumbnails, the Delivery Optimization cache, error reports, the High performance power plan, SFC and DISM. The restore point runs first when Windows allows it. **It does not disable startup apps and it does not empty the Recycle Bin.**

Individual actions match those pieces. **Startup** lists Run keys (HKLM, including the 32-bit view, and HKCU) and Startup folders. Nothing is disabled without a choice and a second confirmation. The previous value is written in the report. Shortcuts are moved to `_SpeedDisc_disabled` inside the Startup folder; the shortcut target is not deleted.

Files that are in use are skipped, not forced.

## What it does not do

- It does not disable Windows services, including SysMain / Superfetch.
- It does not delete prefetch.
- It does not empty the Recycle Bin.
- It does not kill arbitrary processes.
- It does not ship a registry cleaner. It only changes a Run value the technician explicitly picked.
- It does not show a “speed gain” percentage.
- It does not install anything. It is one `.exe` to copy onto a USB stick.

## How to run

### Interactive mode

1. Download `SpeedDisc.exe` (or build it). One file is enough.
2. Double-click. Windows asks for administrator before the menu appears.
3. Pick a package or comma-separated numbers. `Q` quits.
4. Read `SpeedDisc-report-*.txt` next to the executable (or in the current directory if that folder is not writable). The file is UTF-8.

### Non-interactive mode (new in 0.4.0)

To run without the menu, from the command line or a USB stick:

```cmd
SpeedDisc.exe -q quick
SpeedDisc.exe -q deep
SpeedDisc.exe -q full
```

Package numbers also work:

```cmd
SpeedDisc.exe -q 1
SpeedDisc.exe -q 2
```

In non-interactive mode:
- No prompts or confirmations (except for actions that normally require user choices, like Startup)
- If the restore point fails, the rest continues and is logged in the report
- Exit code is 0 when everything succeeds, non-zero on serious errors

### Download verification and SmartScreen

The portable console is also unsigned. Use the [official release](https://github.com/danielcodemoz/speeddisc/releases/tag/v0.4.0), verify the file name, version and SHA-256 on the [official download page](https://speeddisc.danielpro.dev/en/#obter), and keep protections enabled. If the file is flagged as unsafe, blocked or its source is uncertain, do not open it; contact support.

### Kits and profiles

SpeedDisc offers **pre-configured launchers** (`.cmd`) for different use cases. All of them call the same `SpeedDisc.exe` with different `-q` options:

| Launcher | Profile | Package | Duration |
|----------|---------|---------|----------|
| **SpeedDisc-Escola.cmd** | Schools: quick cleanup without long operations | Quick | ~2-5 min |
| **SpeedDisc-PosFormatacao.cmd** | Post-installation: deep maintenance with SFC+DISM | Deep | ~20-40 min |
| **SpeedDisc-SoVer.cmd** | Inventory only: **changes nothing** | Look | ~1 min |
| **SpeedDisc-USB.cmd** | Technician USB stick: quick cleanup | Quick | ~2-5 min |

**How to use:**
1. Copy the `.cmd` launcher + `SpeedDisc.exe` to the same folder
2. Double-click the `.cmd` launcher
3. Read the report `SpeedDisc-report-*.txt`

All launchers are in the [GitHub Releases](https://github.com/danielcodemoz/speeddisc/releases).

#### Diagnostic capabilities

SpeedDisc (interactive menu or via `-q`) offers:

**Diagnostics (without changing the system):**
- Inventory: OS, CPU, memory, disks, startup (Look only package)
- Large files: lists top 20 files on system drive
- Startup: lists Run keys and Startup folders (without disabling)
- Network: *(planned)* snapshot IP, DNS, gateway, ping
- Battery: *(planned)* powercfg report

**Maintenance (with confirmation):**
- Safe cleanup: temp files, WU/DO cache, thumbnails, error reports
- Repair: SFC, DISM, Component Store cleanup (WinSxS)
- Network: Flush DNS, Winsock reset (second confirmation)

**Does not offer:** registry cleaner, fake speed percentages, kill processes, empty Recycle Bin by default, disable SysMain.

#### Optional: Explanatory launcher

The file `SpeedDisc-launch.ps1` is an optional PowerShell script that explains the SmartScreen warning and downloads/runs SpeedDisc.exe. **It is not required** — you can run `SpeedDisc.exe` directly or use the profile launchers above. It's just a helper for users seeing the warning for the first time.

```powershell
.\SpeedDisc-launch.ps1 -Help
```

#### For schools and IT desks

Support sentence for technicians handing out a USB stick with SpeedDisc to an end user:

> "The console is unsigned. Verify its source, version and official SHA-256. If it is blocked, flagged as unsafe or uncertain, do not open it; contact support. The report will be saved next to the file."

## Architecture

**The portable technician edition is a compiled Go console executable.**

It is not a `.bat`, not a `.ps1`, not an installer. The main file for this edition is `SpeedDisc.exe` (a Go console tool). The launcher `SpeedDisc-launch.ps1` is optional and only explains SmartScreen — it does not replace or reimplement the tool.

## How to build

Go 1.24 and [go-winres](https://github.com/tc-hib/go-winres) v0.3.3. From Linux or macOS:

```sh
go install github.com/tc-hib/go-winres@v0.3.3
./build.sh
```

`build.sh` embeds the Windows resource, builds `SpeedDisc.exe` (`GOOS=windows GOARCH=amd64`, CGO off), and runs `verify_pe.py`, which checks:

- amd64
- console subsystem (not GUI)
- the text `requireAdministrator` inside the executable

On Windows, the same steps:

```powershell
go install github.com/tc-hib/go-winres@v0.3.3
go-winres make --arch amd64 --in winres/winres.json --out rsrc
$env:CGO_ENABLED="0"; $env:GOOS="windows"; $env:GOARCH="amd64"
go build -trimpath -ldflags "-s -w" -o SpeedDisc.exe .
python verify_pe.py SpeedDisc.exe
```

A GitHub Actions workflow can call `./build.sh` and upload `SpeedDisc.exe` as an artifact. The intended file is `.github/workflows/build.yml`.

The `site/` folder is the static page for https://speeddisc.danielpro.dev. It is not part of the executable.

## Release notes

### v0.4.0 (2026-10-26)

**New features:**
- Before/after disk space summary for any operation that changes the system
- Non-interactive mode (`-q` / `--quiet`) with package name or number for automation
- New action: Component Store cleanup (DISM /StartComponentCleanup)
- New action: List top 20 largest files on the system drive (informational only)
- New action: Browser cache cleanup (Chrome, Edge, Firefox) with warning
- New action: Flush DNS and optionally Winsock reset (with confirmation)
- Optional launcher `SpeedDisc-launch.ps1` that explains SmartScreen (does not replace the .exe)

**Distribution and Kits:**
- **Pre-configured kits:** 4 launchers (.cmd) for different profiles (School, Post-Install, Look Only, USB)
- All kits call the SAME SpeedDisc.exe with different `-q` options
- Diagnostic capabilities documented: inventory, large files, startup, network, battery
- "Kits / Profiles" section on site with cards for each profile
- Clear SmartScreen documentation on site and README (PT + EN)
- The console is distributed as a Go .exe, with no .bat/.ps1 dependency
- Code signing DEFERRED until paid OV certificate is available (by choice)
- Current safety guidance is in the download verification section above.
- Support sentence for IT technicians handing out the file on USB stick

**Maintains:**
- Product philosophy: no fake speed percentages, no emptying Recycle Bin, no killing processes, no registry cleaner
- Skips files in use, asks for second confirmation on destructive actions
- PT-PT + EN i18n for all new features
- UTF-8 report next to the executable

### v0.3.1 and earlier

Initial releases with Quick/Deep/Full packages, SFC, DISM, startup, temp files, Windows Update cache, thumbnails, Delivery Optimization, error reports, High performance power plan.

## License

MIT. Copyright (c) 2026 Daniel Marcos.
