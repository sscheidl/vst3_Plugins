# Mendelejew

A VST3 instrument around the modal synthesis DSP of the Mutable Instruments
Elements module: bow, blow and strike exciters, a modal resonator, a stereo
reverb. One voice or, since 0.2.0, up to 16, played from MIDI. Version 0.2.3, phase 1 of the project,
with the fixes from the Codex review of 0.1.0
([review](docs/CODEX_REVIEW_0.1.0.md), [what was done](docs/CODEX_REVIEW_0.1.0_UMSETZUNG.md))
and from its follow-up check
([follow-up](docs/CODEX_REVIEW_0.1.1_NACHPRUEFUNG.md), [what was done](docs/CODEX_REVIEW_0.1.1_UMSETZUNG.md)).

What it is meant to prove: that the original DSP, written for a fixed 32 kHz,
can run at a **true internal 48 kHz** and still be the same instrument, in a
form that later serves firmware (Daisy Seed3, ESP32-S3) as well as a plug-in.

**Status: built, validated and tested automatically; 0.1.0 reviewed by Codex,
its five findings fixed in 0.1.1; the follow-up check found one fault in
the fix of the first, fixed in 0.1.2, which Codex checked and found fixed
([check of 0.1.2](docs/CODEX_REVIEW_0.1.2_NACHPRUEFUNG.md)). 0.1.3 only
colours knobs in the window. The user's DAW test on 2026-11-15 confirmed
playability and low observed CPU load, and raised high-note distortion for
investigation. 0.1.4 adds keyboard range controls, reverses Damping (higher
damps more, as in Kekulé) and navigation for future functions. Codex built
it; Claude reviewed it ([review](docs/CLAUDE_REVIEW_0.1.4.md)) and, at the
user's decision, reversed Damping in the parameter itself, which Codex
checked without findings ([check](docs/CODEX_REVIEW_0.1.4.md)). 0.1.5 fixes
the stereo image at low SPACE, shows the tooltips of disabled buttons and
adds a resize grip; 0.2.0 adds polyphony, 1 to 16 voices. Codex reviewed
both ([0.1.5](docs/CODEX_REVIEW_0.1.5.md), [0.2.0](docs/CODEX_REVIEW_0.2.0.md))
and found six faults: two notes of one pitch ended together, and five in
rare situations. 0.2.1 fixes them
([what was done](docs/CODEX_REVIEW_0.2.0_UMSETZUNG.md)). Codex's follow-up
check ([check](docs/CODEX_REVIEW_0.2.1_NACHPRUEFUNG.md)) found them fixed
and four new faults in what 0.2.1 had added: two in which a release ends
the wrong note, two with voices that fade out. 0.2.2 fixes those
([what was done](docs/CODEX_REVIEW_0.2.1_UMSETZUNG.md)). Codex's check of it
([check](docs/CODEX_REVIEW_0.2.2_NACHPRUEFUNG.md)) found them fixed and two
more of the same kinds, each after a change of the number of voices. 0.2.3
fixes those ([what was done](docs/CODEX_REVIEW_0.2.2_UMSETZUNG.md)); Codex
checked and released it, with no new findings
([check](docs/CODEX_REVIEW_0.2.3_NACHPRUEFUNG.md)).**
Details and every measured number are in the
[build report](docs/BUILD_REPORT_0.1.0.md); the measurements of 0.1.1 are in
[DSP_MEASUREMENTS_0.1.1.md](docs/DSP_MEASUREMENTS_0.1.1.md).

> **About the name.** The plug-in is called Mendelejew, after Dmitri
> Mendeleev (in the German spelling), who arranged the elements into the
> periodic table. "Elements" is the name of Mutable Instruments' module, and
> Mutable Instruments asks that derivative works do not keep a module's name
> and never carry the company's ("Mutable Instruments" is a registered
> trademark). In this repository "elements" is the internal name of the
> project only: its directory, branch, build targets and namespaces. This
> software is not made, endorsed or supported by Mutable Instruments.
>
> **The knob colours** are a homage to Mutable Instruments and its founder's
> work: the exciter knobs recall the colours of the Elements module, white
> for contour and bow, magenta for blow, turquoise for strike. Only the
> colours are borrowed, in shades of our own; the window takes nothing else
> from the module's panel, its graphics or its layout.

## What you get

| | |
| --- | --- |
| Plug-in | `Mendelejew.vst3`, vendor TAUREON, category Instrument, Synth |
| Audio | No input, one stereo output: the hardware's two outputs, the sound with its stereo side added on the left and subtracted on the right. Up to SPACE 0.1 both are the same signal; the bare exciter signal the hardware has on the left there is left out (since 0.1.5). No sample beyond ±1 (0 dBFS): the engine's output is soft-limited as on the hardware, and where the host's rate needs conversion, the converted signal is clipped at ±1, which only very loud, bright patches reach |
| MIDI out | The screen keyboard's notes, for the host to record. A note-off that the host's list cannot take is sent again in the next blocks, before any new note-on of that key |
| MIDI | Notes with velocity, note-off, pitch wheel (±2 semitones), six controllers. One voice with last-note priority, or 2, 4, 8 or 16 voices (see Polyphony below). Two notes of one pitch are two keys if the host numbers its notes (VST3 note id, every value but -1) or plays them on two MIDI channels: each is let go on its own (since 0.2.1) |
| Sample rate | The engine always runs at 48 kHz. A 48 kHz host gets its output as it is; at any other host rate a sinc converter follows (about 1 ms latency, reported to the host) |
| Window | Two rows of knobs, the exciters' rings white, magenta and turquoise, the others orange; a status line with the rates in use, a screen keyboard, a grip in the lower right corner to resize it. The keyboard's notes reach the audio thread through a queue of 256 that always keeps room for the release of every key held down; a strike that would take that room is dropped |

## Parameters

Parameter IDs are fixed. The values from 0 to 1 are the hardware's pots,
except Damping, which turns the other way (see below), and the lowest tenth
of Space, where the hardware's exciter output is left out.

| ID | Name | Range | Default | |
| --- | --- | --- | --- | --- |
| 100 | Contour | 0..1 | 1.0 | Envelope of bow and blow: short and percussive to slow and sustained |
| 101 | Bow | 0..1 | 0 | Level of the bow exciter |
| 102 | Bow Timbre | 0..1 | 0.5 | |
| 103 | Blow | 0..1 | 0 | Level of the blow exciter; above two thirds a tube joins in |
| 104 | Flow | 0..1 | 0.5 | Which stretch of air noise |
| 105 | Blow Timbre | 0..1 | 0.5 | |
| 106 | Strike | 0..1 | 0.8 | Level of the strike exciter; above 0.8 the strike itself bleeds into the output |
| 107 | Mallet | 0..1 | 0.5 | From sampled strikes over mallet and plectrum to bouncing particles |
| 108 | Strike Timbre | 0..1 | 0.5 | |
| 109 | Coarse | −30..+30 st | 0 | Whole semitones |
| 110 | Fine | −2..+2 st | 0 | |
| 111 | Geometry | 0..1 | 0.2 | From plates over strings to bars and bells |
| 112 | Brightness | 0..1 | 0.5 | |
| 113 | Damping | 0..1 | 0.75 | **Higher damps more**, the sound gets shorter; the hardware's pot is the mirror image (its 0.25 is this 0.75) |
| 114 | Position | 0..1 | 0.3 | Where the structure is excited |
| 115 | Space | 0..1 | 0.5 | Up to 0.1 dry and the same on both channels; then stereo width; above 0.6 reverb |
| 116 | Freeze | Off, On | Off | Freezes the reverb: what the hardware does when a voltage pushes SPACE to the top |
| 117 | Velocity | 0..100 % | 50 % | How much the key velocity moves the hardware's STRENGTH; at 100 % from −15 dB to +15 dB around the nominal level, at 0 % not at all |
| 118 | Volume | 0..100 % | 100 % | |
| 119 | Pitch Bend | −2..+2 st | 0 | Fed by the pitch wheel; not saved |
| 120 | Polyphony | 1, 2, 4, 8, 16 | 1 | Number of voices, since 0.2.0. Set with the POLY button; the host can show it but not automate it, and no MIDI controller reaches it |

MIDI controllers, on every channel: 21 Geometry, 22 Brightness, 23 Damping,
24 Position, 33 Volume, 91 Space. Whether they arrive is up to the host.

The defaults are the patch the hardware starts with. The hardware's
attenuverters and control voltage inputs have no counterpart: there is
nothing to patch. Its external audio inputs are not there either.

## Polyphony (0.2.0)

The POLY button in the header steps through **1, 2, 4, 8 and 16 voices**: a
click for more, a right-click for fewer, round in a circle. It reads MONO
with one voice and POLY 2 to POLY 16 otherwise, and is lit then. The number
is saved with the project. One voice is the default, and it is the
instrument as it was up to 0.1.5, sample for sample: one gate, last-note
priority, a release falls back to the key still held. Projects saved with
0.1.0 to 0.1.5 load with one voice.

With more than one voice every key has a voice of its own. A voice is the
whole instrument once more: exciters, resonator and reverb, as if that many
modules stood side by side, all set by the same knobs and bent by the same
pitch wheel. Which voice a key gets:

1. its own, if it has one already: a key struck again strikes the same
   resonator, as on the hardware;
2. else one that last played its pitch and whose key is up, for the same
   reason (since 0.2.1; this is what a host that numbers every note needs to
   sound like one that does not);
3. else one whose key is up, the one let go longest ago (a voice that never
   played counts as oldest), so that the notes ringing longest give way
   first;
4. with every key down, the voice struck longest ago. Its note ends; the gate
   closes for half a millisecond so that the new key strikes.

A voice rings on after its key went up, as long as the sound lasts.

What a key is: the pitch, the MIDI channel and, where the host gives one,
its number for the note. Two notes of one pitch that differ in channel or
number are two keys with a voice each while both are held, and each is let
go on its own. Every number counts, the negative ones too; only -1 says
that the note has none (since 0.2.2). The screen keyboard's keys are their
own, apart from the host's.

A key that lost its voice while it was down stays silent until it is struck
again: another key took its voice, the voice went with a smaller number of
voices, or, with one voice, it was the seventeenth key held. Its release is
still its own and lets go no other note. That matters for a host that
numbers its notes but releases them without the number: such a release is
taken for the oldest note of its pitch and channel, sounding or not (since
0.2.2; 32 silent keys are remembered, and with more than that held down
without a voice a note of the pitch may end one release early).

**Level.** The voices are added as they are and go through the output stage
together: a note is as loud with 16 voices as with one. A loud chord is
therefore limited softly at the output, as a single very loud voice always
was (measured with the default sound at full velocity: one key peaks at 0.47,
four keys at 0.99, 8 and 16 touch full scale at the strike). For dense
chords turn the exciter levels down or play softer; Volume sits behind the
limiter and does not undo it.

**Load.** A voice costs only while it sounds: one beyond the first is
computed from its first strike until its key is up and its output has stayed
below −180 dBFS for one second; then it is put back to its start and rests.
Measured on the build machine at 48 kHz with every voice sounding and all
three exciters open, the worst case: 3.3 % of one core with 1 voice, 26 %
with 8, 52 % with 16. Long sounds keep their voices busy for as long as they
ring, and **Freeze** holds each voice's reverb for good: with Freeze on,
every voice that has played keeps being computed.

**Changing the number** while notes sound: voices that stay play on
untouched; those that go fade out within 4 ms. Going down to one voice, the
first voice keeps its key. The remaining voices' sounds are not moved to
other voices, and keys held on them are forgotten: press them again. A voice
that is wanted again while it still fades out finishes its fade first; a key
that finds no other free voice waits those few milliseconds on it (since
0.2.1). The fade is that of the tone the voice played last, with or without
a key waiting; a key that is let go while it waits gives its place to the
next one (since 0.2.2).

## Window and planned extensions (0.1.4, 0.1.5)

The screen keyboard starts at **C3..C5**. Its `<<` / `>>` buttons move it by
12 semitones, from -24 to +24 relative to the old C4..C6 range. The sounding
key is released before a range change. This changes only screen-keyboard
notes (including their MIDI output), not external MIDI or the Coarse control.
Range, zoom, keyboard visibility and selected panel are saved with the project;
version 1 window states remain readable. A project from 0.1.3 or before has no
range saved and opens at the new start, C3..C5, one octave below what it
showed.

The window scales as a whole, from 50 to 200 %, keeping its proportions. Drag
the window's edge where the host offers one, or, since 0.1.5, the grip in the
window's lower right corner: three strokes that light up under the mouse. The
corner follows the mouse; the upper left corner stays where it is.

The five equal-sized header buttons have separate roles:

| Button | Behaviour |
| --- | --- |
| ENG | Show the existing synthesis controls |
| MOD | Replace those controls with the future modulation view; currently a planning placeholder |
| POLY | Since 0.2.0 the number of voices: **MONO -> POLY 2 -> 4 -> 8 -> 16 -> MONO** with a click, backwards with a right-click, without changing panels (see Polyphony above) |
| GEN | Replace synthesis controls with the future generative view; currently a planning placeholder |
| KEYS | Show/hide the keyboard independently of the selected panel |

Damping turns towards **more damping, a shorter sound**, as in Kekulé since
its 0.2.0. The parameter itself has the new sense, so the knob, its value, a
host's automation lane, its generic sliders and MIDI CC 23 all go the same
way; the engine still gets the hardware's value, `1 − Damping`. Projects and
presets saved with 0.1.0 to 0.1.3 (sound state version 1) are mirrored when
they load and sound as before; they are saved again in today's version.
Automation recorded with those versions is not converted and now runs the
other way. The other parameters and the DSP are unchanged.

Freeze is a circular snowflake button next to the SPACE label. Exciter colours
retain the 0.1.3 hardware-inspired white/magenta/turquoise scheme.

MOD is intended for a modulation matrix and LFOs; GEN for melodic MIDI
sequences, stochastic choices and probability. Both remain unimplemented.
[Claude review brief](docs/CLAUDE_PRUEFAUFTRAG_0.1.4.md),
[review](docs/CLAUDE_REVIEW_0.1.4.md).

The high-note investigation is recorded in
[DSP_INVESTIGATION_0.1.4.md](docs/DSP_INVESTIGATION_0.1.4.md). It adds measurements
and an isolated aliasing probe, without changing the sound path.

Playing: every key strikes. If a key goes down while another is held, the gate
closes for half a millisecond first, as a MIDI interface would do it for the
hardware. Letting go of the sounding key hands the pitch back to the most
recent key still held, without a new strike.

Parameter changes glide as the hardware's pots do (it low-passes them; half
way after about 35 ms, Position and Space about twice that). Loading a
project or preset sets everything at once and ends the sounding note.

## The sample rate

The original runs at 32 kHz in blocks of 16 samples. Here the DSP runs at
48 kHz in blocks of 24: the same half millisecond. It is not the 32 kHz code
with a converter behind it; every filter, delay and table is computed for
48 kHz. [UPSTREAM.md](UPSTREAM.md) lists what was changed for that.

The aim was the same instrument, not a different one with a wider band. So
each part is converted to behave in time and frequency as it does at 32 kHz:
a resonator mode rings with the frequency, decay and level it has at 32 kHz,
at any resonance; delays keep their length in seconds; the exciters' filter
keeps its response up to 16 kHz.

Measured against the unchanged original (see the build report):

* The port at 32 kHz **is** the original: 6.1 million samples identical.
* At 48 kHz the fundamental lies within 0.04 cent of the original's (the
  resolution of the measurement), a partial near 6 kHz within 0.1 cent; the
  decay time of either within 2 %.
* Mallet and plectrum sounds agree within 0.2 dB in every band up to
  15.5 kHz; sampled strikes within 1.5 dB up to 12 kHz; blown sounds within
  0.5 dB up to 8 kHz.

What still differs, and why, is listed under "Known differences" below.

**96 kHz: HOLD.** The DSP core accepts 96 kHz, and the same measurements pass
there with one known exception, but the plug-in does not use it: at a 96 kHz
host it runs the engine at 48 kHz and converts. The exception: a very bright
mallet pulse is three times as high and as narrow at 96 kHz and keeps content
far above 16 kHz; the resonator does not respond to that, but the soft limiter
in front of the core's left output does, and the bare exciter signal the core
has there at SPACE 0 (which the plug-in does not play since 0.1.5) comes out
3.5 dB lower. Before the engine follows the host to 96 kHz, that
has to be dealt with, and the plug-in tests and a listening comparison have
to be done at that rate.

## Known differences from the original

* **Sampled strikes** (Mallet below 0.4). The original plays 48 kHz
  recordings at 32 kHz without a filter, which folds their content above
  16 kHz down into the audible band. At 48 kHz they play at almost their
  recorded rate and that aliasing is absent. With the default Strike Timbre
  the bands differ by about 1 dB; with a high Timbre, where the original
  aliases heavily, by up to 5 dB.
* **Above the highest mode.** Between the highest mode of a note and 16 kHz
  the original's level falls to nothing at 16 kHz. Here it does not; that
  region, more than 60 dB below full scale, comes out up to 6 dB higher.
* **Above 16 kHz** the original has nothing. The port has what its filters
  and nonlinearities leave there: below −45 dB re full scale in every case
  measured at 48 kHz, mostly far below.
* **Blown air noise** above 8 kHz is 1 to 3 dB lower: the noise recording is
  interpolated linearly, and from a higher rate that filters differently.
* **Bowed and particle sounds** are driven by a random generator and differ
  from run to run by about 3 dB in the original itself. The port's averages
  lie within that.
* **SPACE below 0.1.** The hardware fades its left output over to the bare
  exciter signal there, so that exciter and resonator can be patched apart;
  the right output stays the resonator. An instrument with one stereo output
  then has its sound on the right alone. Since 0.1.5 the engine holds the DSP
  at 0.1 instead: dry, both channels the same. The right channel is what it
  was, sample for sample. One thing follows from it: the reverb, though not
  heard below 0.1, goes on listening there, and it now hears the centred
  signal. Notes played below 0.1 and SPACE then turned up into the reverb:
  the tail that comes in differs from that of 0.1.4, on both channels. Notes
  played with SPACE at 0.1 or above are as before, sample for sample, as
  long as the reverb heard the same before them: a note struck above 0.1
  while such a different tail still rings is heard together with that tail.
* **More than one voice** is an addition; the hardware has one. Each voice
  is a complete, unchanged DSP part with a reverb of its own, not several
  resonators feeding one reverb: that keeps the core as it is and one voice
  identical to before, and costs a reverb per sounding voice.
* Not included: the string models and the "ominous voice" of later firmware
  versions, the hardware's "signature" (small per-unit differences derived
  from the serial number; the plug-in uses the values of an unseeded unit),
  external audio input.

## Build

From the repository root, as for the other plug-ins (see the
[main README](../../README.md)):

```bash
cmake --preset windows-vs2026-x64
```

```bash
cmake --build --preset windows-vs2026-x64-release
```

```bash
ctest --preset windows-vs2026-x64-release -R elements
```

The build ends with Steinberg's validator run on the plug-in, which lands in
`build/windows-vs2026-x64/VST3/Release/Mendelejew.vst3`. To try it without a
DAW:

```powershell
& "build\windows-vs2026-x64\bin\Release\editorhost.exe" "build\windows-vs2026-x64\VST3\Release\Mendelejew.vst3"
```

To install, copy the `Mendelejew.vst3` folder into a VST3 folder the DAW scans,
usually `C:\Program Files\Common Files\VST3\` (needs administrator rights) or,
for one user, `%LOCALAPPDATA%\Programs\Common\VST3\`. Keep only one copy: both
have the same class IDs. Nothing is installed automatically.

## Layout

| Path | Layer | Contents |
| --- | --- | --- |
| `core/` | 1 | The DSP, adapted to a run-time sample rate, and the stmlib parts it needs. No plug-in framework, no allocation |
| `engine/` | 2 | The instrument: voices and their keys, controls and their smoothing, velocity, pitch wheel, output. `engine.h` and `controls.h` show no DSP type and no framework type; this is what firmware would build on |
| `adapter/` | 3 | Streaming: host block sizes, sample rate conversion, event timing. From Torus Classic |
| `source/` | 4 | VST3 processor, controller, state, window |
| `tests/` | | Three test programs and the unchanged original as reference |
| `docs/` | | Build report, DSP measurements, DAW checklist, review brief, Codex's review and what was done about it |

## Tests

| Test | What it shows |
| --- | --- |
| `elements.dsp` | The core at 32 kHz is the original, bit for bit. At 48 and 96 kHz: a single mode's ringing at every resonance and the resonator's start filters, pitch, decay of single partials, level by band, each against the original. Writes its measurements to `dsp-measurements-Release.md` in the build directory; a Debug build compares fewer scenarios and leaves the measurements out |
| `elements.engine` | Voice and note priority, pitch, the three exciters, the resonator's parameters, reverb and freeze, smoothing, polyphony (one key with 16 voices is the monophonic instrument sample for sample, chords, which voice a key gets, voices going back to rest, changing the number, no allocation), two notes of one pitch told apart by number (negative ones included) or channel, the release of a key that lost its voice (also after a change to one voice and back, and with more such keys than are remembered), a key waiting on a voice that still fades out and what becomes of the fade and of the next key when it is dropped or let go, the guard leaving the other voices as they are (each compared sample for sample with an engine that was spared the situation), 90 s of random input at 48 and 96 kHz and 30 s with up to 16 voices without a non-finite sample or a hanging note, the adapter's timing and block-size independence. Prints the load with 1, 8 and 16 voices |
| `elements.plugin` | The plug-in as a host sees it: buses, notes, two notes of one pitch with note ids or channels, velocity, pitch wheel, automation, state, block sizes, five host sample rates, 64-bit buffers, the screen keyboard's messages, a full keyboard queue (also with UI and audio threads at once) and a full or missing MIDI output list, the output bound at every host rate |
| `elements.provenance` | The files from upstream are what `SHA256SUMS.upstream` says |

## License

MIT, like the repository. The DSP is © Emilie Gillet, MIT; see
[UPSTREAM.md](UPSTREAM.md) and [`licenses/`](licenses/).
