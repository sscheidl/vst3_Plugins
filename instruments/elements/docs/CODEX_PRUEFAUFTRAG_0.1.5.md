# Review brief: Mendelejew 0.1.5

Date: 2026-12-25. Code: Claude. Reviewer: Codex (four-eyes principle).
Please write the result to `docs/CODEX_REVIEW_0.1.5.md` in this folder.

## What to review

Branch `elements-0.1.5`, started from `main` at `9171a13` (Mendelejew 0.1.4).
0.1.5 is the commit `7618fc5`: review `git diff 9171a13 7618fc5`, not a
comparison with the current `main`. The commit after it, `19b5933`, is 0.2.0
(polyphony) and has its own [brief](CODEX_PRUEFAUFTRAG_0.2.0.md); that brief
also says where the code is and how to build it. The branch is local, not
pushed, and checked out in the worktree `.work/elements-0.1.5/wt`.

Only `instruments/elements/` and the Mendelejew section of `docs/PLANUNG.md`
changed. `core/`, `adapter/`, the processor, the parameters, both state
formats and the class IDs are untouched. Toy Piano Classic and Kekulé are not
part of this change.

## The three changes and what I ask you to check

### 1. SPACE below 0.1 (`engine/engine.cpp`: `kSpaceDry`, `Impl::UpdatePatch`)

The user heard the sound almost only on the right at Space 0. Cause: below
0.1 the DSP fades its `aux` output (our left channel) over to the bare
exciter signal (`part.cc`, `raw_gain`), as the hardware does. The engine now
hands the DSP `max(space, 0.1)`.

* Is the claim true that at exactly `0.1f` the core gives `raw_gain == 0`,
  `spread == 0` and no reverb, so that `aux == main` bit for bit? The test
  (`TestSpace`, `TestExciters` in `tests/test_engine.cpp`) asserts equality
  sample by sample; please look for a compiler setting or a path where it
  would not hold (the targets use `/fp:precise`).
* Is anything else derived from `patch.space` below 0.1 that now changes
  (reverb time, diffusion, low-pass)? My reading: these only matter with a
  reverb amount above 0, which starts at 0.6.
* The smoothed value `space` itself is not clamped, only what the DSP gets.
  Any step or click when a control glides through 0.1, or with Freeze?
* The clamp sits in the engine, not in the parameter mapping, so saved
  sounds, automation and everything from 0.1 up stay bit-identical. The
  price is a lowest tenth of the knob's travel that does nothing. If you see
  a reason against that trade, say so; it is the user's decision.

### 2. Tooltips of disabled buttons (CL-R04; `source/widgets.*`, `source/editor.cpp`)

`ToggleButton` has its own enabled state (`SetEnabled`). A disabled button
stays mouse-enabled for VSTGUI, is drawn dim, consumes a left click and does
nothing. POLY and the octave buttons at the end of their range use it.

* Any path where a disabled button still calls its callback, or where a
  consumed click now blocks something behind it that used to get it?
* `LayOut()` no longer calls `invalid()` on the octave buttons itself;
  `SetEnabled` does when the state changes. Is a repaint missed anywhere?

### 3. Resize grip (`ResizeGrip` in `source/widgets.*`; `Editor::SetZoom`, `GripGrabbed`, `GripDragged`, `LayOut` in `source/editor.cpp`; `EditorZoomForCorner` in `source/editor.h`)

A 20 x 20 view in the window's lower right corner. Dragging it computes the
mouse position in window pixels (`where * frame zoom` plus the offset taken
at mouse-down), turns that into a zoom with the corner rule that
`ConstrainEditorSize` already used, and asks the host through the existing
`Resize()` (`IPlugFrame::resizeView`; the window changes in `onSize`). If the
host refuses, the zoom is put back.

* VST3 contract: is there any path where the view changes its own size
  without the host's `onSize`, or where `rect` and `settings_.zoom` can
  disagree after a refused or a delayed `resizeView`?
* Re-entrancy: `resizeView` is called from inside a mouse-move event and the
  host may call `onSize` synchronously, which changes the frame's zoom and
  moves the grip view. Is anything used afterwards that this invalidates?
* Can the drag oscillate or drift? My argument: the window's upper left
  corner is fixed, the mouse position is taken in pixels, so one mouse
  position always asks for one size.
* `ConstrainEditorSize` was refactored to use `EditorZoomForCorner`. The
  arithmetic should be the same operations in the same order; please confirm.
* Lifetime: `resize_grip_` is forgotten in `ForgetViews()`; the lambdas
  capture `this` like the other views' callbacks.

Not asked: looks, cursor shape, behaviour in a DAW. The user tests those
(checklist items 4a, 9d, 16b in `docs/DAW_TEST_0.1.0.md`). I did not open
the window in a host beyond a start-and-close smoke test.

### Also changed

* `tests/test_support.h`: a failed `CHECK` ends with `std::_Exit(1)` after a
  flush instead of `std::exit(1)`, which crashed in the plug-in test because
  static destructors ran while VSTGUI was still set up. Probed once with a
  deliberately false check: exit code 1, message printed.
* Version 0.1.5 in `source/version.h` and `CMakeLists.txt`; README,
  CHANGELOG, DAW checklist, `tools/stage_result.ps1`, `docs/PLANUNG.md`.

## My own results

Visual Studio 2026 Build Tools, Windows x64, own build directory beside the
worktree (removed since), SDK from the main checkout. The numbers are in the staged build's
`logs/` folder (`out/elements-0.1.5/logs/`): build and validator output and
the test runs of both configurations.

New in the tests: both channels equal sample for sample at Space 0, 0.03,
0.05, 0.08 and 0.1 and the right channel identical across them; channels
different but within 3 dB of each other from 0.15 to 1.0 (measured: at most
0.7 dB); equal again after a glide from 0.5 to 0 during a note; the grip's
zoom arithmetic at two display scales, with and without keyboard, and its
limits; a disabled button ignores a click but keeps the mouse.

## Rules

As before: build in your own directory under `.work/`, change no product
source, no commit, push or GitHub comment. Findings with an ID (`EL-R07`
onwards), a priority and a place in the code.
