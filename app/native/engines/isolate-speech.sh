#!/bin/sh
# Merge the sherpa-onnx archives into one object that exports only its C API.
# sherpa-onnx is built with the old std::string ABI and llama.cpp-omni with the new one; without
# this the linker merges weak C++ symbols of both and the process aborts at start.
# Usage: isolate-speech.sh SHERPA_LIB_DIR OUT_DIR
set -eu
in=$1 out=$2 tmp=$(mktemp -d)
ld -r --force-group-allocation -o "$tmp/all.o" --whole-archive \
  "$in"/libsherpa-onnx-c-api.a --no-whole-archive \
  --start-group $(ls "$in"/*.a | grep -vE 'c-api|cxx-api|portaudio') --end-group
objcopy --wildcard --keep-global-symbol='SherpaOnnx*' "$tmp/all.o" "$tmp/speech.o"
# objcopy leaves STB_GNU_UNIQUE symbols global: rename them so they cannot meet the other engine's.
nm --defined-only "$tmp/speech.o" | awk '$2 == "u" { print $3, "oihar_speech_" $3 }' > "$tmp/unique"
objcopy --redefine-syms="$tmp/unique" "$tmp/speech.o"
# One ONNX Runtime object asks for an executable stack without needing it.
objcopy --set-section-flags .note.GNU-stack=contents,readonly "$tmp/speech.o"
rm -f "$out/liboihar-speech.a"
ar rcs "$out/liboihar-speech.a" "$tmp/speech.o"
rm -r "$tmp"
