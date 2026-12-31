#!/bin/sh
# Fetches and builds the engines into native/engines/{lib,include}. Run once, from anywhere.
# Needs git, curl, cmake, meson, ninja, g++-12 and CUDA 12. Takes a few minutes and about 3 GB.
#   build.sh [speech|echo|model|headers]...    (default: all)
set -eu
here=$(cd "$(dirname "$0")" && pwd)
work=${OIHAR_ENGINE_WORK:-$here/work}
lib=$here/lib inc=$here/include
SHERPA=v2.0.4 APM=v2.1 OMNI=47bc1885
mkdir -p "$work" "$lib" "$inc"

headers() { # Blood refuses include paths outside the package
    rm -rf "$inc/pipewire" "$inc/spa"
    cp -r "$(pkg-config --variable=includedir libpipewire-0.3)/pipewire-0.3/pipewire" "$inc/"
    cp -r "$(pkg-config --variable=includedir libspa-0.2)/spa-0.2/spa" "$inc/"
}

speech() {
    name=sherpa-onnx-$SHERPA-linux-x64-static-lib
    [ -d "$work/$name" ] || curl -fL "https://github.com/k2-fsa/sherpa-onnx/releases/download/$SHERPA/$name.tar.bz2" | tar xj -C "$work"
    curl -fLo "$inc/c-api.h" "https://raw.githubusercontent.com/k2-fsa/sherpa-onnx/$SHERPA/sherpa-onnx/c-api/c-api.h"
    "$here/isolate-speech.sh" "$work/$name/lib" "$lib"
}

echo_canceller() {
    src=$work/webrtc-audio-processing-$APM out=$work/apm
    [ -d "$src" ] || curl -fL "https://gitlab.freedesktop.org/pulseaudio/webrtc-audio-processing/-/archive/$APM/webrtc-audio-processing-$APM.tar.gz" | tar xz -C "$work"
    [ -d "$src/b" ] || (cd "$src" && meson setup b --default-library=static --buildtype=release -Dcpp_args=-fPIC --prefix="$out")
    ninja -C "$src/b" install
    set -- $(ls -d "$src"/subprojects/abseil-cpp-*/)
    g++-12 -O2 -std=c++17 -fPIC -DWEBRTC_LIBRARY_IMPL -DWEBRTC_POSIX -I"$out/include/webrtc-audio-processing-2" -I"$1" \
        -c "$here/apm.cc" -o "$work/apm.o"
    cp "$(find "$out" -name 'libwebrtc-audio-processing-2.a')" "$lib/liboihar-echo.a"
    ar rs "$lib/liboihar-echo.a" "$work/apm.o"
}

model() {
    src=$work/llama.cpp-omni
    if [ ! -d "$src" ]; then
        git clone https://github.com/tc-mb/llama.cpp-omni "$src"
        git -C "$src" checkout "$OMNI"
    fi
    # OIHAR_PORTABLE=1 is for releases: any x86-64 CPU with AVX2 and the NVIDIA cards since Turing,
    # instead of this very machine. It takes far longer to build.
    out=$src/b native=ON cards=${OIHAR_CUDA_ARCH:-89}
    if [ "${OIHAR_PORTABLE:-0}" = 1 ]; then out=$src/rel native=OFF cards=${OIHAR_CUDA_ARCH:-75;80;86;89}; fi
    cmake -S "$src" -B "$out" -DGGML_NATIVE=$native -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF -DGGML_CUDA=ON \
        -DCMAKE_CUDA_ARCHITECTURES="$cards" -DCMAKE_CUDA_HOST_COMPILER=/usr/bin/g++-12 \
        -DCMAKE_C_COMPILER=gcc-12 -DCMAKE_CXX_COMPILER=g++-12 \
        -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DLLAMA_BUILD_TESTS=OFF -DLLAMA_BUILD_EXAMPLES=OFF
    cmake --build "$out" --target llama -j
    # Only the audio encoder of tools/omni: the rest brings its own agent, voice and server.
    for part in "$src/tools/omni/audition.cpp" "$here/hearing.cc"; do
        g++-12 -O2 -std=c++17 -fPIC -I"$src/include" -I"$src/ggml/include" -I"$src/vendor" -I"$src/tools/omni" \
            -c "$part" -o "$work/$(basename "${part%.*}").o"
    done
    rm -f "$lib/liboihar-hearing.a"
    ar rcs "$lib/liboihar-hearing.a" "$work/audition.o" "$work/hearing.o"
    find "$out" -name '*.a' -exec cp {} "$lib/" \;
    cp "$src/include/llama.h" "$src"/ggml/include/ggml*.h "$src/ggml/include/gguf.h" "$inc/"
}

[ $# -gt 0 ] || set -- headers speech echo model
for part in "$@"; do
    case $part in echo) echo_canceller ;; headers | speech | model) $part ;; *) echo "unknown part: $part" >&2; exit 2 ;; esac
done
