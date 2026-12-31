# 0002: Voice pipeline

Date: 2026-12-31. Status: accepted. The speaker threshold still has to be tried with
somebody else in the room. The mind's use of audio and `mend` were replaced by
[0003](0003-text-mind-tools-and-safety-gate.md).

## Decision

Two tasks run beside the interface and talk to it only through `Signal`s.

- **Ears** own the microphone. PipeWire gives the microphone and the monitor of the loudspeakers;
  WebRTC AEC3 removes the second from the first, so music and Oihar's own voice both disappear.
  Silero finds speech, a speaker model compares it with the owner, and Parakeet v3 writes it down.
- **Mind** owns MiniCPM-o and Supertonic. Once a phrase is known to be for Oihar, the model receives
  it second by second in listen-only mode, so it has heard almost all of it when the phrase ends.
  The voice starts at the first clause.
- A phrase counts when it starts with the name, or within 8 s of an answer.
- **Interruption**: the voice drops to 30 % as soon as anybody speaks, and stops when the speaker is
  the owner. Another voice brings the volume back.
- The microphone is closed, and no model is loaded, until the person turns listening on.
- The voiceprint stays in `~/.local/share/oihar/voiceprint`, readable by its owner only.

## Choices, measured on 12 recordings of the owner

| Part | Chosen | Instead of | Why |
|---|---|---|---|
| Recognition | Parakeet v3, whole phrase, 0.1 s | Nemotron streaming | English openings were lost ("Tell Marta" became "Marta"); Parakeet got them. Detecting the language, Whisper turbo translated English into Spanish |
| Second opinion | Nemotron | nothing | Parakeet returned one clear phrase empty, and once wrote English in Cyrillic |
| Speaker | CAM++ trained on VoxCeleb | CAM++ zh-en, TitaNet, ResNet, ERes2Net | Rejects every public voice tried. The comparison of the eight models took a clip of the owner over a video for another person, so it says nothing about the rest |
| Echo | WebRTC AEC3 | SpeexDSP | Not compared; no self-triggering seen |

## Consequences

- MiniCPM-o loses some accented letters in Spanish. The engine does not filter them. `mend.blood`
  restores them from a word list (CC BY-SA 4.0).
- Without tools, the model invented appointments and claimed to have deleted files. The prompt now
  forbids it and it refused in every later test, but a prompt is not a guarantee: M4 must show
  as done only what a tool confirmed.
- The gate is a filter, not authentication: a recording of the owner passes it.
