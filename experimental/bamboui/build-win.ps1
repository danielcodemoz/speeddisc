param([Parameter(Mandatory=$true)][string]$Sdk, [Parameter(Mandatory=$true)][string]$Output)
$ErrorActionPreference = 'Stop'
# Run in x64 Native Tools Command Prompt / Developer PowerShell. Does not install tools.
$Sdk = (Resolve-Path $Sdk).Path
$Output = [IO.Path]::GetFullPath($Output)
if (Test-Path $Output) { throw 'Output must be a new, dedicated folder.' }
$cl = Get-Command cl.exe -ErrorAction Stop
if (!(Test-Path (Join-Path $Sdk 'lib\bamboo.lib')) -or !(Test-Path (Join-Path $Sdk 'bin\bamboo.dll'))) { throw 'BamboUI Windows x64 SDK missing.' }
New-Item -ItemType Directory -Path $Output | Out-Null
$rc = Get-Command rc.exe -ErrorAction Stop
Push-Location $PSScriptRoot
try {
    & $rc.Source /nologo "/fo$Output\focus.res" "$PSScriptRoot\focus.rc"
    if ($LASTEXITCODE -ne 0) { throw "Resource compilation failed ($LASTEXITCODE)" }
} finally { Pop-Location }
Push-Location $Output
try {
    & $cl.Source /nologo /std:c++20 /EHsc /MD /O2 /utf-8 /DWIN32 /D_WINDOWS "/I$Sdk\include" "$PSScriptRoot\main.cpp" /link "/LIBPATH:$Sdk\lib" bamboo.lib focus.res user32.lib shell32.lib advapi32.lib /SUBSYSTEM:WINDOWS /MANIFEST:NO /ENTRY:mainCRTStartup /OUT:SpeedDisc-Bambo.exe
    if ($LASTEXITCODE -ne 0) { throw "Compilation failed ($LASTEXITCODE)" }
    Copy-Item "$Sdk\bin\bamboo.dll" .
    Copy-Item "$Sdk\LICENSE" 'BamboUI-LICENSE.txt'
    Copy-Item "$PSScriptRoot\..\..\LICENSE" 'SpeedDisc-LICENSE.txt'
    Copy-Item "$PSScriptRoot\README.md" 'LEIA-ME.md'
    Copy-Item "$PSScriptRoot\..\..\winres\icon.png" 'speeddisc-logo.png'
    Copy-Item "$PSScriptRoot\..\..\winres\speeddisc.ico" 'speeddisc.ico'
    Remove-Item -LiteralPath 'main.obj','focus.res' -ErrorAction SilentlyContinue
    Get-FileHash -Algorithm SHA256 -LiteralPath 'SpeedDisc-Bambo.exe','bamboo.dll' | Format-Table -AutoSize
} finally { Pop-Location }
