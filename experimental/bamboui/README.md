# SpeedDisc Focus — Windows x64 release candidate

A BamboUI 0.0.2 dashboard with the original Go maintenance workbench.
Auto scaling is more restrained (100–135%); manual choices 100/110/120/135%.
All nineteen catalogue entries open their specifically selected native tool
window. Nothing runs automatically. The original confirmation, per-operation
UAC, progress, safe startup selection, optional Winsock reset, TXT/PDF
exports and read-only inspection flow remain in the Go window. This release
candidate deliberately keeps the two windows separate rather than rewriting
maintenance commands in the graphics framework.

## Local build
The BamboUI Windows x64 SDK v0.0.2 ZIP digest is
26aa99f668497c1d14546ed54bb65925bc3901f4523535cc271c1d03fbad3451.
Use x64 MSVC developer PowerShell, Go (go.mod minimum), Python and NSIS 3.
The Focus RC2 revision uses compact icon buttons, click-to-review packages, Settings, About, Troubleshoot and optional background health alerts. Health checks do not modify Windows; update checks use the official GitHub release channel only and require explicit consent before download and normal installer launch. The updater offers only strictly newer official Focus stable tags. There is no autostart, silent install or telemetry. Use the standard Go GUI builder and the separate Focus updater builder.

```powershell
go test -tags speeddiscgui ./...
go test ./...
.\experimental\bamboui\build-win.ps1 -Sdk <verified-sdk> -Output <new-output-folder>
python scripts/build-gui.py --output <new-output-folder>/SpeedDisc-GUI.exe
go test ./cmd/speeddisc-focus-update
go build -trimpath -ldflags '-H=windowsgui -s -w' -o <new-output-folder>/SpeedDisc-Focus-Update.exe ./cmd/speeddisc-focus-update
python experimental/bamboui/setup-artwork.py <new-output-folder>
python experimental/bamboui/stage-runtime.py --payload <new-output-folder> --runtime-dir <verified-runtime-directory> --enhanced
makensis /DPAYLOAD=<new-output-folder> /DOUTPUT=<new-output-file.exe> experimental/bamboui/setup.nsi
```

Before running the staging step, prepare a separate runtime directory with all
11 files enumerated by `payload-rc2.json`: the DXC pair, five CRT DLLs,
OpenSSL pair, OpenSSL licence and producer notices. The manifest records the
exact observed RC2 bytes, hashes, versions and provenance clues. Obtain or
verify these from authorised redistributable distributions; the earlier
producer's local matches are not proof of redistribution clearance. The helper
checks all eleven sources and existing destinations before copying only absent
files, validates pinned inputs and reports all 22 actual enhanced payload hashes (21 for the previous RC2 snapshot). Use
`--payload <existing-payload> --exact-rc2 --setup <existing-setup>` without
`--runtime-dir` to verify the unchanged private candidate without writes.
Changes to compiler versions, libraries, notices, binaries or README require a
fresh inventory, release qualification and digest; never silently ship a
different Setup. Review SDK transitive notices and Microsoft redistribution terms. Core MIT; BamboUI
Apache-2.0; other upstream terms apply. The Setup is a single downloadable
EXE installing local application files per user with optional Desktop shortcut.
The old console and portable packages remain untouched. No operation runs
during installation. For isolated setup QA, /QA /S /D=<new test-only folder>
suppresses shortcut and registry integration. Do not use this switch for
normal installations. Never test destructive operations on a user's machine.

--catalog-check checks the catalogue; --render path.ppm width height light pt
renders the dashboard in a GPU-compatible environment. --open-tool 3 en opens
the specific review window and does not run any operation. Verify installation,
uninstallation, read-only inspection, synthetic clean/report regression,
standard-user confirmation and explicit UAC on a disposable Windows machine
before a stable release. GPU/DPI compatibility and all modifying operations
require further acceptance. Do not describe a release candidate as fully certified.

### Focus UI and QA
`--qa-ui` opens the new UI without reading/writing preferences, scheduling background checks or sending monitor alerts. `--render path.ppm width height light pt zoomMode page` also does not start background workers. Pages 0–6 are Home, Packages, Cleanup, Diagnostics, Advanced, Settings and About. Health and updater settings are saved only after a user changes a setting. The installer refuses locked Focus/review executable files before replacement; confirm this and the ordinary per-user setup in disposable Windows before distribution. Keep the previous exact candidate inventory unchanged; the enhanced build requires a fresh digest and acceptance.
