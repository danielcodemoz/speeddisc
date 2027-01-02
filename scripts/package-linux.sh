#!/bin/bash
# Package the same x64 binary for the desktop, AppImage and portable archive.
set -euo pipefail
cd "$(dirname "$0")/.."
out=$(realpath -m "${1:-dist}")
mkdir -p "$out"
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
app="$stage/AppDir"
deb="$stage/deb"
ver=0.3.3
CGO_ENABLED=0 GOOS=linux GOARCH=amd64 go build -buildvcs=false -trimpath -ldflags='-s -w' -o "$stage/speeddisc" ./cmd/speeddisc-linux
test "$("$stage/speeddisc" --version)" = "SpeedDisc Linux $ver"
install -Dm755 "$stage/speeddisc" "$app/usr/bin/speeddisc"
install -Dm644 winres/icon.png "$app/usr/share/icons/hicolor/256x256/apps/speeddisc.png"
doc="$app/usr/share/doc/speeddisc"
mkdir -p "$doc" "$app/usr/share/applications"
cp LINUX.md "$doc/README.md"
cp LICENSE "$doc/copyright"
cp "$(go env GOROOT)/LICENSE" "$doc/Go.txt"
cp "$(go list -m -f '{{.Dir}}' golang.org/x/sys)/LICENSE" "$doc/golang-x-sys.txt"
cp cmd/speeddisc-linux/web/OFL-*.txt "$doc/"
cat > "$app/usr/share/applications/speeddisc.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=SpeedDisc
Comment=Inspect disk usage, memory and local Linux diagnostics
Comment[pt]=Consultar disco, memória e diagnósticos locais do Linux
Exec=speeddisc
Icon=speeddisc
Terminal=false
Categories=System;Utility;
EOF
desktop-file-validate "$app/usr/share/applications/speeddisc.desktop"
mkdir -p "$deb/DEBIAN"
cp -a "$app/usr" "$deb/"
cat > "$deb/DEBIAN/control" <<EOF
Package: speeddisc
Version: $ver
Architecture: amd64
Maintainer: DanielPro <danielcodemoz@users.noreply.github.com>
Section: utils
Priority: optional
Depends: xdg-utils, coreutils, procps, iproute2, util-linux, libc-bin
Homepage: https://speeddisc.danielpro.dev/
Description: SpeedDisc local Linux diagnostics
 Inspect storage, processes and memory, run read-only commands and
 export reports. Requires a desktop web browser.
EOF
dpkg-deb --root-owner-group --build "$deb" "$out/SpeedDisc-Linux-amd64.deb"
portable="$stage/SpeedDisc-Linux-amd64"
mkdir -p "$portable/licenses"
cp "$stage/speeddisc" "$portable/SpeedDisc-Linux"
cp -R "$doc/." "$portable/licenses/"
cp LINUX.md "$portable/README.md"
tar -C "$stage" -czf "$out/SpeedDisc-Linux-amd64.tar.gz" SpeedDisc-Linux-amd64
ln -s usr/bin/speeddisc "$app/AppRun"
ln -s usr/share/applications/speeddisc.desktop "$app/speeddisc.desktop"
ln -s usr/share/icons/hicolor/256x256/apps/speeddisc.png "$app/speeddisc.png"
ln -s speeddisc.png "$app/.DirIcon"
# Pin both the upstream release asset and digest. Fail closed on rotation.
curl -fsSL --retry 3 -H 'Accept: application/octet-stream' https://api.github.com/repos/AppImage/type2-runtime/releases/assets/657374641 -o "$stage/runtime"
echo "617aa77314d57c8b8e4fae9c3f0b35af7b30d5529cb69e98f64f92510ed98a46  $stage/runtime" | sha256sum -c -
mksquashfs "$app" "$stage/payload" -all-root -noappend -comp gzip -no-progress
image="$out/SpeedDisc-Linux-x86_64.AppImage"
cat "$stage/runtime" "$stage/payload" > "$image"
chmod +x "$image"
(cd "$out" && sha256sum SpeedDisc-Linux-amd64.deb SpeedDisc-Linux-amd64.tar.gz SpeedDisc-Linux-x86_64.AppImage > SHA256SUMS.txt)
