# Oihar

A local-first voice companion for the Linux desktop (Wayland), written in
[Blood](https://blood-lang.org/) as an experiment. An animated character lives on screen,
listens, answers aloud in Spanish or English, sees the screen when asked, and acts on the desktop
through MCP tools.

> **Status (2026-12-31): it talks, and cannot do anything else yet.** The character, its windows
> and the spoken conversation work, in Spanish and English. It has been tried with recordings and
> virtual devices, not yet with a person in a room. Agent tools and screen understanding are not
> connected.

## What it aims to be

- **A Skydive-style assistant**: talk while it looks at the screen and drives applications, in
  the spirit of [actilo](https://github.com/HosniBelfeki/actilo) and
  [opensky](https://github.com/saadkamal/opensky). Neither supports COSMIC on Wayland.
- **A character like PIPS** ([pando-pal](https://github.com/digiogithub/pando-pal)): speaker
  recognition, and configurable shape, colour, size and voice.
- **An omni model inside the binary**: MiniCPM-o 5.5 through llama.cpp-omni, linked in and
  called from Blood. No Python and no separate model server.
- **Its own agent**, specialised for local use. Pando is an MCP *tool host*, not the agent;
  agentd carries messages to other agents.
- **One binary**, as far as possible. Model weights are separate downloads.

First target: Linux x86_64 on Wayland (COSMIC), with an NVIDIA GPU.

## Documentation

- [docs/brief.md](docs/brief.md): requirements and open decisions.
- [docs/feasibility.md](docs/feasibility.md): evidence, risks, architecture and milestones.
- [AGENTS.md](AGENTS.md): rules for coding agents.

## Website

`site/` holds the project page, published with GitHub Pages at
<https://digiogithub.github.io/oihar/>. The application screens on it are design previews, not
captures of the program. The pages are generated:

```sh
python3 design/build.py       # templates and drawings to site/*.html
bun design/shoot.mjs          # screens and social image to design/out (playwright-core, Chrome)
python3 design/build.py       # again, to convert those captures to WebP (Pillow)
```

## Install and usage

There are no releases yet. To build it you need Linux on Wayland with the layer shell (tried on
COSMIC), a C compiler, the `wayland-client` and `libpipewire-0.3` development files,
CUDA 12 with `g++-12`, and [Blood](https://blood-lang.org/) 0.0.28:

```sh
app/native/engines/build.sh     # once: fetches and builds the engines
cd app
../blood.sh build oihar.main -o ../oihar
../blood.sh test
```

```sh
./oihar              # the character, in the corner of the screen
./oihar demo         # the same, with a scripted conversation: nothing is heard or done
./oihar shot look look.png 2   # draws a view to a PNG without a desktop, at scale 2
```

### Voice

Put the models in `~/.local/share/oihar/models` (or `OIHAR_MODELS`), about 23 GB:

| Path | Content |
|---|---|
| `asr/` | `sherpa-onnx-nemo-parakeet-tdt-0.6b-v3-int8` |
| `asr-second/` | `sherpa-onnx-nemotron-3.5-asr-streaming-0.6b-560ms-int8-2026-06-11` |
| `tts/` | `sherpa-onnx-supertonic-3-tts-int8-2026-05-11` |
| `vad.onnx`, `speaker.onnx` | `silero_vad.onnx`, `3dspeaker_speech_campplus_sv_en_voxceleb_16k.onnx` |
| `reference.wav` | a few seconds of Spanish speech, 16 kHz mono |
| `omni/` | from `openbmb/MiniCPM-o-5_5-gguf`: `llm.gguf` (Q4_K_M), `vision.gguf`, `audio.gguf`, `tts.gguf`, `MiniCPM-o-5_5-projector-F16.gguf` and `token2wav-gguf/` |

```sh
./oihar enroll me-1.wav me-2.wav ...   # learn your voice; without this it answers to anybody
./oihar hear phrase.wav                # what it understands, and whether it is you
```

Then turn on "Listen through the microphone" (right click, Look) and start with its name: "Oihar,
what can you do?". After an answer you have 8 seconds to go on without the name. Talk over it to
interrupt. It uses about 5.6 GB of graphics memory; `OIHAR_RAM_LAYERS` (40) sets how many layers
keep their experts in RAM.

### Interface

- Drag the character to move it. Clicks outside its body reach what is below.
- Left click opens the conversation; right click opens its look: shape, colour, size, language
  of the windows and reduced motion. Settings live in `~/.config/oihar/settings.toml`.
- The Agents tab lists the agents of [agentd](https://github.com/digiogithub/agentd), read only.
- In the window, Tab, Enter, the arrows and Escape work.

To try the voice spike, see
[spikes/voice/README.md](spikes/voice/README.md); for the omni model,
[spikes/omni/README.md](spikes/omni/README.md).

## Licence

MIT. The embedded font, Manrope, is under the
[SIL Open Font License](app/native/Manrope-OFL.txt). The word lists in
`app/native/lexicon.c` are under CC BY-SA 4.0. Third-party engines and model weights keep their own licences.
