# Voice spike

One Blood process that synthesises a Spanish sentence, transcribes it as a stream, compares
speaker embeddings, then captures a PipeWire sink monitor and transcribes it. It never opens the
microphone.

Tested with Blood 0.0.28 and sherpa-onnx 2.0.4 on Ubuntu 24.04. The engine and models are not in
the repository; place them here, with the models outside the package (Blood refuses symbolic links inside it):

| Path | Content |
|---|---|
| `sherpa/lib` | `sherpa-onnx-v2.0.4-linux-x64-static-lib.tar.bz2` |
| `sherpa/include/c-api.h` | `sherpa-onnx/c-api/c-api.h` at tag `v2.0.4` |
| `vendor/pipewire`, `vendor/spa` | copies of the system PipeWire and SPA headers |
| `../models/asr` | `sherpa-onnx-nemotron-3.5-asr-streaming-0.6b-560ms-int8-2026-06-11` |
| `../models/tts` | `sherpa-onnx-supertonic-3-tts-int8-2026-05-11` |
| `../models/speaker.onnx` | CAM++ `campplus_sv_zh_en_16k.onnx` |

```sh
blood build voz.main --release -o ../voz && cd ..
pactl load-module module-null-sink sink_name=oihar_lab   # prints a module id
./voz &                                               # wait for "capture start"
pw-play --target oihar_lab models/asr/test_wavs/es.wav
pactl unload-module <id>
```
