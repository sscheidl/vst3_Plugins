# Changelog

## 0.1.0 (2026-12-28)

First version. Reads only.

- Protocol core: SysEx stream, dump messages, patch model with 120 fields, NRPN codec.
- Reading from the synth on top of the TAUREON MIDI Engine 0.5.0: edit buffer, program,
  stored patches, and dumps the synth sends by itself.
- Window with all known parameters, `.syx` files, patch in the project state.
- Audio pass-through: optional host input, and an experimental Windows recording device.

Not yet tried with a synth or in a DAW.
