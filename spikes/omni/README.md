# Omni spike

MiniCPM-o 5.5 (llama.cpp-omni, CUDA) and sherpa-onnx in one Blood process. It asks synthetic
spoken questions in Spanish and English and prints reply and time for each one-second unit.
It never opens the microphone. Results are in `docs/feasibility.md`.

Tested with Blood 0.0.28, CUDA 12.0 and g++-12. Not in the repository:

1. Engine: llama.cpp-omni at `47bc1885`, with `engine-cpu-moe.patch` applied, then

   ```sh
   cmake -B build-static -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF -DGGML_CUDA=ON \
     -DCMAKE_CUDA_ARCHITECTURES=89 -DCMAKE_CUDA_HOST_COMPILER=/usr/bin/g++-12 \
     -DCMAKE_C_COMPILER=gcc-12 -DCMAKE_CXX_COMPILER=g++-12 \
     -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DLLAMA_BUILD_TESTS=OFF -DLLAMA_BUILD_EXAMPLES=OFF
   cmake --build build-static --target omni
   ```

   Copy the `.a` files to `engine/lib` and `tools/omni/omni-ios.h` to `engine/include`.
2. Speech: `./isolate-speech.sh ../voice/sherpa/lib engine/lib`, and copy sherpa's `c-api.h` to
   `engine/include`.
3. Models in `../models`: the ones of the voice spike, plus every GGUF of
   `openbmb/MiniCPM-o-5_5-gguf` (Q4_K_M for the language model) under `../models/omni`,
   including the small `flow_extra.gguf`.

```sh
blood build omni.main --release -o ../omni-spike && cd ..
OMNI_N_CPU_MOE=20 OMNI_TEXT_TEMPERATURE=0 OMNI_TEXT_REPEAT_PENALTY=1.0 ./omni-spike
```

`OMNI_N_CPU_MOE` is the number of layers whose experts stay in RAM.
