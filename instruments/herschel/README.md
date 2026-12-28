# Herschel

An editor for the **Behringer UB-Xa D** as a VST3 plug-in for Windows x64. Version 0.1.0
reads patches from the synth, shows every parameter it knows, and passes the synth's
audio through to the host.

*Herschel* is a working title and easy to change (see `source/version.h`). The project is
independent: not made, endorsed or supported by Behringer or Music Tribe. *Behringer* and
*UB-Xa* are names of their owners and only say what the editor is for.

**Status: 0.1.0 builds, passes the SDK's validator and its own automatic tests. It has
never been connected to a synth. No DAW has loaded it yet, and nobody has looked at its
window.** The first test at the synth is described step by step in
[docs/TESTANLEITUNG.md](docs/TESTANLEITUNG.md) (German).

## What it does

- Lists the MIDI ports and opens the pair you choose. It proposes ports whose name looks
  like the synth's and never connects by itself.
- Reads the edit buffer (upper or lower patch), the current program, or a stored patch
  A000 to D127.
- Takes in dumps that the synth sends on its own, also a whole bank from its data dump
  menu.
- Shows the patch name, all known parameters with their values, the eight matrix buses
  and the vintage profile. `?` marks a value outside its known range.
- Loads and saves `.syx`. Received bytes are saved exactly as they came. The host project
  keeps the shown patch, the chosen ports and the window size.
- Passes audio through, in two ways described [below](#audio).

**This version only reads.** It sends dump requests and packet answers. One function
sends everything, and it refuses any other message; dump headers and data packets, which
would write to the synth, are among those. Changing sounds, automation, Split/Double and
saving to the synth come later.

## Audio

The UB-Xa D's audio reaches the computer through an audio interface. The plug-in can put
it on its own output:

| Way | How | Delay |
| --- | --- | --- |
| **Host input** | The host sends the audio into the optional input *Audio In* (a sidechain input in most hosts). Always on | none added |
| **Windows device** | AUDIO IN in the window: the plug-in records from a Windows device in shared mode. **Off by default, experimental** | one block plus 20 ms, reported to the host |

Limits of the Windows device: it has to run at the project's sample rate, otherwise the
window says so and it stays silent. Nothing is resampled. If the device and the host run
on different clocks, the buffer runs empty or full now and then; the window counts these
gaps. An offline bounce contains no device audio, because it runs faster than the
recording.

Use one way at a time and turn off direct monitoring in the interface, or you hear the
synth twice. The normal way, an audio track or an external instrument in the DAW, still
works and is the reference to compare with. Notes sent to the plug-in are ignored.

## Verified and not verified

| Verified automatically | Not measured |
| --- | --- |
| Packing, checksums, all message types, truncated, oversized, damaged and reordered messages | Any exchange with a UB-Xa D: whether it answers, how fast, whether it needs answers itself |
| Round trip of every field; unknown bytes stay unchanged | The meaning of values against the synth's own display |
| Reading, repeating, cancelling, losses, a vanishing port, closing in the middle, against a synth made of code | Real MIDI ports. The WinMM part is linked, not run here |
| Same tests of core and session with the address sanitizer | What *Current Program* contains |
| Audio: bit-exact at 0 dB, buffer behaviour, sample formats, missing device | Recording from a real device, its delay, side by side with ASIO |
| State, load and unload in-process, SDK validator (47 tests) | Any DAW; the look of the window |

Optional local tests with real dumps, which are not in this repository: a bank of 128
patches in the older 653-byte format, 512 public patches in the 739-byte format, and a
log of a real UB-Xa. All packets, checksums and names decode, all known fields lie in
their ranges, and the rebuilt files are identical.

Patches of the older format show only the first part (levels, times, name), because the
rest lies elsewhere there.

## Structure

| Folder | Contents | Depends on |
| --- | --- | --- |
| `core/` | SysEx stream, dump messages, patch model, field table, NRPN | Standard C++20 only |
| `session/` | Reading in the background, documents, the window's model | `core`, TAUREON MIDI Engine (core part) |
| `audio/` | Audio return: queue and Windows recording | Windows |
| `source/` | VST3 processor, controller, window | all of the above, WinMM transport, VST3 SDK |
| `tests/` | Automatic tests | |

MIDI input and output come from the owner's
[TAUREON MIDI Engine](https://github.com/sscheidl/TAUREON-Synth-Tool-V4), package 0.5.0
at `d96d252`, as a Git submodule. Its WinMM transport requeues every input buffer outside
the driver's callback, also after errors, limits its queues and closes cleanly. The
UB-Xa's own dump format is implemented here, from protocol facts that
[docs/PROTOCOL.md](docs/PROTOCOL.md) lists with their sources and contradictions.

MIDI, files and device handling never run on the audio thread. The MIDI thread starts
when a window first opens and ends with the plug-in.

## Build and test

As described in the [main README](../../README.md#build), plus the engine:

```bash
git submodule update --init external/taureon-midi-engine
```

The plug-in lands in `build/windows-vs2026-x64/VST3/Release/Herschel.vst3`. To test with
your own dumps, name a file or folder first; without it that test is skipped:

```powershell
$env:HERSCHEL_TEST_SYX = "D:\path\to\dumps"
```

```powershell
ctest --preset windows-vs2026-x64-release -R herschel
```

## License

[MIT](../../LICENSE), like the TAUREON MIDI Engine. Third-party code:
[THIRD_PARTY_NOTICES.md](../../THIRD_PARTY_NOTICES.md).
