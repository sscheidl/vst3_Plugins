# vst3_Plugins

Experiments and feasibility studies for developing native C++ **VST3 plug-ins**
directly on the Steinberg VST3 SDK. A recurring theme is porting ARM firmware
written for the Electro-Smith **Daisy Seed3**
([sscheidl/Daisy-Seed](https://github.com/sscheidl/Daisy-Seed)) to desktop
plug-ins.

This is a lab, not a product line: every project states what it is meant to
prove and records what was learned.

## Projects

| Project | Kind | Status |
| --- | --- | --- |
| [Toy Piano Classic](instruments/toy-piano-classic/) | Instrument | 0.3.2: builds, validated, tested and code-reviewed; 0.1.0 loads in Studio One, not yet listened to |
| [Mendelejew](instruments/elements/) | Instrument | 0.2.3: up to 16 voices, octave keys, resize grip, Damping as in Kekulé, true 48 kHz Elements DSP; builds, validated and tested automatically; released by Codex; not tried in a DAW yet. An earlier build played in Studio One |
| [Kekulé](instruments/torus-classic/) | Instrument | 0.4.2: modulation (two LFOs, envelope, sample & hold, mixer; five knobs with a modulation ring each), with the fixes for Codex's reviews of 0.4.0 and 0.4.1; builds, validated and tested automatically; released by Codex, not tried in a DAW yet. 0.3.1 (4, 8 or 16 voices, octave keys, no Plug-in Nap) was released by Codex; 0.1.0 loads and plays in Studio One |
| [Messier](instruments/messier/) | Instrument | 1.0.0-beta.2: granular looper and phase vocoder on a WAV file, bit-exact against the firmware core; round window with galaxies or the waveform, nine looks, one-octave keyboard; builds, validated and tested automatically; released as a GitHub pre-release; played in Studio One |
| [Herschel](instruments/herschel/) (working title) | Synth editor | 0.1.0: editor for the Behringer UB-Xa D, read only: reads and shows patches, `.syx` files, audio pass-through; builds, validated and tested automatically; not yet connected to a synth, not tried in a DAW |

## Layout

| Path | Contents |
| --- | --- |
| [`instruments/`](instruments/) | Plug-ins that generate sound from MIDI (VST3 category `Instrument`) |
| [`effects/`](effects/) | Plug-ins that only process incoming audio (VST3 category `Fx`) |
| [`common/`](common/) | Code shared by several plug-ins. Empty so far |
| [`docs/`](docs/) | [Planning and decisions](docs/PLANUNG.md) and [GUI standard template](docs/GUI_STANDARD_TEMPLATE.md) (German) |
| `external/vst3sdk` | Steinberg VST3 SDK 3.8.0 as a Git submodule |
| `external/taureon-midi-engine` | TAUREON MIDI Engine 0.5.0 as a Git submodule, only for Herschel |
| `scripts/` | Helper scripts |

One directory per plug-in, named in lower-case kebab case. A plug-in is either
an instrument or an effect; if a port yields both, they are two plug-ins that
share their DSP code through `common/`.

## Build

Windows x64 only so far. Needed: CMake 3.25 or newer and Visual Studio 2026
or 2022 (the Build Tools suffice) with the C++ workload. The commands below
use the 2026 presets; for 2022 replace `vs2026` with `vs2022`.

Fetch the SDK once. Only five of its seven parts are needed:

```bash
git submodule update --init external/vst3sdk
```

```bash
git -C external/vst3sdk submodule update --init --depth 1 base cmake pluginterfaces public.sdk vstgui4
```

Herschel also needs the TAUREON MIDI Engine. Without it the other plug-ins still build:

```bash
git submodule update --init external/taureon-midi-engine
```

Then configure, build and test:

```bash
cmake --preset windows-vs2026-x64
```

```bash
cmake --build --preset windows-vs2026-x64-release
```

```bash
ctest --preset windows-vs2026-x64-release
```

Every plug-in build ends with Steinberg's validator run on the result.
Plug-ins land in `build/windows-vs2026-x64/VST3/Release/`. They are not
installed automatically; each project's README says how.

The build also produces `bin/Release/editorhost.exe`, the SDK's minimal host.
It opens a plug-in's window without a DAW:

```powershell
& "build\windows-vs2026-x64\bin\Release\editorhost.exe" "build\windows-vs2026-x64\VST3\Release\Toy Piano Classic.vst3"
```

[scripts/capture-editor.ps1](scripts/capture-editor.ps1) does the same and
saves a picture of that window; it can resize the window and click into it
first. [scripts/resize-benchmark.ps1](scripts/resize-benchmark.ps1) measures
how long the window takes per resize step.

## License

[MIT](LICENSE). Third-party code is listed in
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Messier contains one part under
the LGPL 2.1 or later, its phase vocoder from Csound; see
[its README](instruments/messier/README.md#license).

VST is a registered trademark of Steinberg Media Technologies GmbH.
