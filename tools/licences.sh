#!/bin/sh
# Writes the licences of everything linked into the binary to the given file. Needs the engines built
# (app/native/engines/build.sh) and the network.
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
work=${OIHAR_ENGINE_WORK:-$root/app/native/engines/work}
out=$1
raw=https://raw.githubusercontent.com
: > "$out"
title() { printf '\n\n======== %s ========\n\n' "$1" >> "$out"; }
file() { title "$1"; cat "$2" >> "$out"; }
web() { title "$1"; curl -fsSL "$raw/$2" >> "$out"; }

file "llama.cpp-omni and ggml" "$work/llama.cpp-omni/LICENSE"
title "miniaudio"; tail -n 48 "$work/llama.cpp-omni/vendor/miniaudio/miniaudio.h" >> "$out"
web "sherpa-onnx" k2-fsa/sherpa-onnx/v2.0.4/LICENSE
web "kaldi-decoder" k2-fsa/kaldi-decoder/master/LICENSE
web "kaldifst and OpenFst" k2-fsa/kaldifst/master/LICENSE
web "kaldi-native-fbank" csukuangfj/kaldi-native-fbank/master/LICENSE
web "kaldi-native-io" csukuangfj/kaldi-native-io/master/LICENSE
web "KISS FFT" mborgerding/kissfft/master/COPYING
web "KISS FFT: BSD-3-Clause" mborgerding/kissfft/master/LICENSES/BSD-3-Clause
web "SentencePiece" google/sentencepiece/master/LICENSE
web "utf8proc" JuliaStrings/utf8proc/master/LICENSE.md
web "ONNX Runtime" microsoft/onnxruntime/v1.28.2/LICENSE
apm=$work/webrtc-audio-processing-v2.1
file "WebRTC audio processing" "$apm/COPYING"
file "WebRTC" "$apm/webrtc/LICENSE"
file "WebRTC: patents" "$apm/webrtc/PATENTS"
for part in third_party/pffft common_audio/third_party/ooura common_audio/third_party/spl_sqrt_floor modules/third_party/fft; do
    file "WebRTC: $part" "$apm/webrtc/$part/LICENSE"
done
file "Abseil" "$apm/subprojects/abseil-cpp-20240722.0/LICENSE"
file "Manrope" "$root/app/native/Manrope-OFL.txt"
for p in "$root"/app/native/protocols/*-client-protocol.h; do
    title "Wayland protocol: $(basename "$p" -client-protocol.h)"
    sed -n '/Copyright/,/\*\//p' "$p" >> "$out"
done
file "Blood standard library" "$root/.tools/toolchain/LICENSE"
file "Blood: third parties" "$root/.tools/toolchain/THIRD-PARTY-NOTICES.md"
file "Blood: Unicode data" "$root/.tools/toolchain/UNICODE-LICENSE.txt"
web "ONNX Runtime: third parties" microsoft/onnxruntime/v1.28.2/ThirdPartyNotices.txt
