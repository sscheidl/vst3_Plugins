# Review brief: Mendelejew 0.2.3 (third follow-up check)

Date: 2026-12-25. Code: Claude. Reviewer: Codex (four-eyes principle).
Please write the result to `docs/CODEX_REVIEW_0.2.3_NACHPRUEFUNG.md` in this
folder.

## What to review

0.2.3 answers your second follow-up check,
[CODEX_REVIEW_0.2.2_NACHPRUEFUNG.md](CODEX_REVIEW_0.2.2_NACHPRUEFUNG.md)
(EL-R17, EL-R18, and the remarks on the changelog's overflow sentence and on
the overflow test). What was done, and why, is in
[CODEX_REVIEW_0.2.2_UMSETZUNG.md](CODEX_REVIEW_0.2.2_UMSETZUNG.md) (German).

**The reviewed state is commit `72b55fc`** on the branch `elements-0.1.5`
(worktree `.work/elements-0.1.5/wt`, not pushed): `git diff 0f735ee 72b55fc
-- instruments/elements/engine instruments/elements/tests` for the code.
Your second follow-up report went in unchanged as `e8d68ec` just before it;
this brief is the commit after it. The binaries in `out/elements-0.2.3/`
were built from the working copy that became `72b55fc`.

Changed in code: `engine/engine.cpp` (two places) and comments in
`engine/engine.h`; the two test files; docs; version. Processor, adapter and
`core/` are untouched; so are parameters, class IDs, sound state and window
state.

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

* **EL-R17.** The one-voice fall-back in `Engine::NoteOff` copies the held
  key's `stamp` into the voice together with note, velocity and key. With
  that, a voice whose gate is open carries the strike time of its key on
  every path.
* **EL-R18.** `SetPolyphony` no longer overwrites `dsp_note` and
  `dsp_velocity` when a fade starts on a voice that has been rendered
  (`used`): the fade is that of the tone the DSP played last. A voice never
  rendered takes its key's note, for the idle block it gets before the fade.
  In that one case (a key takes a sounding voice and the voice goes in the
  same quantum, before a render) 0.2.3 sounds different from 0.2.0 to 0.2.2,
  which retuned the fading tone.
* **Texts.** CHANGELOG, README and `engine.h` on the overflow of the list of
  keys without a voice: a release without a number meant for a dropped entry
  is taken for the next oldest key of its pitch, silent or sounding.

## Please check

1. **Both findings: fixed?** Your reproductions: EL-R17 in the engine and
   through the processor (C4/11, C4/12, MONO, G4/13 on and off, POLY 2,
   releases without a number; your audio levels between the two releases);
   EL-R18 with the direct engine calls (60, 64, 60 again, two quanta, 91
   with velocity 10, MONO before the render).
2. **Stamps.** Is there any path left on which a voice with its gate open,
   an entry of the one-voice list or an entry of the list of keys without a
   voice carries something other than the strike time of its key when
   releases without a number compare them?
3. **The start of a fade.** With `dsp_note`/`dsp_velocity` kept for rendered
   voices: can a fading voice now play something other than what it played
   last? A voice restarted at the end of a fade for a waiting key is
   `!used` until its next render; if the number of voices goes down again
   before that, it takes the waiting key's note for a fade of silence.
4. **Sample-for-sample claims.** Notes without numbers on one channel play
   as in 0.2.0 to 0.2.2, except in the case named under EL-R18. If your
   random input can put a note-on and a lowering of the number of voices
   into one quantum in that order, by direct engine calls, your hashes may
   differ there, and should.
5. **Tests.** Do the new ones test what they say: the loop with `back_up`
   and the part with 36 keys of one pitch in
   `TestReleaseOfKeysWithoutVoice`, the last part of
   `TestVoiceWantedWhileFading` (`tests/test_engine.cpp`); the score with
   the two polyphony changes in `TestState` (`tests/test_plugin.cpp`)?
6. **Documentation.** README, CHANGELOG and the implementation report
   against the code.

## Known and intended

* A key that lost its voice stays silent until it is struck again.
* Without numbers in the note-off, "the oldest first" is an assumption.
* With more than 32 keys held down without a voice, a note of a pitch that
  has such keys may end one release early (the overflow rule above).
* A note-off with a number for a note that came without one matches
  nothing.
* The restarted first voice gets no idle block after the guard.
* No automated test of the grip (EL-R07), which you found fixed with your
  own probe.
* Window, DAW and listening tests are the user's.

## Rules

* Change nothing but `instruments/elements/docs/CODEX_REVIEW_0.2.3_NACHPRUEFUNG.md`
  in the worktree. No commit, no push, no branch switch, no stash.
* Leave the main checkout and `.work/kekule-0.4.0/wt` alone; the latter has
  its own brief.
* Build and scratch files go under `.work/elements-0.1.5/`; please remove
  them when you are done.
* New findings continue the numbering from **EL-R19**.

## Results on the build machine

Visual Studio 2026 Build Tools, Release and Debug: builds without errors,
no warning in the plug-in's own code; Steinberg's validator 47 passed, 0
failed in both; `ctest -R "^elements\."` 4 of 4 passed in both.

Each new engine test was run once against the old behaviour: a copy of
`engine.cpp` outside the repository in which each of the two fixes can be
switched off. Each failed with its fix switched off (EL-R18 with a largest
difference of 0.0437) and all passed with none switched off. The processor's
test of EL-R17 likewise, in the Debug build: without the line that takes the
stamp over, `elements.plugin` fails; with it restored, it passes.

The comparison program (not in the repository) played the same random input
through the engines of `07959fe` (0.2.0), `f3c0fe6` (0.2.1), `0f735ee`
(0.2.2) and 0.2.3: notes without a number on one channel, repeated keys
included, controls, pitch wheel, `AllNotesOff`, one event per quantum; 21
runs of 30 s with 1, 2, 4, 8 and 16 voices and with the number of voices
changing (no faster than every 20 quanta). No sample differs from any of the
three. It covers neither numbered notes nor the case of EL-R18.

Not checked: window, DAW, listening.
