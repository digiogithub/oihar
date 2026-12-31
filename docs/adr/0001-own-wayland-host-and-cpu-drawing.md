# 0001: Our own Wayland host, with drawing on the CPU in Blood

Date: 2026-12-31. Status: accepted, reversible.

## Context

The character needs a transparent overlay that lets clicks through outside its body, follows the
pointer when dragged, and stays above other windows. Blood 0.0.28 has no windowing package that
offers the layer shell. The GPU is reserved for the omni model, and the binary should stay whole.

## Decision

- `app/native/shell.c` is a small Wayland client: layer-shell overlays, one ordinary window,
  shared-memory buffers, fractional scale, pointer and keyboard. It holds no policy and draws
  nothing. Blood asks for surfaces, gets a queue of plain events, and hands over pixels.
- Everything visible is drawn in Blood with the pure Blood packages `svg` and `text.font`.
- Text uses Manrope (SIL OFL 1.1), embedded in the binary. `text.font` reads only the old `kern`
  table, so `app/tools/fonts.py` writes one from the font's GPOS data.
- Keys are read as evdev codes. There is no text field, so there is no need for xkbcommon.

## Alternatives

- **wgpu or OpenGL**: smoother effects, but a GPU context beside the model and a large C surface.
- **GTK or Qt**: complete widgets, but not one binary, and layer shell needs another library.
- **A web view**: heavy, and a second process.

## Consequences

- Measured in a private COSMIC session with software rendering, at scale 1: about 1 % of a core
  while the character moves, 0.2 % at rest, 2 % with the window open; 4 MB of memory without the
  window and 11 MB with it. The binary is 1.6 MB, without engines.
- Text entry, complex scripts and screen readers are not covered. Accessibility needs AT-SPI work
  before v1.
- While a button is held, COSMIC reports pointer positions relative to where the surface was at
  the press. Dragging relies on that. Other compositors have not been tried.
