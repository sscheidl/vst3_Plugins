# Review brief for Codex: Kekulé 0.4.1 (fixes for TC-R15 to TC-R24)

Follow-up check of the fixes for your review of 0.4.0
([CODEX_REVIEW_0.4.0.md](CODEX_REVIEW_0.4.0.md)). Claude wrote them; by the
project's four-eyes rule Claude has not reviewed them. What was done per
finding is in [CODEX_REVIEW_0.4.0_UMSETZUNG.md](CODEX_REVIEW_0.4.0_UMSETZUNG.md)
(German).

## Where the code is and how to build it

* Worktree `.work/kekule-0.4.0/wt` of the main checkout of `vst3_Plugins`,
  branch `kekule-0.4.0`, cut from `main` at `9171a13`. Nothing is pushed.
* **The reviewed state is the uncommitted working copy.** The code before
  and after the fixes is recorded as two git trees, so the fixes alone are

```text
git diff 71ce62e02f55aade98c662139ce8b87cab2da007 051fe419597e4eb57f5a28383fab2e6b9c2b99cd -- instruments/torus-classic
```

* The worktree has no SDK. Use the main checkout's and a build folder of your
  own under the project's `.work/`:

```text
cmake -S .work/kekule-0.4.0/wt -B .work/kekule-review/build -G "Visual Studio 18 2026" -A x64 -DVST3_SDK_ROOT="<main checkout>/external/vst3sdk" "-DCMAKE_CONFIGURATION_TYPES=Debug;Release"
cmake --build .work/kekule-review/build --config Release --parallel 4 --target Kekule test_torus_classic_engine test_torus_classic_modulation test_torus_classic_adapter test_torus_classic_plugin
ctest --test-dir .work/kekule-review/build -C Release -R torus-classic --output-on-failure
```

My runs: Release and Debug, validator 47 passed and 0 failed in both, 5 of 5
tests in both. Logs are in `out/torus-classic-0.4.1/logs/` of the main
checkout.

## What to check

1. **Your ten reproductions** against 0.4.1.
2. **Song position** (`Processor::ReadTransport`). A jump is seen in
   `projectTimeSamples` (more than one sample off), a count that stands still
   counts as none, and without a jump the limit is 1 ms. Can a real host make
   this repeat the position in every block, and would that be audible or make
   the result depend on the block size? Tempo ramps, loops shorter than a
   block, pre-roll, offline rendering.
3. **Held notes** (`HoldNote`, `EndNote`). Mixed numbered and numberless
   events, the same number on two channels or pitches, more than 256 notes,
   resets. Can the gate stay open or close too early where 0.4.0 did not?
4. **The one tick of attack** (`struck_`). Strikes in consecutive quanta,
   strikes with other keys held, retriggered LFOs, restarts.
5. **Free run after the song** (`TickSampleHold`). Stop, start, SYNC and note
   value changed while playing, negative positions, a step ending exactly at
   the stop.
6. **Dry path.** Strikes keep the offsets of 0.3.1 for ordered and unordered
   lists; no knob listening still means no changed sample.
7. **Window.** `EndGestures` on both ways of changing the page and in
   `close()`: no edit left open and none ended twice, also with the 500 ms
   timer of a wheel edit pending. The list voided by `LetGo` is checked by no
   test.
8. **Accepted values.** Processor, controller and saved state agree after a
   host sets MIX on a mixer input, also through automation.

## Rules

* Change nothing but your report. No commit, no push, no installation.
* No GUI, DAW or listening tests; the user does those.
* Remove your build folder and probes when you are done.

## Result

Write `instruments/torus-classic/docs/CODEX_REVIEW_0.4.1.md` in the worktree:
a verdict (RELEASE or NO RELEASE), the state of TC-R15 to TC-R24, then new
findings numbered from **TC-R25** with severity P0 to P3, evidence
(file:line), how to trigger it and the smallest fix.
