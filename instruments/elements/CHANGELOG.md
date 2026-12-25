# Changes

## 0.2.3 (2026-12-25)

Fixes after Codex's second follow-up check
([check of 0.2.2](docs/CODEX_REVIEW_0.2.2_NACHPRUEFUNG.md),
[what was done](docs/CODEX_REVIEW_0.2.2_UMSETZUNG.md)). It found the four
faults of 0.2.1 fixed and two more. Codex checked and released 0.2.3
([check](docs/CODEX_REVIEW_0.2.3_NACHPRUEFUNG.md)); not in a DAW yet.

* With one voice, a key that gets the voice back when a later key is let go
  is as old as it was. In 0.2.2 it counted as young as the key it followed;
  after a change to more voices, a release without the note's number was
  then taken for a younger, silent key of the same pitch, and the note went
  on sounding until the next release (EL-R17).
* A voice that goes with a smaller number of voices fades with the tone it
  played last. In 0.2.2 a key that had taken the voice since the last half
  millisecond, and went with it unheard, gave the fade its pitch and
  velocity (EL-R18). No such order of events comes from a host, where a
  change of the number of voices acts before the notes of the same moment;
  the engine itself allowed it.
* Corrected in the texts: when more than 32 silent keys are remembered and
  the oldest is dropped, a release without a number meant for it is taken
  for the next oldest key of its pitch, silent or sounding, so that a note of
  that pitch may end one release early. 0.2.2 said "the oldest sounding
  note".
* Engine 0.2.3. DSP core, adapter, parameters and states unchanged. Notes
  without numbers on one channel play as in 0.2.0 to 0.2.2, sample for
  sample.

## 0.2.2 (2026-12-25)

Fixes after Codex's follow-up check of 0.2.1
([check](docs/CODEX_REVIEW_0.2.1_NACHPRUEFUNG.md),
[what was done](docs/CODEX_REVIEW_0.2.1_UMSETZUNG.md)). It found the six
faults of 0.1.5 and 0.2.0 fixed and four new ones in what 0.2.1 added.

* Every note number of the host is a number, the negative ones too; only -1
  says that a note has none. VST3 keeps -10000 to -1000 for notes that a
  plug-in makes up, and 0.2.1 took two such notes of one pitch for one key
  (EL-R13).
* A key that lost its voice while it was down keeps its release: its voice
  was taken by another key, went with a smaller number of voices, or, with
  one voice, the key was the seventeenth held. Such a key stays silent as
  before. In 0.2.1 its release, where the host sends it without the note's
  number, let go the note of the same pitch that still sounded (EL-R14).
  32 such keys are remembered; beyond that the one remembered longest is
  dropped, and a release without a number meant for it is taken for the
  next oldest key of its pitch (corrected in 0.2.3: silent or sounding).
* A key that waits on a voice still fading out has no part in the fade. In
  0.2.1 the fading tone took the pitch and velocity of the waiting key when
  that key was dropped before it could play: by all notes off, by fewer
  voices again, or by the guard (EL-R15). The fading tone also follows the
  tuning knobs again while a key waits.
* A key that waited on a fading voice and was let go before the fade ended
  no longer keeps the voice from the next key, which in 0.2.1 took the voice
  of a held key instead (EL-R16). The next key takes its place; with no
  next key the first one still strikes for half a millisecond, as before.
* Corrected in the texts: the guard has never acted in a test or measurement
  without a fault injected for the purpose; and notes played with SPACE at
  0.1 or above are as in 0.1.4 sample for sample only where the reverb heard
  the same before them (EL-R08).
* Engine 0.2.2. DSP core, adapter, parameters and states unchanged. Notes
  without numbers on one channel play as in 0.2.0 and 0.2.1, sample for
  sample.

## 0.2.1 (2026-12-25)

Fixes after Codex's reviews of 0.1.5 and 0.2.0
([0.1.5](docs/CODEX_REVIEW_0.1.5.md), [0.2.0](docs/CODEX_REVIEW_0.2.0.md),
[what was done](docs/CODEX_REVIEW_0.2.0_UMSETZUNG.md)).

* Two notes of one pitch are two keys where the host tells them apart, by
  its number for the note (the VST3 note id) or by the MIDI channel: letting
  one go no longer ends the other, with one voice and with more (EL-R09).
  With more than one voice each has its own voice while both are held; a
  note of a pitch whose voice is free still strikes that voice again. A
  screen key and the same note from the host are two keys as well. A release
  without a number for a note that came with one lets go the oldest such
  note, so nothing hangs.
* The number of voices turned down and up again within 4 ms: a key that
  finds no free voice waits on the voice that is still fading out and
  strikes when the fade is over, instead of taking the voice of a held key
  (EL-R10).
* After the guard against non-finite samples restarted a voice, a key struck
  on another voice in the next quantum strikes (EL-R11), and the other
  voices keep the controls' values during that quantum (EL-R12). The guard
  has never acted in any test or measurement without a fault injected for
  the purpose.
* A move of the resize grip too small for another pixel changes nothing;
  before, the window could be one pixel smaller for a moment (EL-R07).
* Corrected, from 0.1.5: with SPACE below 0.1 the reverb, though not heard,
  goes on listening, and it now hears the centred signal. Notes played there
  and SPACE then turned up: the tail that comes in is not the one of 0.1.4,
  on either channel. Notes played with SPACE at 0.1 or above are as before,
  sample for sample, where the reverb heard the same before them (EL-R08;
  see Known differences in the README).
* Engine 0.2.1, adapter 0.1.1: a note carries its number and channel. DSP
  core, parameters and states unchanged. Notes of different pitches, and a
  key struck twice by a host that does not number its notes, play as in
  0.2.0, sample for sample.

## 0.2.0 (2026-12-25)

Polyphony, at the user's request.

* Up to 16 voices. The POLY button in the window's header steps through
  **1, 2, 4, 8 and 16** (click: more, right-click: fewer; it reads MONO or
  POLY 2 to POLY 16 and is lit with more than one voice). One voice is the
  default and is the instrument as it was, sample for sample, last-note
  priority included.
* With more than one voice every key has a voice of its own: a complete DSP
  part, exciters, resonator and reverb, as in the hardware, sharing the
  controls and the pitch wheel. A key struck again strikes its own voice;
  otherwise a key takes a voice whose key is up, the one let go longest ago;
  with every key down the voice struck longest ago gives way. A voice rings
  on after its key went up.
* The voices are summed as they are and pass the output stage together: a
  note is as loud with 16 voices as with one, and loud chords are limited
  softly there, as one loud voice always was. For dense chords turn the
  exciter levels down; Volume sits behind the limiter.
* Voices that are silent cost nothing: a voice beyond the first is computed
  from its first strike until its key is up and its output has stayed below
  -180 dBFS for a second. Measured: 3.3 % of one core per sounding voice at
  the worst (all three exciters), 26 % with 8 and 52 % with 16 voices
  sounding. A frozen reverb never falls silent: with Freeze on, a voice that
  has played keeps being computed.
* Changing the number while notes sound: voices that stay play on untouched,
  those that go fade out within 4 ms.
* New parameter 120, Polyphony, a list the host shows but does not automate;
  no MIDI controller. Sound state version 3 stores it; versions 1 and 2
  (0.1.0 to 0.1.5) load with one voice and sound as before.
* Engine 0.2.0 (`Engine::SetPolyphony`). DSP core unchanged.

## 0.1.5 (2026-12-25)

Fixes after the user's test in the DAW.

* SPACE below 0.1 no longer puts the sound into the right channel. The
  hardware fades its left output over to the bare exciter signal there, so
  that exciter and resonator can be patched apart; with one stereo output
  that left the resonator on the right alone. The engine now holds the DSP
  at 0.1: up to there the sound is dry and the same on both channels. The
  right channel is as before, sample for sample, and so is everything from
  0.1 up. No parameter, state or DSP core change.
* A disabled button shows its tooltip: POLY (what is planned) and an octave
  button at the end of its range (CL-R04 of Claude's review of 0.1.4). Such
  a button is drawn dim and ignores clicks, but keeps the mouse, which
  VSTGUI needs for the tooltip.
* A grip in the lower right corner of the window resizes it, 50 to 200 % as
  before. Easier to catch than the window's edge, which still works.
* Tests: a failed check ends the test program with exit code 1 instead of a
  crash (the program exited while VSTGUI was still set up).

## 0.1.4 (2026-11-15)

* Screen keyboard starts at C3..C5; octave buttons cover -24..+24 semitones
  relative to the former C4..C6 range, releasing the old note before shifting.
* Damping turns the other way: higher damps more, as in Kekulé since 0.2.0.
  The parameter itself has the new sense (default 0.75), so knob, value,
  automation lanes, generic host sliders and MIDI CC 23 agree; the engine
  gets `1 − Damping`. Saved sounds of 0.1.0 to 0.1.3 (state version 1) are
  mirrored on loading and sound as before; the sound state is now version 2.
  Automation recorded with those versions is not converted. (Codex first
  reversed only the window; changed after Claude's review, finding CL-R01.)
* POLY, still disabled, no longer carries the GEN panel's callback (CL-R02).
* ENG/MOD/GEN switch the body of the panel. MOD and GEN are explicit planning
  placeholders. KEYS independently shows/hides the keyboard in each panel.
* POLY is reserved and disabled pending the Kekulé results: planned cycle
  1 -> 2 -> 4 -> 8 -> 1, without replacing the current panel.
* Freeze is a circular vector snowflake beside the SPACE label, clear of the
  knob ring. The existing 0.1.3 exciter colours are retained.
* Window state v2 stores range and panel, and still reads v1; a project of
  0.1.3 or before opens the keyboard at the new start, C3..C5.
* Added high-note measurements and an isolated output-stage aliasing probe;
  no DSP, limiter or anti-aliasing changes. Reviewed by Claude
  (`docs/CLAUDE_REVIEW_0.1.4.md`); Codex's check of the Damping change open.

## 0.1.3 (2026-11-15)

* The window colours the exciter knobs, in memory of Mutable Instruments:
  white rings for Contour and the bow, magenta for the blow, turquoise for
  the strike, the group names above them in the same colour. The other
  knobs keep the orange ring. Only the colours are borrowed, in shades of
  our own; nothing of the hardware's panel.

No change to the sound, the parameters or the DSP.

## 0.1.2 (2026-11-15)

Fix from Codex's follow-up check of 0.1.1
(`docs/CODEX_REVIEW_0.1.1_NACHPRUEFUNG.md`; what was done:
`docs/CODEX_REVIEW_0.1.1_UMSETZUNG.md`).

* EL-R06: the way 0.1.1 kept releases that found the keyboard queue full
  could let a later strike overtake such a release, which then ended the
  new note. Replaced: every release goes through the one queue again, and
  the queue always keeps room for the release of each key that is down. A
  strike is taken only if that room remains; otherwise it is refused. The
  queue holds 256 notes instead of 64.

No change to the sound or the DSP.

## 0.1.1 (2026-11-14)

Fixes from the Codex review of 0.1.0 (`docs/CODEX_REVIEW_0.1.0.md`; what was
done: `docs/CODEX_REVIEW_0.1.0_UMSETZUNG.md`).

* EL-R01: a release from the screen keyboard that finds its queue full is no
  longer dropped; it is played once the notes queued before it have been
  taken. Strikes that do not fit are still dropped.
* EL-R02: a note-off that the host's MIDI output list does not take, or that
  falls into a block without such a list, is sent again in the next blocks;
  the key gets no new note-on there before it.
* EL-R03: the output stays within ±1 also behind the sample rate converter.
* EL-R04: resonator modes are converted by their poles: frequency and decay
  of their ringing as at 32 kHz at any resonance, not only at high ones.
* EL-R05: the resonator's start filters, which some modes keep for the first
  half millisecond, are converted too.

32 kHz is still the original bit for bit; the measurements against it at 48
and 96 kHz moved by at most 0.1 dB.

## 0.1.0 (2026-11-14)

First version: phase 1 of the Elements project. The plug-in is called
Mendelejew; "Elements", the working title of the first build, remains the
internal project name. The class IDs are those of the first build.

* The DSP of the Mutable Instruments Elements module (bow, blow and strike
  exciters, modal resonator, reverb) from pichenettes/eurorack, adapted to a
  sample rate set at run time. At 32 kHz it is the original bit for bit; the
  instrument runs it at 48 kHz.
* An instrument engine free of plug-in framework types: one voice with
  last-note priority, the hardware's smoothing of its pots, key velocity as
  the hardware's STRENGTH, pitch wheel, the hardware's output conversion.
* A VST3 instrument on that engine: 19 saved parameters and the pitch wheel,
  state, a window with two rows of knobs, a status line and a screen
  keyboard. Streaming adapter, parameter hand-over between the threads and
  windowing are taken from Torus Classic 0.2.0.
* Tests against the unchanged original, which is kept in the repository for
  that purpose only.

Not in this version: more than one voice, the string models and the "ominous
voice" of later firmware versions, external audio input, the engine at
96 kHz in the plug-in (the core supports it; status HOLD).
