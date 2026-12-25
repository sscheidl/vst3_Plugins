# Review brief for Codex: Kekulé 0.4.2 (fixes for TC-R25 to TC-R28)

Follow-up check of the fixes for your review of 0.4.1
([CODEX_REVIEW_0.4.1.md](CODEX_REVIEW_0.4.1.md)). Claude wrote them; by the
project's four-eyes rule Claude has not reviewed them. What was done per
finding is in [CODEX_REVIEW_0.4.1_UMSETZUNG.md](CODEX_REVIEW_0.4.1_UMSETZUNG.md)
(German). Only `source/processor.*`, `source/widgets.cpp`, tests, versions
and documents changed.

## Where the code is and how to build it

* Worktree `.work/kekule-0.4.0/wt` of the main checkout of `vst3_Plugins`,
  branch `kekule-0.4.0`, cut from `main` at `9171a13`. Nothing is pushed.
* **The reviewed state is the tip of that branch**, the commit "Kekulé 0.4.2"
  (0.4.0 and 0.4.1 are the two before it). The fixes alone:

```text
git diff 051fe419597e4eb57f5a28383fab2e6b9c2b99cd 322de98d9ac0af7bf701414f9b4ae4a91ecf501e -- instruments/torus-classic
```

* The worktree has no SDK. Use the main checkout's and a build folder of your
  own under the project's `.work/`:

```text
cmake -S .work/kekule-0.4.0/wt -B .work/kekule-review/build -G "Visual Studio 18 2026" -A x64 -DVST3_SDK_ROOT="<main checkout>/external/vst3sdk" "-DCMAKE_CONFIGURATION_TYPES=Debug;Release"
cmake --build .work/kekule-review/build --config Release --parallel 4 --target Kekule test_torus_classic_engine test_torus_classic_modulation test_torus_classic_adapter test_torus_classic_plugin
ctest --test-dir .work/kekule-review/build -C Release -R torus-classic -j 4 --output-on-failure
```

My runs: Release and Debug, validator 47 passed and 0 failed in both, 5 of 5
tests in both; eight single reversions, each caught by its check. Logs are in
`out/torus-classic-0.4.2/logs/` of the main checkout.

## What to check

1. **Your four reproductions** against 0.4.2.
2. **Held notes** (`HoldNote`, `EndNote`, `overflow_id_`). A numbered note is
   in the table or in the overflow, never in both; the overflow keeps the
   number last struck per channel and pitch. Is there an order of strikes and
   releases, each note released once, that leaves the gate open?
3. **A repeated block start** (`ReadTransport`). It is a loop pass if the
   musical position is back as well, otherwise a count that stands still.
   Calls without samples in between, one-sample blocks, a tempo change in the
   loop.
4. **When the count decides** (`count_decides`, `SongDrifted`). With a steady
   count, an unchanged and valid tempo and a difference up to 0.05 quarter
   notes, the position is not told again unless the difference keeps to its
   side beyond 1 ms for 1 s and 64 blocks. Can a rounded position fulfil that
   without a real drift, and is a real one (tempo ramp, imprecise tempo) made
   good? Is the result independent of the block size for a steady song?
5. **The ring** (`EndDrag`, `onMouseMoveEvent`). One begin and one end for
   every way back into the ring, also when the window closes in a callback.
6. **Nothing else moved:** dry path, parameters, state.

Please weigh the severity by what a player or a real host can bring about.

## Rules

* Change nothing but your report. No commit, no push, no installation.
* No GUI, DAW or listening tests; the user does those.
* Remove your build folder and probes when you are done.

## Result

Write `instruments/torus-classic/docs/CODEX_REVIEW_0.4.2.md` in the worktree:
a verdict (RELEASE or NO RELEASE), the state of TC-R25 to TC-R28, then new
findings numbered from **TC-R29** with severity P0 to P3, evidence
(file:line), how to trigger it and the smallest fix.
