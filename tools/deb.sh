#!/bin/sh
# Packs an unpacked release folder of dist/ as a .deb next to it, with its checksum. It publishes nothing.
#   tools/deb.sh dist/oihar-0.1.0-alpha.1-linux-x86_64
set -eu
umask 022
root=$(cd "$(dirname "$0")/.." && pwd)
from=$(cd "$1" && pwd)
app=io.github.digiogithub.Oihar
# "~" sorts before the final version, so 0.1.0 upgrades 0.1.0~alpha.1.
version=$("$from/oihar" version | cut -d' ' -f2 | sed 's/-/~/')
tree=$(mktemp -d)
trap 'rm -rf "$tree"' EXIT
chmod 755 "$tree"

install -Dm755 "$from/oihar" "$tree/usr/bin/oihar"
install -Dm644 "$root/packaging/$app.desktop" "$tree/usr/share/applications/$app.desktop"
install -Dm644 "$root/packaging/$app.svg" "$tree/usr/share/icons/hicolor/scalable/apps/$app.svg"
install -Dm644 "$root/packaging/$app.png" "$tree/usr/share/icons/hicolor/256x256/apps/$app.png"
install -Dm644 "$root/README.md" "$tree/usr/share/doc/oihar/README.md"
{ cat "$from/LICENSE" "$from/THIRD-PARTY.txt"; } > "$tree/usr/share/doc/oihar/copyright"

# CUDA comes from the distribution (libcu*12) or from NVIDIA's repository (cuda-libraries-12-N).
nvidia=
for n in 9 8 7 6 5 4 3 2 1 0; do nvidia="$nvidia | cuda-libraries-12-$n"; done
mkdir "$tree/DEBIAN"
cat > "$tree/DEBIAN/control" <<EOF
Package: oihar
Version: $version
Architecture: amd64
Maintainer: Oihar project <digiogithub@users.noreply.github.com>
Section: utils
Priority: optional
Homepage: https://github.com/digiogithub/oihar
Installed-Size: $(du -sk "$tree/usr" | cut -f1)
Depends: libc6 (>= 2.38), libstdc++6 (>= 12), libgcc-s1, libgomp1, libwayland-client0, libpipewire-0.3-0t64 | libpipewire-0.3-0, libcuda1 | libcuda.so.1, libcublas12$nvidia, libcublaslt12$nvidia, libcudart12$nvidia
Recommends: pipewire, xdg-utils, libgtk-3-bin, zenity
Description: local-first voice companion for the Wayland desktop
 An animated character that listens, answers aloud in Spanish or English and
 acts on the desktop, with a language model that runs on this computer.
 .
 It needs a processor with AVX2 and an NVIDIA card (Turing or later). The
 models, about 22 GB, are not included: see /usr/share/doc/oihar/README.md.
EOF
(cd "$tree" && find usr -type f -exec md5sum {} + > DEBIAN/md5sums)

# GitHub changes "~" in the names of release files, so the file uses "-" as the tags do.
out=oihar_$(echo "$version" | tr '~' '-')_amd64.deb
cd "$root/dist"
dpkg-deb --root-owner-group -Zxz --build "$tree" "$out"
sha256sum "$out" > "$out.sha256"
ls -l "$out"
