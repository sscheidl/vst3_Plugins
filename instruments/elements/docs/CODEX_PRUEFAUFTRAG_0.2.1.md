# Review brief: Mendelejew 0.2.1 (follow-up check)

Date: 2026-12-25. Code: Claude. Reviewer: Codex (four-eyes principle).
Please write the result to `docs/CODEX_REVIEW_0.2.1_NACHPRUEFUNG.md` in this
folder.

## What to review

0.2.1 answers your two reviews of `elements-0.1.5` @ `07959fe`:
[CODEX_REVIEW_0.1.5.md](CODEX_REVIEW_0.1.5.md) (EL-R07, EL-R08) and
[CODEX_REVIEW_0.2.0.md](CODEX_REVIEW_0.2.0.md) (EL-R09 to EL-R12). What was
done about each finding, and why, is in
[CODEX_REVIEW_0.2.0_UMSETZUNG.md](CODEX_REVIEW_0.2.0_UMSETZUNG.md) (German).

**The reviewed state is commit `f3c0fe6`** on the branch `elements-0.1.5`
(worktree `.work/elements-0.1.5/wt`, not pushed): `git diff 07959fe f3c0fe6`.
Your two reviews went in unchanged as `cf5d104` just before it; this brief
is the commit after it. The binaries in `out/elements-0.2.1/` were built
from the working copy that became `f3c0fe6`.

Changed: `instruments/elements/` (`engine/`, `adapter/stream_adapter.h`,
`source/processor.*`, `source/engine_bridge.h`, `source/editor.cpp`, tests,
docs, version) and the Mendelejew paragraph and one table row of
`docs/PLANUNG.md`. `core/` is untouched; so are parameters, class IDs,
sound state and window state.

## How to build it

As for 0.2.0 (paths relative to the main checkout, `<build>` your own
directory under `.work/`):

```
cmake -S .work/elements-0.1.5/wt -B <build> -G "Visual Studio 18 2026" -A x64 ^
      -DVST3_SDK_ROOT="<main checkout>\external\vst3sdk" ^
      -DCMAKE_CONFIGURATION_TYPES="Debug;Release"
cmake --build <build> --config Release
ctest --test-dir <build> -C Release -R "^elements\."
```

## The changes in short

* **EL-R09.** A note carries its key: `NoteKey {id, channel}` in
  `engine/engine.h`. Number, channel and pitch together are the key
  (`Impl::SameKey` in `engine/engine.cpp`); a negative number means none.
  `Processor::ReadEvents` reads `noteId` and `channel`; `EngineEvent` has
  the fields `id` and `channel` (adapter 0.1.1); the screen keyboard plays
  on `Processor::kScreenChannel` (16). With one voice the held-key list
  holds keys instead of pitches. With more, `ChooseVoice` goes: the key's
  own voice; a free voice that last played this pitch (new, so that a host
  with a new number per note strikes the same resonators as one without
  numbers); the voice let go longest ago; a voice still fading out
  (EL-R10); the voice struck longest ago. A note-off without a number for a
  note that has one releases the oldest such note of its channel and pitch.
* **EL-R10.** A key can be put on a voice that still fades out after the
  number of voices went down and up. It waits there (`strike_pending` with
  `fade_left > 0`): `Render` keeps the fading voice's gate closed and its
  pitch and strength as they were; at the end of the fade the DSP starts
  afresh instead of being retired, and the key strikes from rest. Keys held
  on voices that went are still forgotten, on purpose.
* **EL-R11.** The guard resets `last_gate` only for the voice it restarts.
* **EL-R12.** `Render` takes a copy of the patch after `UpdatePatch()`.
* **EL-R07.** `Editor::GripDragged` returns early when the size for the new
  zoom is the size the window has.
* **EL-R08.** Documented (README, Known differences; CHANGELOG 0.2.1).

## Please check

1. **Each finding: fixed?** Your reproductions from the two reports, in
   particular the measured ones: EL-R09 through the processor in POLY 2 and
   in MONO; EL-R10 (keys 60 and 64, mono for one quantum, POLY 2, key 67);
   EL-R11 and EL-R12 with the injected fault; EL-R07 with your probe of the
   native child window, which no test of mine covers.
2. **Note keys.** Is "number, channel and pitch" the right key? Cases worth
   a look: a host that numbers notes and sends the note-off with `noteId`
   -1 (handled: oldest numbered note of that channel and pitch); a host
   that leaves `noteId` at 0 for every note; note-on with velocity 0 as a
   note-off; channels outside 0..15; the same number used again for a later
   note; a stolen note's late note-off (must end nothing).
3. **One voice.** The held-key list with keys: last-note priority, falling
   back to the key still held, the list's overflow at 16 keys, the change
   to one voice and back (`SetPolyphony`), all with and without numbers.
4. **Voice choice.** The new second step (free voice of the same pitch,
   the one used last). Does it change anything for a host without numbers
   on one channel? It should not: there the first step catches every such
   case, as before.
5. **The waiting key.** Every path of a voice with `fade_left > 0` and
   `strike_pending`: note-off while waiting, a second key taking the same
   voice, the number of voices going down again, `AllNotesOff`, `Reset`,
   the guard in the same quantum, the quiet-voice retirement. Can a voice
   end up active without ever striking, or strike a key that was cancelled?
6. **The guard.** With `last_gate` kept for healthy voices: is there a path
   where a healthy voice's DSP gate and `last_gate` now disagree? The
   restarted first voice is not idled for one block before its next strike
   (it never was, 0.1.x included); say so if you think it should be.
7. **Sample-for-sample claims.** Notes of different pitches, and a key
   struck twice by a host without numbers, play as in 0.2.0: your hashes of
   the monophonic runs and of a polyphonic performance against `07959fe`
   would settle it.
8. **Real-time safety.** Nothing new allocates or loops without a bound;
   `EngineEvent` grew from 8 to 12 bytes, the adapter's queues with it.
9. **Tests.** Do the new ones test what they say (`TestNoteKeys`,
   `TestVoiceWantedWhileFading`, `TestGuardLeavesOtherVoices` in
   `tests/test_engine.cpp`; the block "Two notes of one pitch from the
   host" in `TestState` of `tests/test_plugin.cpp`)? The silent first voice
   in the guard test rests on a key struck while no exciter is open; the
   test checks that this is silence before it relies on it.
10. **Documentation.** README, CHANGELOG and the implementation report
    against the code.

## Known and intended

* Keys held on voices that went with a smaller number of voices are
  forgotten and not given the voice back when the number goes up again.
* A note-off with a number for a note that came without one matches
  nothing.
* A key waiting on a fading voice sounds up to 4 ms late.
* No automated test of the grip (EL-R07): the window tests run without a
  native window. The user checks it in the DAW (check list no. 4b).
* Window, DAW and listening tests are the user's.

## Rules

* Change nothing but `instruments/elements/docs/CODEX_REVIEW_0.2.1_NACHPRUEFUNG.md`
  in the worktree. No commit, no push, no branch switch, no stash.
* Leave the main checkout and `.work/kekule-0.4.0/wt` alone; the latter has
  its own brief.
* Build and scratch files go under `.work/elements-0.1.5/`; please remove
  them when you are done, including those of the first two reviews
  (`review-*` there).
* New findings continue the numbering from **EL-R13**.

## Results on the build machine

Visual Studio 2026 Build Tools, Release and Debug: builds without errors,
no warning in the plug-in's own code; Steinberg's validator 47 passed, 0
failed in both; `ctest -R "^elements\."` 4 of 4 passed in both.

Each new engine test was built once against the old behaviour (the fix
switched off) and failed there, as it should.

A comparison program of mine (not in the repository) played the same random
input through the engine of `07959fe` and that of 0.2.1: notes without a
number on one channel, repeated keys included, controls, pitch wheel,
`AllNotesOff`; 21 runs of 30 s with 1, 2, 4, 8 and 16 voices and with the
number of voices changing (no faster than every 20 quanta). No sample
differs. Its first run caught a fault of mine: fading voices no longer
followed the gliding fine tuning. Pitch and strength now stand still only
while a key waits on the voice.

Not checked: window, DAW, listening.
