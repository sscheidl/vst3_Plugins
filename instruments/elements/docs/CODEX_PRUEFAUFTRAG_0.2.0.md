# Review brief: Mendelejew 0.2.0 (polyphony)

Date: 2026-12-25. Code: Claude. Reviewer: Codex (four-eyes principle).
Please write the result to `docs/CODEX_REVIEW_0.2.0.md` in this folder.

## What to review

The user asked for polyphony ("8 to 16 voices should be no problem"). 0.2.0
adds it on top of 0.1.5, whose review is still open
([brief](CODEX_PRUEFAUFTRAG_0.1.5.md)).

Branch `elements-0.1.5`, started from `main` at `9171a13` (Mendelejew 0.1.4).
It has two commits: `7618fc5` is 0.1.5, `19b5933` on top of it is 0.2.0. For
this brief review `git diff 7618fc5 19b5933`. Reviewing both versions in one
pass against `9171a13` is just as welcome. (A later commit on the branch only
brings these two briefs up to date.)

Only `instruments/elements/` and the Mendelejew section of `docs/PLANUNG.md`
changed. `core/` and `adapter/` are untouched (the provenance test still
passes); so are the class IDs and the window state. Toy Piano Classic and
Kekulé are not part of this change.

## Where the code is and how to build it

The branch is local, not pushed. It is checked out, clean, in the worktree
`.work/elements-0.1.5/wt`; read it there or make your own worktree of the
branch. The worktree has no SDK submodule, so point CMake at the main
checkout's SDK (paths relative to the main checkout, `<build>` being your own
directory under `.work/`):

```
cmake -S .work/elements-0.1.5/wt -B <build> -G "Visual Studio 18 2026" -A x64 ^
      -DVST3_SDK_ROOT="<main checkout>\external\vst3sdk" ^
      -DCMAKE_CONFIGURATION_TYPES="Debug;Release"
cmake --build <build> --config Release
ctest --test-dir <build> -C Release -R "^elements\."
```

The build runs Steinberg's validator on each plug-in as a post-build step.
`elements.engine` and `elements.dsp` take about two minutes each in Release;
in Debug the engine test takes about four.

## The design in short

* `engine/engine.cpp`: `Engine::Impl` holds `kMaxVoices` (16) `Voice`s. A
  voice is a complete `elements::Part` with its own reverb memory plus the
  key that plays it. `Engine::SetPolyphony(n)` chooses how many take keys.
  Voice 0 is always rendered and is the instrument of 0.1.5; with one voice
  the old held-key list and last-note priority run on it unchanged.
* With more voices `ChooseVoice` picks: the key's own voice, else the voice
  with its gate closed and the oldest stamp (a voice at rest has stamp 0),
  else the voice with the oldest stamp at all (stolen). `Strike` closes an
  open gate for one quantum first, as the monophonic engine did.
* One patch for all: `UpdatePatch` writes voice 0's patch, the other active
  voices get a copy each quantum. Pitch is per voice, the wheel is shared.
* The voices' `main`/`aux` are added without scaling and then pass the
  unchanged output stage (soft limit, clip, volume).
* A voice beyond the first is rendered while `active`: from its strike until
  its gate is closed and its own output stayed below `kQuietLevel` (1e-9) for
  `kQuietQuanta` (2000 quanta, 1 s); then `Retire` runs `Part::Init` and
  reseeds it. Lowering the number fades the surplus voices over
  `kFadeQuanta` (8 quanta, 4 ms), then retires them.
* A voice rendered for the first time after `Part::Init` first runs one idle
  quantum (gate closed, strength of velocity 64) whose output is discarded.
  Reason: `Voice::Process` glides `strength_` over a block and `Init` sets it
  to 0, so a strike in the very first block was 4.7 dB weaker at velocity 20
  than the same strike on a running voice (measured before the fix; now
  within 0.01 dB).
* `source/parameters.h`: parameter 120 `Polyphony`, a list of 1/2/4/8/16,
  `kIsList` without `kCanAutomate`, no MIDI controller, default one voice.
  Sound state version 3 appends it; versions 1 and 2 load with one voice
  (`source/state_io.h`).
* `source/engine_bridge.h`: the number travels through the adapter as a
  control event with index `kPolyphonyControl` (`kControlCount`), so it
  changes on its quantum like every control. `Processor::QueueParameter`
  and `Processor::Restart` feed it.
* `source/editor.*`, `source/widgets.*`: the POLY button is a `ToggleButton`
  of the new style `Cycle` (left click forward, right click back); the editor
  sets its title (MONO, POLY 2..16) and lights it for more than one voice.
  `Editor::ChoosePolyphony` edits the parameter (begin/perform/end).

## What I ask you to check

### Engine

1. **One voice is 0.1.5, bit for bit.** I compared the engine before and
   after on a 12 s random monophonic score at 48, 96 and 32 kHz by hashing
   every sample (a one-off program, not in the repository): identical. The
   lasting test is `TestPolyphony`: one key played with 16 voices equals the
   monophonic engine sample for sample. Please look for a path where voice 0
   could differ with `polyphony == 1`: order of operations in `Render`, the
   sum (`std::copy` of voice 0, then additions), the seed
   (`seed + index * kSeedStep`, index 0), `Reset`.
2. **Voice allocation** (`ChooseVoice`, `Strike`, `NoteOn`, `NoteOff`): any
   sequence of keys that leaves a gate open with no key down, strikes a
   fading voice, or picks a voice outside `polyphony`? Duplicate note-ons,
   note-offs for stolen keys, `AllNotesOff`.
3. **Changing the number** (`SetPolyphony`): up, down, down to one (the held
   list is rebuilt from voice 0's key), up again while voices still fade.
   Does a key ever hang or lose its note-off across a change?
4. **Retiring** (`Retire`, the quiet counter): can a voice be retired while
   it still matters (a pending strike, a gap quantum, a held key whose sound
   is silent because all exciters are at 0)? Is `Part::Init` plus reseeding
   really the state of a voice never used? The test `TestPolyphony` compares
   a retired voice against a fresh engine's voice sample for sample.
5. **Real-time safety**: no allocation after `Prepare()` (tested with the
   allocation probe over strikes, steals, changes of the number, retiring and
   the guard). `Part::Init` in the audio thread measured 5.6 us per voice;
   16 at once (a state load or `Reset`) 90 us of a 500 us quantum. The idle
   quantum of a voice from rest costs one more `Part::Process` in that
   quantum. Anything else on the audio path that is not bounded?
6. **The guard**: a non-finite sample restarts only the voice it came from;
   every key goes up and `RestartCount` goes up by one per quantum. Sound?
7. **Level**: the sum is not scaled, as in Kekulé. With the default sound at
   velocity 127: one key peaks at 0.47, four at 0.98, 8 and 16 reach full
   scale at the strike (0.2 % and 0.5 % of the samples above 0.7). If you see
   a better rule, say so; it is the user's decision after listening.
8. **Freeze**: each voice has its own reverb, so a frozen voice never falls
   below the quiet level and keeps being rendered. Documented as a property.
   Do you see a fault beyond the load?

### Plug-in

9. **Parameter and state**: `kSavedIndex` now ends with index 20 (ID 120);
   `ReadSavedValues` reads 19 values for versions 1 and 2 and sets one
   voice. Any reader of a saved state that still assumes index == position
   (I found and fixed two places in the tests, none in the product)? Does a
   truncated or oversized state behave as before?
10. **Event path**: `kPolyphonyControl` equals `kControlCount` (19) and must
    stay below `StreamAdapter::kControlKinds` (24, asserted). The value
    travels as `float` in `EngineEvent::value`. Does the adapter coalesce or
    reorder control events of one kind in a way that could drop a change?
11. **Host view**: a list parameter without `kCanAutomate` that the editor
    still changes through `beginEdit/performEdit/endEdit`, as Kekulé's
    parameter 111 does. Validator: 47 tests passed, 0 failed.
12. **Editor**: `shown_polyphony_` is -1 while the window is closed and set
    in `open()`; the button's callback uses it. `ParameterChanged` updates
    the button. Lifetime as for the other header buttons (`ForgetViews`).

Not asked: looks, the label's fit in the button, behaviour in a DAW, the
sound. The user tests those (checklist section "Polyphonie" in
`docs/DAW_TEST_0.1.0.md`). I did not look at the window.

## My own results

Visual Studio 2026 Build Tools, Windows x64, a build directory beside the
worktree (removed since), SDK from the main checkout. Logs of the final builds and test runs
of both configurations are in the staged build's `logs/` folder
(`out/elements-0.2.0/logs/`).

Measured by `elements.engine` (Release, this machine, engine at 48 kHz, all
three exciters and the reverb open, every voice sounding): 3.3 % of one core
with 1 voice, 26 % with 8, 52 % with 16. The 96 kHz figures the test also
prints (6 %, 47 %, 95 %) are of the engine alone; the plug-in runs it at
48 kHz at every host rate.

New in the tests: `TestPolyphony` and `TestPolyphonicStability` in
`tests/test_engine.cpp` (one key with 16 voices equals one voice; a bowed
chord and the release of one key; which voice a key gets; a retired voice
equals a fresh one; a voice from rest strikes as loud as a running one; 8 to
2 voices fades without a step and the two that stay play on sample for
sample; keys across changes to one voice and back; no allocation; 30 s of
random notes, controls and numbers of voices, then silence and every voice
but the first at rest). In `tests/test_plugin.cpp`: 21 parameters, the list
parameter's texts and flags, state version 3 and versions 1 and 2 loading
with one voice, a chord through the plug-in, the number surviving
deactivation, the `Cycle` button and `ChoosePolyphony`. The random score of
`TestBlockSizesAndRates` now includes changes of the number of voices.

## Rules

As before: build in your own directory under `.work/`, change no product
source, no commit, push or GitHub comment. Findings with an ID, a priority
and a place in the code; continue the numbering after the last finding of
the 0.1.5 review (`EL-R07` onwards if both are reviewed in one pass).
