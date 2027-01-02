# SpeedDisc 0.3.3 — Windows x64

SpeedDisc is the single maintenance interface. The existing reviewed Go engine runs as
a same-user headless child through bounded local NDJSON, never automatically
executes any modifying operation, and enforces its original catalogue, confirmation,
startup fingerprint, optional Winsock and administrator checks. The SpeedDisc review
page shows actual step progress and detailed report rows in the main window. Clicking an inspection card starts the read-only analysis directly; startup opens the read-only list.
Unknown percentages remain unknown; full TXT/PDF reports are exported only to a
user-selected new filename. An administrator-required operation requests normal
Windows UAC for a new instance of SpeedDisc, reviews again before
running, and never silently elevates. A cleanup card now measures known locations first, even for an administrator. The estimate is read-only and may be incomplete due to access rights or scan limits (12 s, 60,000 entries per group, 48 levels). It is not a promise of recoverable space. No native maintenance review window is
opened from the SpeedDisc dashboard. Windows security prompts are normal OS UI.

Includes theme + language + zoom, read-only troubleshooting and 90s health
monitoring while running, optional daily/weekly read-only scheduled inspection
while running, local bounded operation history, folder-scoped bounded storage
analysis and exact duplicate candidates, battery/memory/system-drive capacity
inspection, startup selection/review and recovery center for explicit restore
points. Startup impact and physical SMART health are not measured. Duplicate
review never deletes files; review their folder before any separate file action.
No automatic repair, Windows startup registration, telemetry or background
network other than enabled official update checks. Updater checks the fixed
official repo and only newer stable Focus release tags, then validates installer
size/SHA-256, preserves normal Windows warnings and asks twice before download
and install. Existing stable console and separate native GUI remain supported.

## Build
Use official pinned BamboUI Windows x64 SDK v0.0.2, archive SHA-256
26aa99f668497c1d14546ed54bb65925bc3901f4523535cc271c1d03fbad3451.
Use x64 MSVC, Go per go.mod, Python/Pillow, NSIS 3. Build and test on a
disposable Windows machine. Do not run modifying operations on the user's PC.

```powershell
go test -tags speeddiscgui ./...
go test ./...
.\experimental\bamboui\build-win.ps1 -Sdk <verified-sdk> -Output <new-output-folder>
python scripts/build-gui.py --output <new-output-folder>/SpeedDisc-GUI.exe
go build -trimpath -ldflags '-H=windowsgui -s -w' -o <new-output-folder>/SpeedDisc-Focus-Update.exe ./cmd/speeddisc-focus-update
python experimental/bamboui/setup-artwork.py <new-output-folder>
python experimental/bamboui/stage-runtime.py --payload <new-output-folder> --runtime-dir <verified-runtime-directory> --enhanced
makensis /DPAYLOAD=<new-output-folder> /DOUTPUT=<new-output-file.exe> experimental/bamboui/setup.nsi
```

The runtime directory contains the eleven exact files enumerated in the
previous RC2 manifest. Check the official redistribution terms and the bundled
third-party notices; matching local producer files does not establish rights.
The script stages only missing verified runtime files and emits new actual
hashes. Use a fresh candidate manifest for each Setup that is accepted for
release. Original MIT and BamboUI Apache-2.0 notices are included; transitive
runtime/SDK notice completeness is still a release gate.

For a local check, compile `focus_launch_test.cpp` with MSVC `/std:c++20 /utf-8 /EHsc` and run the resulting executable. Run `go test -tags speeddiscgui ./...` for the worker fixtures.

## QA
`--qa-ui` prevents repair actions and automatic checks, and does not persist
preferences/history. `--qa-run 3` explicitly exercises the real read-only tool in
SpeedDisc without user interaction or modifications; only IDs 3, 15 and 17 are
permitted in QA auto-run. `--open-tool 3 en` opens the same SpeedDisc review page,
never automatically starts a command. `--render path.ppm width height light pt
zoomMode page [tool]` is offscreen and read-only; pages 0–11 correspond to Home,
Packages, Cleanup, Diagnostics, Advanced, Settings, About, Workbench, History,
Storage, Hardware, Recovery. `/QA /S /D=<fresh-test-folder>` Setup skips registry
and shortcuts. Normal-mode installation and upgrades must be validated
in disposable standard-user Windows, as must real modifying tool operations,
UAC, keyboard/DPI, startup selection, alert delivery, long-running memory and
background behaviour, update download/installation, and uninstallation
preserving unrelated user files. Do not certify or publish before these gates.
