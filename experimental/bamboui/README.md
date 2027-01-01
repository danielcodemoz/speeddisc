# SpeedDisc — BamboUI portable preview

Separate experimental native UI using the official BamboUI 0.0.2 x64 SDK (C++20).
The existing Go GUI and CLI are untouched. The 19 entries in the catalogue are
generated from SpeedDisc's own menu and bilingual strings. PT/EN, light/dark,
category selection, detail panel and explicit simulation are implemented.
The simulation never calls the maintenance engine; no commands, registry
changes, startup edits, deletion, administrator rights or network are requested.
**Read system** explicitly requests just physical memory and system drive
capacity via read-only Win32 queries. No files are listed or opened.

This is not a replacement for the production edition; engine execution, reports
and updater remain pending. The GUI must be validated on a real Windows x64
standard-user session before distribution (at 100 and 125% DPI, theme, language,
category and tool selection, run simulation, resizing and keyboard navigation).

## Build locally, no install or publishing

Use the BamboUI official SDK release v0.0.2:
https://github.com/Scrakk-Team/bamboui/releases/tag/v0.0.2

Windows x64 ZIP SHA-256:
`26aa99f668497c1d14546ed54bb65925bc3901f4523535cc271c1d03fbad3451`.
Verify its digest before extracting. Use the x64 MSVC developer environment
(C++20, matching Windows SDK); the compiler is not bundled. If desired,
regenerate the catalogue with `python experimental/bamboui/generate_catalog.py`.
From that prompt run:

```powershell
.\experimental\bamboui\build-win.ps1 -Sdk <extracted-sdk-folder> -Output <new-output-folder>
```

The portable directory contains SpeedDisc-Bambo.exe and bamboo.dll; leave the DLL
beside the EXE. The official SDK DLL also needs OpenSSL 3 x64, the matching MSVC x64 CRT and the Microsoft DirectX Shader Compiler (`dxcompiler.dll` and `dxil.dll`). Resolve these from verified, compatible, redistributable sources and include their licences as applicable for local portability; do not download arbitrary DLLs. Check the complete portable directory with a process-specific clean PATH. No installer, release, setup or production changes.
Core SpeedDisc MIT; BamboUI Apache-2.0; respect upstream third-party licences.

Linux source smoke: `g++ -std=c++20 -I<SDK>/include main.cpp -L<SDK>/lib -lbamboo -o preview`.
`--catalog-check` asserts the 19 generated records; `--render path.ppm`
requires a working headless GPU backend and fails on blank output.
