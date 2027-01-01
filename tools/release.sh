#!/bin/sh
# Builds a portable release into dist/: a tar.gz with the binary, the licences and the README, a
# .deb, and their checksums. It publishes nothing. The version is the one that the binary says.
#   tools/release.sh
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
OIHAR_PORTABLE=1 "$root/app/native/engines/build.sh" model
(cd "$root/app" && ../blood.sh test && ../blood.sh build oihar.main --release -o ../dist/oihar)
version=$("$root/dist/oihar" version | cut -d' ' -f2)
name=oihar-$version-linux-x86_64
rm -rf "$root/dist/$name"
mkdir -p "$root/dist/$name"
mv "$root/dist/oihar" "$root/dist/$name/"
cp "$root/README.md" "$root/LICENSE" "$root/dist/$name/"
"$root/tools/licences.sh" "$root/dist/$name/THIRD-PARTY.txt"
cd "$root/dist"
tar --owner=0 --group=0 --numeric-owner -czf "$name.tar.gz" "$name"
sha256sum "$name.tar.gz" > "$name.tar.gz.sha256"
"$root/tools/deb.sh" "$name"
# Back to the engines tuned for this machine.
"$root/app/native/engines/build.sh" model
ls -l "$name.tar.gz"
