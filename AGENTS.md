# AGENTS.md: Oihar

Rules for AI agents working in this repository.

## Read first

1. `docs/brief.md`: requirements, decisions in force and open decisions.
2. `docs/feasibility.md`: what is measured, what is only read, risks, milestones.

The interface, the spoken conversation and the agent loop with its tools exist (`app/`). Understanding
images of the screen does not: do not describe planned parts as existing, in documents or in the interface.

## Decisions in force (product owner, 2026-12-30)

- Written in Blood. C or C++ only behind FFI: engines, PipeWire, Wayland protocol glue.
- First target: Linux x86_64 on Wayland (COSMIC). No other platform until v0.1 works.
- MiniCPM-o 5.5 runs through llama.cpp-omni **inside the Oihar binary**, called from Blood and
  tuned for that model. Not a server and not a child process.
- The model is a mixture of experts: it does not need to fit in VRAM. Experts may live in RAM.
- Oihar is its own agent. Pando is used only as an MCP tool host. agentd is the channel to
  other agents.
- Everything in one binary where possible. Weights are never embedded or committed.
- Spanish and English are both supported, chosen per utterance without a setting.
- The repository is public.

## Conventions

- Everything in the repository is in English. The product speaks Spanish and
  English, and answers in the language the user just used.
- Conventional commits. Commit or push only when the owner asks.
- Public repository: no secrets, client names, private host names or personal paths. Never
  commit voice recordings, voiceprints or screenshots of a real desktop.
- Keep `README.md`, this file and `docs/` in step with the code.
- Record each architecture decision in `docs/adr/NNNN-title.md`.
- In reports, separate what you measured from what a document claims.

## Website

- Edit the templates in `design/*.html` and run `python3 design/build.py`. Never edit
  `site/*.html` by hand. `site/assets/style.css` and `main.js` are edited directly.
- `design/screens.html` imagines the future application. The page must keep saying that those
  screens are previews, and every figure must come from `docs/feasibility.md`.
- No trackers, cookies or third-party requests: `privacy.html` promises it.
- A push to `main` that touches `site/` publishes it (`.github/workflows/pages.yml`).

## Blood

- Pre-alpha, with breaking changes in most releases. Pin one version (evaluated: 0.0.28) and
  upgrade only as a separate change.
- `blood guide` is the reference for the installed version. Do not write Blood from memory.
- `include_dirs` and `c_flags` cannot point outside the package: vendor system headers.
- Two C++ engines in one binary must not share symbols: sherpa-onnx uses the old `std::string`
  ABI and llama.cpp-omni the new one. It links without errors and then aborts at start. Isolate
  engines as `spikes/omni/isolate-speech.sh` does, and always run the binary after linking.
- Library order in `libs` matters for static archives.
- Keep the FFI surface small: opaque `u64` handles, slices in and out, no C++ types.
- Real-time audio callbacks stay in C and write to a lock-free ring that Blood reads.

## Inference engine

- Vendor llama.cpp-omni pinned to a commit (evaluated: `47bc1885`). Keep local changes as small
  patches, so upstream can be followed.
- Call it through the thin C façade `app/native/think.c`, over `llama.h`. The audio encoder
  (`native/engines/hearing.cc`) is optional at run time; the vision part is not linked (ADR 0003).
- Do not rewrite tensor kernels in Blood. Tuning means placement, quantisation, threads, batch
  and cache settings, each justified by a benchmark on the target machine.

## Interface

- The core talks to the interface only through `oihar.model.Signal`. Voice and agent work must
  send signals, not touch surfaces.
- Look at every visual change: `oihar shot VIEW FILE [SCALE]` (moods, talk, empty, agents, look,
  bubble, ask). It uses invented content, so those captures may be public. Captures of the running
  Agents tab show real agent names and may not.
- Every text exists in Spanish and English (`oihar.model.say`).
- Try the voice with virtual PipeWire devices and recordings: `OIHAR_MIC`, `OIHAR_SPEAKER` (node
  names) and `OIHAR_LOG=1`, which writes what is said to the terminal. Never open the owner's
  microphone without being asked. Link the monitor of the virtual speaker to the virtual microphone
  to simulate echo.
- No control may pretend to work. While there is no microphone or model, the interface says so.
- Try overlay changes in a private compositor, never in the owner's session: `cosmic-comp` with
  `COSMIC_BACKEND=winit` inside Xvfb, driven with xdotool. It renders in software, so clicks can
  arrive late.

## Safety

- Actions that delete, send, publish, pay or run commands need confirmation. Classification is
  done in code; a model may add a confirmation but never remove one.
- Voice match is a filter, not authentication: a recording can pass it.
- Fail closed, and always tell the user why something was ignored.
- Spawn processes with argument arrays, never through a shell string built by a model.
- A new tool goes in `acts.tools`, its rule in `acts.gate` (in doubt, ask) and a test of the gate in
  `logic_tests`. What was refused or failed is said with fixed sentences, not by the model.
- Programs that outlive the question go through `hands.launch`; `run` waits for their pipes.
- Notes come only from what the enrolled voice said. Code, not the model, checks them and works out dates.
  `{rest}` in `oihar type` takes notes at once; give it its own `XDG_DATA_HOME` and `XDG_CONFIG_HOME`.
- Test tools with stand-ins for `agentd` and `xdg-open` first in the `PATH`, a private compositor and
  its own session bus (`dbus-run-session`): otherwise Pando reads the owner's real windows.

## Layout

- `tools/`: `release.sh` makes a portable archive and a `.deb` in `dist/` and publishes nothing;
  `deb.sh` makes only the `.deb`, from an unpacked release; `licences.sh` collects
  third-party licences. Raise `VERSION` in `app/src/main.blood` first; tags are `vX.Y.Z`.
- `packaging/`: desktop entry and icon. Their name is the window's `app_id` (`shell.c`): keep them equal.
  The PNG is the SVG at 256 px (`inkscape -w 256`).
- `docs/`: brief, feasibility, `adr/`.
- `blood.sh`: the pinned toolchain. Run it from `app/`: `check`, `test`, `lint`,
  `build oihar.main -o ../oihar`.
- `app/src/`: `app` (loop, input, surfaces), `ui` (window, bubble, confirmation card),
  `creature` (forms and moods), `draw` (painter and text), `model` (state and signals),
  `voice` (tasks `ears` and `mind`), `words` (name, language, sentences),
  `acts` (tools, prompt, safety gate), `hands` (does what was asked: Pando, agentd, applications, long-term memory),
  `vocab` (the names of the person, corrected in each phrase; ADR 0005),
  `memory` (notes, routines and the phrases still to be read again; ADR 0004),
  `typed` (`oihar type`, the conversation from the keyboard),
  `print` (voiceprint, `enroll`, `hear`), `engine` (FFI of the voice), `settings`, `agents` (reads agentd), `story` (demonstration), `shot` (PNG captures).
- `app/native/`: Wayland host in C, generated protocol code and embedded font. `fonts.c` comes
  from `uv run app/tools/fonts.py`; do not edit it.
- `app/native/engines/`: `build.sh` makes the static engines in `lib/` and `include/` (ignored).
- `spikes/m2/`: Python that compares models on recordings. Development only.
- `spikes/omni/`: MiniCPM-o (llama.cpp-omni, CUDA) and sherpa-onnx in one Blood process.
- `spikes/voice/`: Blood + sherpa-onnx + PipeWire in one process. Reference, not product code.

## Sister projects (read only from here)

Ask the owner agent of each project for changes; never edit them from this repository.

- `pando-pal` (PIPS): character forms, speaker gate, agent-mode safety rules.
- `pando-assistant`: speech research and measurements.
- `pando`: MCP tool host (`docs/mcp-server.md`, `docs/desktop-controller.md`).
- `agentd`: mailbox and sessions (`agentd mcp`).
