# Oihar

A local-first voice companion for the Linux desktop (Wayland), written in
[Blood](https://blood-lang.org/) as an experiment. An animated character lives on screen,
listens, answers aloud in Spanish or English, and acts on the desktop through MCP tools. Seeing the
screen comes next.

> **Status (2026-12-31): it talks and acts, and cannot see images yet.** It converses in Spanish and
> English, opens applications, reads and operates windows, searches the web and talks to other
> agents, with confirmation when needed. It has been tried with synthetic voices and virtual
> devices, not yet with a person in a room.

## What it aims to be

- **A Skydive-style assistant**: talk while it looks at the screen and drives applications, in
  the spirit of [actilo](https://github.com/HosniBelfeki/actilo) and
  [opensky](https://github.com/saadkamal/opensky). Neither supports COSMIC on Wayland.
- **A character like PIPS** ([pando-pal](https://github.com/digiogithub/pando-pal)): speaker
  recognition, and configurable shape, colour, size and voice.
- **The model inside the binary**: MiniCPM-o 5.5 through llama.cpp-omni, linked in and called from
  Blood. No Python and no separate model server. It reads what a speech recogniser wrote and,
  if you turn it on, hears you too. Its sight is not used yet.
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

### Download

The [releases](https://github.com/digiogithub/oihar/releases) are early test versions for Linux x86_64:

```sh
tar xzf oihar-*-linux-x86_64.tar.gz && cd oihar-*-linux-x86_64 && ./oihar
```

On Debian, Ubuntu and Pop!_OS there is a package, which adds Oihar to the applications menu and brings
in the libraries. Install the NVIDIA driver first, and enable `multiverse` on Ubuntu or `non-free` on
Debian:

```sh
sudo apt install ./oihar_*_amd64.deb
```

They need glibc 2.38 or later (Ubuntu 24.04, Debian 13, Fedora 39), PipeWire, a processor with AVX2, an
NVIDIA card (Turing or later) with its driver, and the CUDA 12 runtime libraries (`libcublas.so.12`,
`libcublasLt.so.12`, `libcudart.so.12`), which are not included in the archive. Models are separate: see Voice.

### Build

To build it you need Linux on Wayland with the layer shell (tried on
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

Put the models in `~/.local/share/oihar/models` (or `OIHAR_MODELS`), about 22 GB:

| Path | Content |
|---|---|
| `asr/` | `sherpa-onnx-nemo-parakeet-tdt-0.6b-v3-int8` |
| `asr-second/` | `sherpa-onnx-nemotron-3.5-asr-streaming-0.6b-560ms-int8-2026-06-11` |
| `tts/` | `sherpa-onnx-supertonic-3-tts-int8-2026-05-11` |
| `vad.onnx`, `speaker.onnx` | `silero_vad.onnx`, `3dspeaker_speech_campplus_sv_en_voxceleb_16k.onnx` |
| `memory.gguf` | `granite-embedding-107m-multilingual-Q8_0.gguf`, from `bartowski/granite-embedding-107m-multilingual-GGUF`. Without it, notes are not found by meaning |
| `omni/` | from `openbmb/MiniCPM-o-5_5-gguf`: `llm.gguf` (Q4_K_M); `audio.gguf` too if the model should hear you |

```sh
./oihar enroll me-1.wav me-2.wav ...   # learn your voice; without this it answers to anybody
./oihar hear phrase.wav                # what it understands, and whether it is you
```

Then turn on "Listen through the microphone" (right click, Look) and start with its name: "Oihar,
what can you do?". After an answer you have 8 seconds to go on without the name. Talk over it to
interrupt. It uses about 2.3 GB of graphics memory; `OIHAR_RAM_LAYERS` (40) sets how many layers
keep their experts in RAM.

By default the model reads the transcript. "Hear your voice, not just read it" (right click, Look)
also gives it the sound, which helps with tone and misheard words. It takes 0.9 GB more and answers
about half a second later. Confirmations never depend on the sound.

### What it can do

| Say something like | It needs |
|---|---|
| "Open the calculator", "open example.org" | `gtk-launch`, `xdg-open` |
| "What is in the notes window?", "press Save", "write milk in the list" | [Pando](https://github.com/digiogithub/pando) in the `PATH` |
| "Will it rain tomorrow?" | Pando; the search goes out to the internet |
| "What are my agents doing?", "tell the garden agent to stop" | [agentd](https://github.com/digiogithub/agentd) in the `PATH` |
| "Remember that I take the bus on Fridays", "forget it" | nothing |
| "When I say cinema mode, open Kodi and look for what is on tonight", then "cinema mode" | what each step needs |
| "Who runs the Faro project?" | Pando, and its knowledge base |

Pressing, writing, sending and forgetting always ask. A card shows exactly what will happen and a
number: say "go ahead" and the number, or press Cancel. Only the enrolled voice can confirm, so run
`oihar enroll` first. `./oihar type` holds the same conversation from the keyboard, for development:
there anybody at the keyboard can confirm.

### Names

A recogniser does not know the names of your projects: it writes "Allen de" for agentd. Tell Oihar once, by
voice: "When you write Allen de I mean agentd", and confirm with the number. Or from a terminal:

```sh
oihar word agentd "allen de" "a gen d"   # a name, and what the recogniser writes instead
oihar word Kubernetes                    # what sounds the same is corrected without more
oihar word --try "restart allen de"      # see what it would understand
oihar word --forget agentd
```

They are in `~/.config/oihar/words.txt`, one on each line, and a change counts from the next phrase. Names
are corrected before anything else reads the phrase, so agents, searches and notes get them right.

### Memory

Oihar takes notes of what you tell it, without being asked: it reads each conversation again when it is
over. Only your voice counts, so it needs `oihar enroll`. What you ask it to remember is saved at once.
Passwords are not kept. Everything is in plain files under `~/.local/share/oihar/memory`, written as you
speak, so turning the computer off loses nothing.

The Memory view shows every note and routine, to pin or forget them, and turns the notes off. There you
also choose the folder where Pando works: its knowledge base is the long-term memory, where Oihar
searches and keeps a copy of the notes, in `oihar/`. By default it is a private one. **If you choose a
folder that is a repository or is shared, your notes go there too.**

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
[SIL Open Font License](app/native/Manrope-OFL.txt). Third-party engines and model weights keep their own licences;
releases carry those of the engines in `THIRD-PARTY.txt`.
