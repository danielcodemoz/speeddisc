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
Run the standard Go GUI builder, then place its output alongside BamboUI.

```powershell
go test -tags speeddiscgui ./...
go test ./...
.\experimental\bamboui\build-win.ps1 -Sdk <verified-sdk> -Output <new-output-folder>
python scripts/build-gui.py --output <new-output-folder>/SpeedDisc-GUI.exe
python experimental/bamboui/setup-artwork.py <new-output-folder>
makensis /DPAYLOAD=<new-output-folder> /DOUTPUT=<new-output-file.exe> experimental/bamboui/setup.nsi
```

Use official redistributable x64 MSVC CRT, DXC, OpenSSL and the SDK DLL;
record exact file hashes and include relevant notices. Core MIT; BamboUI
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
