#!/bin/sh
# Runs the pinned Blood toolchain in .tools when it is there, with its caches inside this
# repository. Otherwise runs the installed `blood`, which fetches the version the package pins.
root=$(cd "$(dirname "$0")" && pwd)
if [ -x "$root/.tools/toolchain/blood" ]; then
    HOME="$root/.tools/home" BLOOD_TOOLCHAIN=local exec "$root/.tools/toolchain/blood" "$@"
fi
exec blood "$@"
