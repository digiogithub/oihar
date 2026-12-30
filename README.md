# Oihar

A local-first voice companion for the Linux desktop (Wayland), written in
[Blood](https://blood-lang.org/) as an experiment. An animated character lives on screen,
listens, answers aloud in Spanish or English, sees the screen when asked, and acts on the desktop
through MCP tools.

> **Status (2026-12-30): inception.** There is no application yet. This repository holds the
> requirements, the feasibility study and two working spikes.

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
captures of a working program. The pages are generated:

```sh
python3 design/build.py       # templates and drawings to site/*.html
bun design/shoot.mjs          # screens and social image to design/out (playwright-core, Chrome)
python3 design/build.py       # again, to convert those captures to WebP (Pillow)
```

## Install and usage

Nothing to install yet. To try the voice spike, see
[spikes/voice/README.md](spikes/voice/README.md); for the omni model,
[spikes/omni/README.md](spikes/omni/README.md).

## Licence

MIT. Third-party engines and model weights keep their own licences.
