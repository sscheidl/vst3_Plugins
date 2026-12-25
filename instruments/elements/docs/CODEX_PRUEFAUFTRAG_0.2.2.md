# Review brief: Mendelejew 0.2.2 (second follow-up check)

Date: 2026-12-25. Code: Claude. Reviewer: Codex (four-eyes principle).
Please write the result to `docs/CODEX_REVIEW_0.2.2_NACHPRUEFUNG.md` in this
folder.

## What to review

0.2.2 answers your follow-up check of 0.2.1,
[CODEX_REVIEW_0.2.1_NACHPRUEFUNG.md](CODEX_REVIEW_0.2.1_NACHPRUEFUNG.md)
(EL-R13 to EL-R16, and the two remarks on the texts). What was done about
each finding, and why, is in
[CODEX_REVIEW_0.2.1_UMSETZUNG.md](CODEX_REVIEW_0.2.1_UMSETZUNG.md) (German).

**The reviewed state is commit `0f735ee`** on the branch `elements-0.1.5`
(worktree `.work/elements-0.1.5/wt`, not pushed): `git diff f3c0fe6 0f735ee
-- instruments/elements/engine instruments/elements/source
instruments/elements/adapter instruments/elements/tests` for the code. Your
follow-up report went in unchanged as `59331c3` just before it; this brief
is the commit after it. The binaries in `out/elements-0.2.2/` were built
from the working copy that became `0f735ee`.

Changed: `engine/engine.h`, `engine/engine.cpp`, three lines of
`source/processor.cpp`, one `static_assert` in `source/engine_bridge.h`, a
comment in `adapter/stream_adapter.h`, the two test files, docs, version.
`core/` is untouched; so are the adapter's code, parameters, class IDs,
sound state and window state.

## How to build it

As before (paths relative to the main checkout, `<build>` your own
directory under `.work/`):

```
cmake -S .work/elements-0.1.5/wt -B <build> -G "Visual Studio 18 2026" -A x64 ^
      -DVST3_SDK_ROOT="<main checkout>\external\vst3sdk" ^
      -DCMAKE_CONFIGURATION_TYPES="Debug;Release"
cmake --build <build> --config Release
ctest --test-dir <build> -C Release -R "^elements\."
```

## The changes in short

* **EL-R13.** Only -1 means "no number" (`NoteKey::kNoId`). The processor
  passes `noteId` on as it is; `Impl::SameKey` compares the numbers as they
  are, `Impl::NumberedKey` asks for `kNoId` instead of the sign.
* **EL-R14.** A key that loses its voice while it is down goes into
  `Impl::lost` (`Engine::kLostKeys`, 32 entries, each with the time of its
  strike). It stays silent. Its release consumes its entry and lets go
  nothing: by exact key, or, for a release without a number, as the oldest
  numbered note of that channel and pitch among the sounding and the lost
  ones. Entered from four places: a key taking the voice of a held one
  (`NoteOn`), a voice going with a smaller number of voices
  (`SetPolyphony`), the seventeenth key with one voice (`NoteOn`), and the
  keys of the one-voice list that do not sound when the number goes up
  (`SetPolyphony`). The same key struck again drops its entry;
  `AllNotesOff`, `Reset` and the guard clear the list. On overflow the entry
  remembered longest is dropped, and a release without a number meant for it
  falls back to the oldest sounding note of the pitch, as in 0.2.1. The
  one-voice list of held keys carries the strike time too, so that "oldest"
  is the same question with one voice.
* **EL-R15.** A voice keeps what its DSP plays apart from its key:
  `dsp_note` and `dsp_velocity`. They follow the key except during a fade,
  where they stay with the tone that fades (set when the fade starts in
  `SetPolyphony`, otherwise in `Render` while `fade_left == 0`). The waiting
  key lives in `note`, `velocity` and `key` only and reaches the DSP after
  the restart at the end of the fade. The freeze of pitch and strength of
  0.2.1 is gone; a fading tone follows the tuning again while a key waits.
* **EL-R16.** `ChooseVoice` has one more step before it steals: a fading
  voice whose waiting key is up already, the one let go longest ago.
* **Texts.** README and CHANGELOG on EL-R08 (equal from SPACE 0.1 only with
  the same reverb history) and on the guard (never acted without an injected
  fault).

## Please check

1. **Each finding: fixed?** Your four reproductions: EL-R13 through the
   processor in MONO and POLY 2, velocity-0 path included; EL-R14 in the
   engine (11, 12, 13 in POLY 2) and with the one-voice list overflowing;
   EL-R15 against the same fade without the waiting key, all three ways of
   dropping it; EL-R16 (60, 64, mono, POLY 2, 67 up, 69).
2. **The list of keys without a voice.** Every way a held key can lose its
   voice: is each one entered, and none entered that still sounds? Can an
   entry outlive its key in a way that makes a later release let go nothing
   where it should have let go a note (a hanging note)? Cases worth a look:
   the same number reused by the host for a later note; a release with a
   number for a note that came without one (matches nothing, as before, and
   leaves the entry until the key is struck again, the list overflows or all
   notes go off); a note without a number that is lost and a numbered one
   of the same pitch and channel afterwards.
3. **"Oldest first" for releases without a number.** The comparison is by
   strike time (`stamp`): a sounding voice's stamp is its strike while its
   gate is open; the held list and the lost list carry the strike time. Is
   there a path where a stamp is something else when it is compared?
4. **One voice.** Last-note priority and the fall-back to the key still
   held with the changed `NoteOn` (the strike now comes before the entry in
   the held list, which takes its stamp from it) and `NoteOff`.
5. **The fade.** `dsp_note`/`dsp_velocity`: is there a path where a fading
   voice gets another note or velocity than the tone that fades, or where a
   voice that does not fade plays something other than its key? A voice
   sent away before it was ever rendered fades too, and can have a key
   waiting: its idle block reads `dsp_note` then.
6. **The new step of `ChooseVoice`.** Can it take a voice it should not, or
   pass over one it should take? A waiting key that is replaced loses its
   short strike; its release has already come, so nothing is entered in the
   list for it.
7. **Sample-for-sample claims.** Notes without numbers on one channel play
   as in 0.2.0 and 0.2.1: your hashes against `07959fe` and `f3c0fe6`.
8. **Real-time safety.** The list is fixed in size, searched linearly on
   note events only; nothing allocates.
9. **Tests.** Do the new ones test what they say: the block with -1000 and
   -1001 in `TestNoteKeys`, `TestReleaseOfKeysWithoutVoice`, the third pass
   of the loop and the last part of `TestVoiceWantedWhileFading`
   (`tests/test_engine.cpp`); the two lines with reserved numbers in
   `TestState` (`tests/test_plugin.cpp`)?
10. **Documentation.** README, CHANGELOG and the implementation report
    against the code.

## Known and intended

* A key that lost its voice stays silent until it is struck again; it is
  not given a voice when one becomes free.
* Without numbers in the note-off, "the oldest first" is an assumption: a
  host that releases two notes of one pitch in the other order ends the
  wrong one. Your report says as much.
* A note-off with a number for a note that came without one matches
  nothing.
* The restarted first voice gets no idle block after the guard; unchanged,
  as your report leaves it.
* No automated test of the grip (EL-R07), which you found fixed with your
  own probe.
* Window, DAW and listening tests are the user's.

## Rules

* Change nothing but `instruments/elements/docs/CODEX_REVIEW_0.2.2_NACHPRUEFUNG.md`
  in the worktree. No commit, no push, no branch switch, no stash.
* Leave the main checkout and `.work/kekule-0.4.0/wt` alone; the latter has
  its own brief.
* Build and scratch files go under `.work/elements-0.1.5/`; please remove
  them when you are done.
* New findings continue the numbering from **EL-R17**.

## Results on the build machine

Visual Studio 2026 Build Tools, Release and Debug: builds without errors,
no warning in the plug-in's own code; Steinberg's validator 47 passed, 0
failed in both; `ctest -R "^elements\."` 4 of 4 passed in both.

Each new engine test was run once against the old behaviour: a copy of
`engine.cpp` outside the repository in which each of the four fixes can be
switched off. Each test failed with its fix switched off and all passed with
none switched off. The processor's half of EL-R13 likewise: with the old
line in `Processor::ReadEvents`, `elements.plugin` fails in the block "Two
notes of one pitch from the host".

The comparison program of 0.2.1 (not in the repository) played the same
random input through the engines of `07959fe` (0.2.0), `f3c0fe6` (0.2.1) and
0.2.2: notes without a number on one channel, repeated keys included,
controls, pitch wheel, `AllNotesOff`; 21 runs of 30 s with 1, 2, 4, 8 and 16
voices and with the number of voices changing (no faster than every 20
quanta). No sample differs from either. It does not cover what 0.2.2
changes: numbered notes, several channels, keys on fading voices.

Not checked: window, DAW, listening.
