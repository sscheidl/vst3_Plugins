# Review brief for Codex: Kekulé 0.4.0 (modulation)

Kekulé (internal name Torus Classic, `instruments/torus-classic/`) gets a
modulation: five knobs with a modulation input each, and a second window
page with the sources. This is a code review of that change. Claude built
it; by the project's four-eyes rule Claude has not reviewed it.

What it is meant to do is described in the README, section *Modulation*,
and in the CHANGELOG entry for 0.4.0. The design it follows is the draft
`docs/CLAUDE_BUILDAUFTRAG_MOD_ENTWURF.md` in the main checkout (German,
untracked there; the choices the draft left open are listed at the end of
the CHANGELOG entry).

## Where the code is and how to build it

* Repository `vst3_Plugins`, local branch `kekule-0.4.0`, cut from `main`
  at `9171a13`. Nothing is pushed.
* **The reviewed state is the working copy** of the worktree
  `.work/kekule-0.4.0/wt` inside the main checkout
  `D:\Eigene Dateien\Eigene Dokumente\Playground\vst3_Plugins`. It is not
  committed: the owner has not asked for a commit yet. `git status` there
  lists it; `git diff 9171a13` shows the changed files, and two paths are
  new and untracked: `instruments/torus-classic/modulation/` and
  `instruments/torus-classic/tests/test_modulation.cpp`. Should the state
  be committed before you start, the commit message begins with
  "Kekulé 0.4.0" and this brief will name it.
* The worktree has no SDK. Use the main checkout's and a build folder of
  your own:

```text
cmake -S .work/kekule-0.4.0/wt -B .work/kekule-review/build -G "Visual Studio 18 2026" -A x64 -DVST3_SDK_ROOT="<main checkout>/external/vst3sdk" "-DCMAKE_CONFIGURATION_TYPES=Debug;Release"
cmake --build .work/kekule-review/build --config Release --parallel 4 --target Kekule test_torus_classic_engine test_torus_classic_modulation test_torus_classic_adapter test_torus_classic_plugin
ctest --test-dir .work/kekule-review/build -C Release -R torus-classic --output-on-failure
```

My runs (VS 2026, MSVC): Release and Debug build without warnings in the
plug-in's own code, Steinberg's validator 47 passed and 0 failed in both,
`ctest -R torus-classic` 5 of 5 in both. Logs are beside the staged build
in `out/torus-classic-0.4.0/logs/` of the main checkout.

## What changed, by layer

| Where | What |
| --- | --- |
| `modulation/modulation.{h,cpp}` (new, component `torus-classic.modulation` 0.1.0) | The sources (two LFOs, envelope, sample & hold, mixer, velocity, wheel, aftertouch), their settings and value mappings, song time, up to 16 targets with source and depth. Counts in control ticks; includes neither the engine nor VST3. Meant to be taken over by Mendelejew 0.3.0 |
| `adapter/stream_adapter.h` (0.2.2) | `kControlKinds` 14 → 64. Nothing else |
| `source/engine_bridge.h` | Owns the modulation. Ticks it once per 12-sample quantum before the engine renders; writes the engine's control targets for modulated knobs; new control indices for settings, wheel, aftertouch, gate, tempo, song position, playing |
| `source/parameters.h`, `state_io.h`, `parameter_state.h` | IDs 112 to 152, state version 4 (45 values), defaults, the saved index |
| `source/processor.{h,cpp}` | Routes the new parameters; counts held keys (MIDI note-on/off, screen keys) for the envelope's gate; reads tempo and song position; reports modulated values through `outputParameterChanges` |
| `source/controller.{h,cpp}` | 41 new parameters with their texts, CC 1 and channel pressure in the MIDI map, window state version 3 (page) |
| `source/widgets.{h,cpp}`, `editor.{h,cpp}` | `ModRing`, `ModKnob`, `Panel`; pages ENG and MOD; the lock moved; knobs 54 instead of 60 units |
| `tests/` | `test_modulation.cpp` (new); `test_plugin.cpp`: host stand-in with transport and output parameter changes, three new test functions, state and controller tests adapted; `bench.cpp`: cost of the modulation |

## What to check

1. **Unused, it must change no sample.** The claim: while no knob has both
   a source and a depth, the output is that of 0.3.1 bit for bit, whatever
   else the modulation is told (`TestModulationSound`, first part; the
   firmware comparison `TestAgainstFirmware` is unchanged and now runs with
   note-offs producing gate events). Is the claim true on every path:
   `EngineBridge::Render`, `ApplyModulation`, the one extra `SetControl`
   after a knob stops being modulated, `Restart`, a loaded state, a change
   of model or of the number of voices while a knob is modulated?
2. **What the engine gets** (`EngineBridge::ApplyModulation`,
   `ModulatedTune`, `HandleEvent`). The knob's own value is kept in
   `base_` and read back from `DryEngine::ControlTarget` when modulation
   starts. Can `base_` be stale or wrong: a control event in the same
   quantum as the start, automation while modulated, `JumpControl` in
   `Restart`, Tune with its three fields (`tune_`, `tune_step_`,
   `tune_free_`) and the lock switched while modulated? Is Damping's sign
   right in the engine's mirrored sense? Is the value restored exactly when
   modulation ends?
3. **Events through the adapter.** Settings, gate, tempo, position and
   playing travel as control events (`ModSettingEvent`, `ModControlEvent`,
   `SongPositionEvent`). Of one control only the last value of a quantum
   counts, and a full queue drops a step, never the latest value. Is that
   acceptable for the gate (off and on within one quantum; the strike still
   restarts the envelope through `NoteOn`)? Is the song position's encoding
   sound: 16 bits of whole 64-beat units plus a float rest, clamped,
   negative positions, NaN? Do 49 control indices fit everywhere
   (`EngineEvent::index` is a byte; `kControlKinds` 64)?
4. **Block-size independence with a song.** `Processor::ReadTransport`
   sends the position only at a start and when the host's position differs
   from the processor's own count by more than `kSongResyncBeats` (0.01);
   otherwise the modulation counts by itself. Tested for steady songs at
   48, 44.1 and 96 kHz. Does the modulation's own count drift against the
   host's over a long song (it counts engine quanta, the host counts
   samples at its own rate; the tempo travels as a float)? If it can drift,
   nothing ever corrects it, because the comparison is with the processor's
   prediction, not with the modulation. What happens with tempo ramps, a
   host that reports the position late or coarsely, `kTempoValid` missing,
   position present but `kPlaying` clear?
5. **Held keys** (`Processor::ReadEvents`, `ReadKeyboard`, `UpdateGate`).
   MIDI keys are a bitset over 16 channels and 128 pitches; a key struck
   twice needs one release; screen keys are released by the existing
   strike counters. Can the gate hang or drop wrongly: note-off in a
   parameter flush (`numSamples` 0), events out of order, a screen strike
   that is dropped as too old, activation, a loaded state, a host that
   never sends note-offs when the transport stops (known: the envelope then
   stays at its sustain level)?
6. **Threads.** The modulation lives on the audio thread only. The window
   learns the modulated values through read-only parameters 148 to 152
   (`Processor::WriteMeters`, at most every `kMeterSeconds`, only on a
   change of `kMeterStep`). Any allocation or lock on the audio thread? Is
   writing output parameter points for read-only parameters correct VST3
   use, and harmless in hosts that ignore them or record them?
7. **The modulation itself** (`modulation.cpp`). LFO phase from the song
   position (`Fraction` with negative positions), free running, retrigger,
   rate modulation of ±3 octaves, the one-tick delay between sources that
   feed each other; the envelope's stages and its exponential segments;
   the S&H's hash, its step from the song position, the smoothing formula;
   the mixer's clipping and that it cannot select itself. Is everything a
   pure function of settings, events and tick count, so that a restart
   reproduces it (`Reset`)? The library is built with `/fp:precise`.
8. **Parameters and state.** Flags: lists and switches `kIsList` without
   `kCanAutomate`; meters `kIsReadOnly`. One rate parameter has two
   readings (Hz, or a note value while its Sync is on), as Tune has two
   since 0.2.0; its text depends on a flag the controller mirrors
   (`Controller::sync_`). State version 4: 45 values, stepped ones snapped
   on reading (`state_io.h`); versions 1 to 3 load with the modulation at
   its defaults; wheel and aftertouch are not saved and return to 0
   (`ParameterState::Load`). Window state version 3 with a page byte.
9. **The window, at the code only.** `ModRing`: click against drag
   (`kClickSlack`), Ctrl+click, wheel, begin/perform/end exactly once per
   gesture; the source list is a `COptionMenu` popup whose callback holds a
   reference to the ring: what if the window closes or the page changes
   while the list is open? `Editor`: views of the two pages are shown and
   hidden with `setVisible`; `ForgetViews` forgets every new pointer; a
   drag is ended before a page change and before the frame is dropped.
   `ModKnob::draw` uses `CKnob`'s angles for arc and dot.
10. **Tests.** Do the new tests prove what their printed lines claim? What
    is missing? Known gaps: no test of a tempo that changes inside a block,
    none of several MIDI channels holding the same pitch, none of the
    popup list, none of what the window looks like.
11. **Versions and documents.** Product and shell 0.4.0, engine 0.2.1,
    adapter 0.2.2, modulation 0.1.0 in `components.json`, `version.h`,
    `CMakeLists.txt`, the headers; the provenance test now checks
    `kModulationVersion` too. README, CHANGELOG, the DAW list (section "New
    in 0.4.0") and `docs/PLANUNG.md`: is any statement wrong or left over
    from 0.3.1?

## Known and intended

* The sources are common to all voices. No modulation per voice, no
  polyphonic aftertouch, no MPE.
* Excitation, Filter, Volume and the model have no modulation input.
* The sources run once per quantum (4000 times a second); the engine's
  5 ms control smoothing rounds their steps off.
* Tune moves by 12 semitones at 100 % and is rounded while the lock is
  closed.
* Note-offs do not end the sound; they only end the envelope's gate.
* The tempo and the song position are read once per block.
* The first source name is "None" for the host and "No source" in the
  window's list.
* Nobody has looked at the window or listened to the result. The owner
  does both; this review does not.

## Rules

* Code, builds and tests without a window only. No window, DAW or
  listening tests, no screenshots.
* Change nothing except your result file
  `instruments/torus-classic/docs/CODEX_REVIEW_0.4.0.md` in the worktree
  `.work/kekule-0.4.0/wt`. No commit, no push, no branch switch, no stash,
  neither in the worktree nor in the main checkout.
* Leave the main checkout and `.work/elements-0.1.5/wt` (Mendelejew, a
  separate review) as they are. Remove your own build folder afterwards.

## Result

As before: a verdict (RELEASE or NO RELEASE), then findings numbered from
**TC-R15** with severity P0 to P3, evidence (file:line), how to trigger it,
whether proven or suspected, and the smallest correction; then what was
checked without a finding, which tests are missing, and what was not
checked.
