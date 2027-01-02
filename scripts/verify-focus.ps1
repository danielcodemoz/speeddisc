# Isolated Windows CI only. Never run an elevated repair or change the user's installation.
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
if ($env:GITHUB_ACTIONS -ne 'true' -or $env:RUNNER_ENVIRONMENT -ne 'github-hosted') { throw 'Use a disposable GitHub-hosted runner.' }
$work = Join-Path $env:RUNNER_TEMP 'sd-focus'
$src = (Resolve-Path 'experimental/bamboui').Path
python "$src\generate_commands.py" --check
$out = "$work\payload"
$meta = Get-Content "$src\payload-release-0.3.1.json" -Raw | ConvertFrom-Json
New-Item -ItemType Directory $work | Out-Null

function Get-VerifiedFile($url,$file,$hash) {
    curl.exe -fsSL --retry 3 -o $file $url
    if ((Get-FileHash $file).Hash -ne $hash) { throw "Unexpected hash for $file" }
}
function Invoke-CheckedProcess($file,$arguments) {
    $p = Start-Process -FilePath $file -ArgumentList $arguments -PassThru -WindowStyle Hidden -Wait
    if ($p.ExitCode -ne 0) { throw "$file returned $($p.ExitCode)" }
}

Get-VerifiedFile 'https://github.com/Scrakk-Team/bamboui/releases/download/v0.0.2/bambooui-windows-x64-v0.0.2.zip' "$work\sdk.zip" '26aa99f668497c1d14546ed54bb65925bc3901f4523535cc271c1d03fbad3451'
Expand-Archive "$work\sdk.zip" "$work\sdk"
$sdk = (Get-ChildItem "$work\sdk" -Filter bamboo.lib -Recurse | Select-Object -First 1).Directory.Parent.FullName
Get-VerifiedFile 'https://github.com/danielcodemoz/speeddisc/releases/download/windows-focus-v0.3.2/SpeedDisc-Setup-Focus.exe' "$work\previous.exe" 'c32245684187f636c3698226fba3dd8c21aaee46e641487cac7e9131c617143e'
$old = "$work\upgrade"
Invoke-CheckedProcess "$work\previous.exe" "/S /QA /D=$old"
if ((Get-Content "$old\speeddisc-focus.install" -Raw).Trim() -ne 'SpeedDisc 0.3.2') { throw 'Missing old installation' }
'keep' | Set-Content "$old\unrelated.txt"

& "$src\build-win.ps1" -Sdk $sdk -Output $out
python scripts/build-gui.py --output "$out\SpeedDisc-GUI.exe"
go build -trimpath -ldflags '-H=windowsgui -s -w' -o "$out\SpeedDisc-Focus-Update.exe" ./cmd/speeddisc-focus-update
python "$src\setup-artwork.py" $out
foreach ($f in $meta.payload) {
    $name = $f.name
    if ($name -notmatch '^[a-zA-Z0-9._-]+\.(dll|txt)$') { continue }
    if ((Get-FileHash "$old\$name").Hash -ne $f.sha256) { throw "Bad dependency $name" }
    if (!(Test-Path "$out\$name")) { Copy-Item "$old\$name" $out }
}

Push-Location $work
try {
    foreach ($name in 'focus_launch_test','focus_preview_test','health_test','cmd_copy_test','focus_history_test') {
        cl.exe /nologo /std:c++20 /EHsc /utf-8 "$src\$name.cpp" /link advapi32.lib user32.lib shell32.lib
        if ($name -ne 'focus_preview_test') { & ".\$name.exe" }
    }
    $setup = "$work\SpeedDisc-Setup-0.3.3.exe"
    & 'C:\Program Files (x86)\NSIS\makensis.exe' /V2 /INPUTCHARSET UTF8 "/DPAYLOAD=$out" "/DOUTPUT=$setup" "$src\setup.nsi"
    foreach ($dir in @("$work\clean",$old)) {
        Invoke-CheckedProcess $setup "/S /QA /D=$dir"
        if ((Get-Content "$dir\speeddisc-focus.install" -Raw).Trim() -ne 'SpeedDisc 0.3.3') { throw 'Missing version' }
        foreach ($file in Get-ChildItem $out -File -Exclude *.bmp) {
            if ((Get-FileHash "$dir\$($file.Name)").Hash -ne (Get-FileHash $file.FullName).Hash) { throw "Mismatch $file" }
        }
        Invoke-CheckedProcess "$dir\SpeedDisc-Bambo.exe" '--catalog-check'
        & .\focus_preview_test.exe "$dir\SpeedDisc-GUI.exe" "$dir-synthetic"
        if ($dir -eq $old -and (Get-Content "$dir\unrelated.txt") -ne 'keep') { throw 'Unrelated file changed' }
        Invoke-CheckedProcess "$dir\Uninstall.exe" "/S _?=$dir"
        if (Test-Path "$dir\SpeedDisc-Bambo.exe") { throw 'Uninstall failed' }
        if ($dir -eq $old -and (Get-Content "$dir\unrelated.txt") -ne 'keep') { throw 'Unrelated file removed' }
    }
    New-Item -ItemType Directory "$work\verified" | Out-Null
    Copy-Item $setup "$work\verified"
    ((Get-FileHash $setup).Hash.ToLowerInvariant() + '  SpeedDisc-Setup-0.3.3.exe') | Set-Content "$work\verified\SHA256SUMS.txt" -Encoding ascii
} finally { Pop-Location }
