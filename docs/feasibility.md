# Feasibility

Date: 2026-12-30. Reference machine: 24-core x86_64, 93 GB RAM, NVIDIA RTX 4000 SFF Ada
(20 GB), Pop!_OS 24.04 with COSMIC on Wayland.

**Verdict: viable as an experiment.** Blood can host the native parts. The main unknown is how
MiniCPM-o 5.5 performs in Spanish and in real time on this GPU.

## Measured

The spike in `spikes/voice` ran speech recognition, speech synthesis, speaker embedding and
PipeWire capture in one Blood process, on CPU:

| Item | Result |
|---|---|
| Binary | 31.7 MB, engines linked statically; PipeWire, libstdc++ and libc dynamic |
| Build | 1.3 s with prebuilt engine archives |
| Recognition (Nemotron 3.5 streaming, 560 ms, int8) | 6.8 s of audio in 0.63 s; worst 100 ms chunk took 67 ms |
| Synthesis (Supertonic 3, int8) | 6.8 s of audio in 0.75 s |
| Speaker embedding (CAM++) | 50 ms; same voice 0.83-0.88, another voice 0.21-0.30 |
| Capture through a virtual sink | first text after 1.9 s, with playback starting about 0.8 s in |
| Peak memory | 1.2 GB |

Limits of this evidence: three synthetic sentences and one recorded clip, no human at a real
microphone. There were small word errors ("Prometeus", "porti"). ONNX Runtime threads used far
more CPU than expected (98 s of CPU in a 15 s run) and need tuning. The linker warned that one
ONNX Runtime object requests an executable stack; fix this before any release.

sherpa-onnx 2.0.4 static archives contain no espeak-ng symbols, so the GPL reason that made
PIPS split its speech workers into separate processes does not apply to this set.

## Why PIPS mishears

- It uses Whistle, a 17 MB model. pando-assistant measured 9.7 % word error rate on FLEURS and
  13.9 % on MLS in Spanish, against 4.3 % and 6.0 % for Parakeet v3.
- End of speech is detected by energy, not by a neural detector.
- There is no echo cancellation; it goes deaf while it speaks.

NVIDIA's card gives Nemotron 3.5 streaming 4.26 % on FLEURS Spanish at 560 ms (not measured here).

## Blood 0.0.28

Verified by building and running: C FFI, callbacks from C, static C++ archives.
Read in its source, not run: layer-shell overlays, MCP client over stdio with elicitation,
structured concurrency on OS threads.

Gaps and risks:

- Pre-alpha: release 0.0.28 lists 41 removed and 297 changed APIs. Pin the version.
- `ui` needs clang 19+ and wgpu-native, and its layer-shell host offers only full or no
  click-through. A character needs a shaped input region.
- No microphone capture and no D-Bus package found. Capture is solved in C; the screen portal
  needs the same treatment or Pando's tools.
- The ownership checker still accepts some unsafe programs, according to its own documentation.

## MiniCPM-o 5.5 and llama.cpp-omni

From the model repository and the engine source:

- Mixture of experts, 35B total with about 3B active. Apache-2.0 weights, MIT engine.
- Language model: 15.5 GB (mixed quantisation), 21.2 GB (Q4_K_M) or 36.9 GB (Q8_0). Audio,
  speech and vision parts add about 3.5 GB.
- It need not fit in 20 GB of VRAM: the engine has `--n-cpu-moe` / `--cpu-moe` (experts in RAM)
  and `--moe-slot-bank` (experts streamed through a fixed set of slots).
- `tools/omni/omni-ios.h` is already a plain C interface: `omni_ios_create_live`,
  `omni_ios_begin_live` (own system prompt), `omni_ios_process_unit` (one second of 16 kHz
  audio, an optional JPEG and text in; text and 24 kHz audio out), `omni_ios_cut_reply`
  (interruption). It suits Blood's FFI.
- The `TEXT_OUTPUT` flag suggests the model can listen and see while a separate Spanish voice speaks.

To solve or measure:

1. **Spanish.** The card lists only English and Chinese. This is the main risk.
2. **Real time with experts in RAM.** Each one-second unit must take under one second. The only
   published 5.5 figures are for Apple hardware.
3. **Tool calls.** The C interface hard-codes `fc_mode = false`; it needs a small patch.
4. **Expert placement.** The C interface exposes GPU layers and the slot bank, not
   `--n-cpu-moe`; it needs another small patch.
5. **Static CUDA build** and linking it next to ONNX Runtime in one binary.

## Proposed architecture

```
PipeWire capture -> echo cancellation -> voice detection -> speaker gate
                                                                |
          MiniCPM-o 5.5 (llama.cpp-omni, in process) <----------+
                 |  text and tool calls     ^ screen image
                 v                          |
   Spanish voice (or model voice)     screen capture
                 |
      agent loop -> safety gate -> MCP: Pando tools, agentd
                 |
      character overlay (layer-shell), settings
```

A dedicated recogniser (Nemotron 3.5) stays available for wake phrase, live captions and as the
fallback if the omni model fails in Spanish.

The cost of one process: a crash in any engine stops everything. A supervisor restart and saved
state are part of v0.1.

## Milestones

| # | Content | Exit test |
|---|---|---|
| M0 | llama.cpp-omni built with CUDA, tried with Spanish recordings | Transcript and answers judged; time per one-second unit for several expert placements |
| M1 | Engine linked in Blood through the C façade | A spoken Spanish question gets an answer from one process |
| M2 | Echo cancellation, neural voice detection, speaker gate, interruption | Works with loudspeakers and a second speaker in the room |
| M3 | Character overlay on COSMIC: shape, colour, size | Clicks pass outside the character |
| M4 | Agent loop, Pando MCP, agentd, safety gate | Open an app and message an agent by voice, with confirmation when needed |
| M5 | Screen understanding, settings, packaging | v0.1 |

M0 comes first because its result decides the role of MiniCPM-o in the design.

## Useful ideas from actilo and opensky

Local commands that skip the model; guide and dry-run modes; a random number to confirm by
voice; a new capture to check that an action worked; double Esc to stop; replayable routines.
