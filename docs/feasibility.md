# Feasibility

Date: 2026-12-30. Reference machine: 24-core x86_64, 93 GB RAM, NVIDIA RTX 4000 SFF Ada
(20 GB), Pop!_OS 24.04 with COSMIC on Wayland.

**Verdict: viable.** MiniCPM-o 5.5 runs inside a Blood binary, faster than real time on this GPU,
and understands Spanish and English. It should listen, see and think; a separate voice should
speak, at least in Spanish. Tests with a human at a real microphone are still missing.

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

Both languages were then tried with automatic detection (`spikes/omni`), one voice for both:
two English sentences and one Spanish sentence came back exact. A Spanish sentence full of
English terms did not ("Haz un commit, sube el branch..." became "Haz un comit subel branch...
in staking"), so technical vocabulary needs biasing or correction. The recogniser does not
report which language it detected: the reply language must come from the text or the model.

Limits of this evidence: a few synthetic sentences and one recorded clip, no human at a real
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
- The `TEXT_OUTPUT` flag suggests the model can listen and see while a separate voice speaks.

### Measured in Spanish and English

`spikes/omni`, Q4_K_M, synthetic questions, text replies except where noted. Each unit is one
second of audio, so anything under 1000 ms is faster than real time.

| Layers with experts in RAM | Peak VRAM | Unit median | p95 | Max |
|---|---|---|---|---|
| 12 | does not fit | | | |
| 16 | 18.5 GB | 181 ms | 255 ms | 384 ms |
| 20 | 16.6 GB | 199-213 ms | 275-281 ms | 323-344 ms |
| 40 | 8.2 GB | 333 ms | 498 ms | 691 ms |

- **Understanding.** Five questions, two languages, all understood, including "commit, branch,
  deploy, staging", which the dedicated recogniser got wrong. One run dropped the commit when
  repeating the request, and others repeated the order instead of describing it.
- **Reply language.** Correct with a Spanish reference voice. Without one, a Spanish question was
  once answered in English.
- **Missing accents.** The model drops some accented vowels in Spanish ("Par s", "r o"). No
  filter in the engine does this. Temperature 0 without repetition penalty reduced it but did
  not remove it. A voice would mispronounce those words.
- **Its own voice.** Its English was transcribed almost exactly; its Spanish was
  unintelligible to the recogniser, even with a Spanish reference voice.

Not tested: images, interruption, tool calls, noise, several speakers, long sessions.

To solve:

1. Accents: correct the text before speaking, or generate the final reply outside duplex mode.
2. Tool calls: the C interface hard-codes `fc_mode = false`; it needs a small patch.
3. Reply pacing: text arrives at a few words per second of audio. For a separate voice, the
   engine must be fed or driven faster than real time while it answers.
4. Packaging: the engine builds as static archives (Ada only, 2 min 20 s) and links into one
   242 MB executable, but the CUDA libraries are still dynamic. sherpa-onnx must be isolated
   first (`spikes/omni/isolate-speech.sh`), because the engines use different `std::string` ABIs.

## Proposed architecture

```
PipeWire capture -> echo cancellation -> voice detection -> speaker gate
                                                                |
          MiniCPM-o 5.5 (llama.cpp-omni, in process) <----------+
                 |  text and tool calls     ^ screen image
                 v                          |
   Spanish / English voice     screen capture
                 |
      agent loop -> safety gate -> MCP: Pando tools, agentd
                 |
      character overlay (layer-shell), settings
```

A dedicated recogniser (Nemotron 3.5) stays for the wake phrase, live captions and as a fallback.

The cost of one process: a crash in any engine stops everything. A supervisor restart and saved
state are part of v0.1.

## Milestones

| # | Content | Exit test |
|---|---|---|
| M0 | llama.cpp-omni built with CUDA, tried with Spanish and English recordings | Transcript and answers judged; time per one-second unit for several expert placements |
| M1 | Engine linked in Blood through the C façade | A spoken question in either language gets an answer in it, from one process |
| M2 | Echo cancellation, neural voice detection, speaker gate, interruption | Works with loudspeakers and a second speaker in the room |
| M3 | Character overlay on COSMIC: shape, colour, size | Clicks pass outside the character |
| M4 | Agent loop, Pando MCP, agentd, safety gate | Open an app and message an agent by voice, with confirmation when needed |
| M5 | Screen understanding, settings, packaging | v0.1 |

As of 2026-12-31:

- **M0, M1**: done, also with recordings of the owner.
- **M2**: built, and passes with recordings and virtual devices. Its exit test, a person with
  loudspeakers and somebody else in the room, is pending.
- **M3**: done, except perching on other windows, which was never in its exit test.
- **M4**: built, and its exit test passes with synthetic voices, virtual devices and a stand-in for
  agentd. Pending: the owner's voice in a room, and a message to a real agent.
- **M5**: only the settings window exists.

### M4, measured

Synthetic voices for the owner and for a stranger, virtual microphone and speaker with echo, windows
in a private compositor. `agentd` was replaced by a script that records what it is asked.

| Item | Result |
|---|---|
| Model in text mode, 40 / 28 / 20 layers of experts in RAM | 2.3 / 8.0 / 11.6 GB of graphics memory |
| First whole sentence written, median of five short questions, 40 / 28 / 20 layers | 1.26 / 1.15 / 0.86 s; the first answer after starting takes about 3 s more |
| First words of an answer | 0.2 to 0.4 s; the voice starts about 1 to 4 s after the phrase is recognised |
| Open an application by voice | a real window opened, about 4 s after the phrase was recognised |
| Message an agent by voice | sent only after the owner said the number on the card |
| Stranger says the right number | rejected (17 % match) |
| Wrong number, "cancel", another subject, Cancel button, 40 s | nothing was done, in all of them |
| No voiceprint | refused, and Oihar says why |
| Instruction hidden in an agent's message | not followed (one message tried) |
| Hearing the sound too (option) | +0.9 GB of graphics memory; first sentence in 1.7 to 2.1 s |
| The sound carries facts that the given transcript lacked | 2 of 2 questions right ("fox and dog", "bread, milk and fruit") |
| Idle CPU | 4.6 % of a core over 20 s |

Seen and not solved: in 2 live runs the first phrase after starting was lost and had to be said again.
A confirmation misheard as "cinta y cuatro" did nothing, as it should. The model sometimes rewords a message to an agent; the card shows the exact text. Pages opened in
the browser were tried only with a stand-in. The calculator, a Flatpak, could not start on the isolated
bus of the test.

### M2, measured

Nine quiet phrases of the owner in two languages, two with loudspeakers on, and one over a video in
which other people speak English. Microphone and speaker were virtual, with the output fed back
60 ms later. Voices of other people come from the public samples of the speech models.

| Item | Result |
|---|---|
| Recognition (Parakeet v3) | only the name "Oihar", "Marta" as "Martha" and one accent wrong in the owner's phrases |
| Speaker, owner | 54-88 % (enrolled with nine of those phrases); over the video, 37-62 % depending on where the phrase is cut |
| Speaker, others | 19 public clips: -12 to 23 %; pieces of 1.6 s: up to 32 %; two pieces with only the video: 1 and 19 % |
| Speaker, through echo cancellation | one owner phrase over noise fell to 26 % and would be rejected |
| Speaker, threshold | 36 % |
| Oihar hearing itself | never, in the answers logged |
| Owner interrupts at full echo | 8 of 8; the first word is sometimes lost |
| Somebody else interrupts | not tried: the clip used for it turned out to be the owner |
| End of speech to voice | about 2 to 4 s, plus 0.6 s to be sure that the phrase ended |
| Load, graphics memory, idle CPU | 8 s, 5.6 GB, 8 % of a core with the window open |

The public clips were recorded with other microphones, which makes them easier to reject than somebody
in the same room. That case is still to be tried.

## Useful ideas from actilo and opensky

Local commands that skip the model; guide and dry-run modes; a random number to confirm by
voice; a new capture to check that an action worked; double Esc to stop; replayable routines.
