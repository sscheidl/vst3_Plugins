# Changes

## 0.4.2 (2026-12-25)

The four findings of Codex's check of 0.4.1
([review](docs/CODEX_REVIEW_0.4.1.md),
[what was done](docs/CODEX_REVIEW_0.4.1_UMSETZUNG.md)). Built and tested
automatically; released by Codex
([review](docs/CODEX_REVIEW_0.4.2.md)); not in a DAW yet.

* **More than 256 held notes** (TC-R25): one of them struck again could
  leave the envelope's key "held" after every release. Such a note is now
  kept in one place until it is let go.
* **A loop of exactly one host block** (TC-R26) starts anew with every pass.
* **Hosts that round the song position** (TC-R27): while the host's sample
  count runs on and the tempo stays, a small difference no longer sets the
  synchronised sources back in every block. The result is that of an exact
  host, at every block size. A lasting drift is still made good.
* **The end of a drag on a modulation ring** (TC-R28) is told to the host
  once, also if its answer changes the page meanwhile.

Parameters and the state format are unchanged. Only the shell changed;
modulation 0.1.1, engine, core and adapter are as in 0.4.1.

Known, both rare (priority P3) and left for the next version: with a host
that rounds the song position and whose blocks keep step with that rounding,
the synchronised sources can settle up to one rounding step beside the song
(TC-R29); if the window goes while the host is being told that a turn of the
wheel or a Ctrl+click on a modulation ring begins, one more value follows
(TC-R30).

## 0.4.1 (2026-12-25, not released)

The ten findings of Codex's review of 0.4.0
([review](docs/CODEX_REVIEW_0.4.0.md),
[what was done](docs/CODEX_REVIEW_0.4.0_UMSETZUNG.md)). Built and tested
automatically; Codex confirmed the ten fixes, found four more and did not
release it ([review](docs/CODEX_REVIEW_0.4.1.md)); fixed in 0.4.2.

* **SYNC works in every host** (TC-R15): the plug-in now asks the host for
  tempo, song position and transport state. A host that delivers only what
  is asked for left the synchronised sources running free at 120 BPM.
* **Short taps** (TC-R16): a key struck and let go within one 12-sample step
  gives the envelope one step of attack, from MIDI and from the screen, at
  every block size.
* **Two held notes of one pitch** (TC-R17): with the host's note numbers each
  is held on its own; the first release no longer ends the envelope for both.
* **Unordered event lists** (TC-R18): a note-off no longer delays a strike
  that comes after it in the list but before it in time.
* **RATE with SYNC** (TC-R19): the mouse wheel and the arrow keys move by one
  note value; before, they did nothing. The note value that sounds is the
  one displayed, also at the very edge between two.
* **Small jumps of the song** (TC-R20) arrive: by the host's sample count
  whatever their size from two samples on, otherwise from 1 ms on.
* **S&H when the song stops** (TC-R21): the step that is under way goes on;
  no jump to another value.
* **Changing the page** (TC-R22), also by loading a project, ends what the
  mouse still holds on the page that goes, and voids an open list.
* **The white dot** (TC-R23) comes back after an input was off for a moment.
* **MIX as an input of MIX** (TC-R24), which only a host's own parameter list
  could set, is kept and shown as "no source".

Parameters and the state format are unchanged. Component versions:
modulation 0.1.1; engine, core and adapter unchanged.

## 0.4.0 (2026-12-25, not released)

Modulation, as agreed in the draft brief of 2026-11-16 and ordered on
2026-12-25. Built and tested automatically; Codex reviewed it and did not release it
([review](docs/CODEX_REVIEW_0.4.0.md)); fixed in 0.4.1.

* **Five knobs can be modulated:** Tune, Structure, Brightness, Damping and
  Position. Each has a small ring at its lower right: a click opens the list
  of sources, dragging or the mouse wheel sets the depth from −100 to
  +100 %, Ctrl+click sets it to 0. A thin arc around the knob shows the
  range the source sweeps, a dot the value it sounds at.
* **Sources**, common to all voices, on a second page (**MOD**, chosen
  beside the title; **ENG** is the page as it was): two LFOs (four shapes,
  0.05 to 20 Hz or synchronised to the song, retrigger, a modulation input
  for the rate), an envelope (ADSR; its gate is "a key is held"), sample &
  hold (rate, sync, smoothing), a mixer (two inputs, added or multiplied),
  and velocity, mod wheel (CC 1) and aftertouch (channel pressure).
* **Note-offs** are read again, but only for the envelope: the sound still
  rings until it has decayed.
* **Tune** moves by 12 semitones at 100 % and stays on semitones while the
  lock is closed.
* **Song time:** synchronised LFOs and S&H follow the host's tempo and,
  while the song plays, its position.
* **The lock** moved from the lower right of TUNE to its lower left. The
  knobs are 54 instead of 60 units wide.
* **Parameters:** 112 to 147 are new (34 settings, the mod wheel, the
  aftertouch); 148 to 152 are read only, for the window. 100 to 111 are as
  they were.
* **State version 4:** the 34 settings are saved with the project. States of
  versions 1 to 3 load as before, without modulation. The window state is
  version 3 and remembers the page.

Component versions: engine 0.2.1 (unchanged), modulation 0.1.0 (new),
adapter 0.2.2 (room for more kinds of controls; nothing else), shell 0.4.0.

Not changed: the sound while no knob listens to a source (sample for
sample that of 0.3.1, tested), the existing parameters and their IDs, the
MIDI controllers 20 to 74, latency, the number of voices.

Decided by the builder where the draft left it open, to be confirmed in the
DAW test: Tune ±12 semitones; LFO shapes Sine, Triangle, Square, Saw; the
note values of SYNC; the envelope restarts with every strike; 120 BPM while
the host names no tempo; lists and switches not automatable; Excitation,
Filter and Volume not modulated.

## 0.3.1 (2026-11-16)

After Codex's review of 0.3.0 ([review](docs/CODEX_REVIEW_0.3.0.md),
[what was done](docs/CODEX_REVIEW_0.3.0_UMSETZUNG.md)), and two wishes of the
owner. 0.3.0 itself was never released. Codex released 0.3.1 with no new
findings ([review](docs/CODEX_REVIEW_0.3.1.md)).

* **No Plug-in Nap.** The rest report of 0.3.0 is gone: the tail is infinite
  again at all times, the plug-in no longer puts out exact zeros at rest,
  and its output is again the firmware engine's, sample for sample, with no
  exception for rest. That settles the review's points TC-R11 to TC-R13
  (a tail read once at setup, a screen key between the threads, an owed
  note-off). An idle instance costs about 1 % of one core; not worth the
  risk. Silent banks beyond the first are still put away inside the engine.
* **Octave keys** beside the screen keyboard, as in Mendelejew: **<<** and
  **>>** move it by octaves between C2–C4 and C6–C8. It starts at C3–C5
  (before: C4–C6). A held key is let go before the move. Saved with the
  project in the window state, now version 2; version 1 opens at C3–C5.
* **Knob colours** in the shades of Mendelejew; the assignment stays.
* **Order of voices after more voices are chosen (TC-R14).** Documented in
  the README, section Voices: for a while a strike can take a younger voice
  than an older one in another bank. The vendored voice allocation is left
  as it is.

Component versions: engine 0.2.1 (rest removed; banks as in 0.2.0), adapter
0.2.1 (as in 0.2.2: the rest code of 0.3.0 is gone), shell 0.3.1.

Not changed: sound, parameters and their IDs, the sound state (version 3),
MIDI controllers, latency.

## 0.3.0 (2026-11-15, not released)

The three steps agreed during the review of 0.2.0, the knob colours asked
for on 2026-11-15, and the open point of the review of 0.2.1. Built and
tested automatically; not in a DAW yet, and not reviewed yet
([review brief](docs/CODEX_PRUEFAUFTRAG_0.3.0.md)).

* **4, 8 or 16 voices.** Chosen in the window, beside the title; four is the
  default and sounds as before. More voices are more of the same instrument:
  banks of four, each one the firmware's unchanged four-voice engine. A note
  is as loud as it was; a fifth note no longer takes over the first. The
  number of voices is parameter 111, *Polyphony*: saved with the project,
  not automatable, without a MIDI controller. Details in the README, section
  Voices.
* **Rest, for Plug-in Nap.** The plug-in now knows when nothing sounds and
  nothing waits. It then puts out exact zeros, sets the silence flags and
  reports no tail; while anything rings it reports an infinite tail as
  before. A host can use that to stop processing an idle instance. Whether
  Studio One 7 does is for the DAW test to show: PreSonus publishes no rule,
  and its Plug-in Nap was for effects only when it was introduced. Details
  and limits in the README, section Rest.
* **A lock instead of FREE.** The switch beside TUNE is a small padlock in a
  circle, without text: closed, Tune moves in semitones; open, it is free.
  It has a tooltip. The parameter behind it is still 110, *Tune Free*, with
  its meaning unchanged; the lock shows its opposite.
* **Knob rings in three colours**, in memory of the modules this engine
  descends from: white for pitch and output, magenta for the resonator,
  turquoise for the strike. Colours only; see the README, section Window.
* **Tune events of the internal helper (TC-R10).** `ControlEvent` built a
  Tune event without its semitone, which the bridge read as −24. The plug-in
  never used that path; a test did. The helper now passes Tune on to
  `TuneEvent`, and the adapter test checks the semitone that arrives.
* **State version 3**: the eleven saved values now include the number of
  voices. States of versions 1 and 2 load with four voices.
* Install folder in the documents: the development machine keeps its test
  builds in `C:\Program Files\Common Files\VST3\` since 2026-11-15.

One sentence of 0.1.0 to 0.2.2 no longer holds as it stood: the plug-in
delivers the firmware engine's output sample for sample *except at rest*,
where it puts out exact zeros and the firmware what is left of its
resonators, below −180 dBFS. The first note after a rest is the firmware's
again, bit for bit.

Component versions: engine 0.2.0 (banks, rest), adapter 0.3.0 (rest; the
output filter empties itself below −180 dBFS once exact zeros come in).

Not changed: the vendored DSP, the sound of four voices, sample rate
conversion, latency, the IDs and meaning of parameters 100 to 110, MIDI
controllers.

## 0.2.2 (2026-11-15)

The plug-in is now called **Kekulé**, after August Kekulé, who found the
benzene ring (Rings, ring, Kekulé). Decision of the owner. Nothing else
changes: no DSP, parameter or state code is touched.

* Hosts show Kekulé with the accent. The Unicode class info carries it; the
  8-bit class info, which has no defined encoding for an accent, says
  Kekule. The window title shows Kekulé.
* The bundle is `Kekule.vst3`, without the accent. Remove an installed
  `Torus Classic.vst3`: both have the same class IDs.
* Class IDs, parameters and the saved state are unchanged, so projects and
  presets saved with Torus Classic load.
* "Torus Classic" stays the internal name: directory, branch, library and
  test targets, namespaces.
* Codex's review of 0.2.1 is included ([review](docs/CODEX_REVIEW_0.2.1.md)):
  released for the DAW test; its point TC-R10 (P3) is not addressed here.

## 0.2.1 (2026-11-14)

Fixes from the Codex review of 0.2.0 ([review](docs/CODEX_REVIEW_0.2.0.md),
[what was done](docs/CODEX_REVIEW_0.2.0_UMSETZUNG.md)). No new features.

* **Filter after a bypass (TC-R06).** The low-pass kept its old state while
  fully open and gave it back when it was closed again, even after a long
  silence. Its integrators now run all the time; fully open the samples
  still pass exactly as they came.
* **Filter glide at high sample rates (TC-R05).** At 88.2 kHz and above the
  filter control stopped just short of its target, so "off" was never quite
  off. The glide now runs in double precision and lands exactly, at every
  supported rate.
* **Tune at the half semitone (TC-R07).** In a very narrow range around each
  half semitone, the display and the engine could round to different
  semitones. There is now one rounding, from the host's double value, used
  by the display, by automation and by a loaded state.
* **Note-offs of the screen keys (TC-R08).** Letting go of a key could be
  lost when 64 strikes were waiting, or when the host's MIDI output list had
  no room. Releases no longer wait in the queue and are never refused; a
  note-off the host cannot take now comes in a later block, and the host
  never gets a second note-on for a key it already holds.
* **Faulty samples at the output stage (TC-R09).** Filter and limiter now
  turn a sample that is not a number or infinite into silence and bound
  finite ones, so only finite samples leave the plug-in. The engine already
  delivered finite samples; this is a safeguard.
* README and a code comment still said full Damping sustains; since 0.2.0 it
  is Damping 0.

Not changed: engine, sample rate conversion, latency, parameters, state
format, window.

## 0.2.0 (2026-11-14)

Additions asked for after the first DAW test in Studio One.

* **Damping reversed.** A higher value now damps more (shorter sound); 0
  sustains. CC 23 follows. The engine is unchanged: it gets the mirror image.
* **Tune in semitones.** Tune sounds, reads and types in whole semitones. A
  small **FREE** switch beside the knob (parameter 110, *Tune Free*) turns
  free tuning back on. The Tune parameter itself stays continuous for the
  host; the rounding happens where the value meets the engine.
* **Filter.** A new knob (parameter 109, CC 74): a 12 dB per octave low-pass
  over the whole output, 100 Hz to 20 kHz; fully open it does nothing.
* **Limiter.** Last in the chain, after the filter, at the host's sample
  rate: no sample leaves the plug-in above −6 dBFS. Both channels share the
  gain; it drops at once and recovers over about 0.15 s. Below the ceiling
  the signal is untouched. No look-ahead, no latency.
* **Screen keys send MIDI.** The plug-in has an event output, "MIDI Out". A
  strike on the screen keyboard goes out as a note-on, letting go as a
  note-off; held keys are released if the plug-in is deactivated meanwhile.
* **State version 2** stores ten values (filter and FREE added). Version 1
  states from 0.1.x are converted when read: Damping mirrored, filter open,
  FREE on exactly if the saved Tune was no whole semitone.

Consequences worth knowing:

* The limiter changes loud passages. The claim that the plug-in equals the
  firmware engine sample for sample at 48 kHz now holds while the level stays
  below −6 dBFS and the filter is open; the test keeps the Volume at 50 % for
  that reason.
* Existing automation of Damping (and CC 23) now acts the other way round.
  Saved states are converted; automation data in a project is not.
* Filter and limiter run after the sample rate conversion. The filter's
  control is an event like the others and stays independent of the host's
  block size.

Not changed: the engine (`torus-classic.engine` stays 0.1.0), the sample rate
conversion, latency, the note timing rules, the window's size.

Checked for 0.2.0: see `out/torus-classic-0.2.0/logs/` after staging; the
build matrix (VS 2026 Release and Debug, VS 2022 Release), Steinberg's
validator, all CTests and the AddressSanitizer run were repeated on this
state. New or changed tests: `TestOutputStage` (adapter), the firmware
comparison with the two mappings, `TestKeyboardMidiOut`, the version 1
conversion in `TestState`, the new parameters in `TestController`. Window and
DAW behaviour of the additions are for the user to check; no window tests
were added for them.

## 0.1.1 (2026-11-14)

Fixes for the four findings of the Codex review of 0.1.0; see
[docs/CODEX_REVIEW_0.1.0.md](docs/CODEX_REVIEW_0.1.0.md) and
[docs/CODEX_REVIEW_0.1.0_UMSETZUNG.md](docs/CODEX_REVIEW_0.1.0_UMSETZUNG.md).

* A loaded state reaches the engine whole, never mixed with a state loaded at
  the same time (TC-R01).
* A knob tells the host of the begin and end of an edit once, not twice
  (TC-R02).
* With full event queues nothing acts before its time any more; notes and
  each control have queues of their own (TC-R03).
* A knob still held when the window closes ends its edit (TC-R04).

## 0.1.0 (2026-11-14)

First version: the dry Rings/Torus engine of the Daisy firmware *Physical
Modeling* as a VST3 instrument. See
[docs/BUILD_REPORT_0.1.0.md](docs/BUILD_REPORT_0.1.0.md).
