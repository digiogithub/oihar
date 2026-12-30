# Brief

Date: 2026-12-30.

## Goal

A different take on PIPS: a voice companion that is understood and understands well, sees the
screen, acts on the desktop, and runs locally as one Blood binary.

## Requirements

| # | Requirement |
|---|---|
| R1 | Speech recognition in Spanish clearly better than PIPS today |
| R2 | Modern, clearly intelligible Spanish text-to-speech |
| R3 | Speaker recognition: ignore voices other than the enrolled user |
| R4 | Character with configurable shape, colour and size, as in PIPS |
| R5 | Skydive-style use: talk while it sees the screen and drives applications |
| R6 | MiniCPM-o 5.5 through llama.cpp-omni inside the binary, tuned for that model |
| R7 | Pando's MCP tools for extra capabilities; Pando is not the agent |
| R8 | agentd to communicate with other agents |
| R9 | One binary where possible, no Python at run time |
| R10 | Written in Blood, as an experiment |
| R11 | First version for Linux on Wayland |

## Open decisions

| # | Question | Proposal |
|---|---|---|
| Q1 | What if MiniCPM-o does not handle Spanish well enough? | Keep it for vision and reasoning; use the dedicated Spanish speech path of `feasibility.md` |
| Q2 | Which voice for Spanish output? | Supertonic 3 first; compare by ear with others. Check the weight licence |
| Q3 | Overlay: patch Blood's `ui` package or write our own layer-shell host? | Own small host, reusing the PIPS design |
| Q4 | Licence | MIT, as in PIPS (assumed) |
