# SpeedDisc Focus updater (Windows x64)

Build from the repository root with the same Go version as the application:

```powershell
go test ./cmd/speeddisc-focus-update
go build -trimpath -ldflags "-H=windowsgui -s -w" -o <payload>/SpeedDisc-Focus-Update.exe ./cmd/speeddisc-focus-update
```

Use an absolute sibling executable path. The Focus dashboard can launch the helper as follows:

- `SpeedDisc-Focus-Update.exe --check --lang pt --version 0.2.0`: manual check; reports no newer release or failure.
- `SpeedDisc-Focus-Update.exe --quiet --lang en --version 0.2.0`: enabled periodic check; no dialog on no offer or connection failure.
- Change the version argument in step with the installed Focus product version. Exactly one mode is required; Portuguese (default) and English are available.
- The parent should schedule checks only as an enabled preference, while running, with a conservative interval (for example 24 hours). The helper is not a service and creates no autostart entry. A Windows session mutex prevents simultaneous updater checks.

## Release contract

Only public releases of `danielcodemoz/speeddisc` in the format `windows-focus-vX.Y.Z` strictly newer than the installed Focus baseline qualify. Drafts, prereleases, other SpeedDisc product tags, and RC labels do not qualify. The exact asset is `SpeedDisc-Setup-Focus.exe`. The GitHub release JSON must supply a matching canonical HTTPS URL, content length within the supported bounds, and SHA-256 digest. No offer is made for an incomplete or ambiguous release. The official stable release tag and downloadable asset must exist before this feature can offer a real update. An HTTPS connection uses normal TLS verification and permits only the expected official release asset redirect hosts. No authentication, telemetry, external commands or release body execution.

The user is asked before the download starts. The helper saves into its own fresh temporary directory, verifies the exact bytes/size/SHA-256, marks the downloaded EXE with Windows Zone.Identifier (fails closed if unsupported), and requires the user to finish and close both the Focus and any Go review windows. It checks the process snapshot again after explicit final consent; it never terminates any process. Then it hands the verified file to the usual Windows shell with no installer flags, no automatic elevation and no security bypass. The user completes the Setup UI. The parent installer must also protect against a running/reopened application. This is an interactive upgrade flow, not a silent upgrade. No claim that the installer is signed. The installed application remains intact if checking, download or verification fail or the user cancels. Unsuccessful/cancelled staging is removed by exact filenames only; after successfully opening Setup, the verified temporary installer remains so Windows can use it and normal temporary-file cleanup can reclaim it.

## Verification completed

On Windows x64 with Go 1.24.4, six top-level synthetic tests (14 subtests) passed: stable release filtering, refusal of bad or ambiguous assets, exact redirect allowlist, metadata/response bounds, digest/size mismatch rejection, and process-name targeting. GUI helper compiled as Windows-subsystem executable. The tests use mocked responses and do not contact GitHub or execute an installer.

## Required before public distribution

Use a disposable Windows standard-user test VM. Test actual offered stable release, consent/cancel, malicious/truncated download fixture, no-network/no-update, quiet mode while minimized, helper concurrency, process close/recheck, Zone.Identifier presence, normal Windows security checks, normal setup upgrade and uninstall, and previous release preservation. Test release qualification and downloaded hashes for the exact staged product. Do not exercise repair or installation on a real user's machine without their explicit approval.
