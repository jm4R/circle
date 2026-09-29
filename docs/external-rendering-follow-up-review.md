# External rendering follow-up review

**Date:** 2026-09-29  
**Reviewed range:** `ebbd5bc^..ba9d68e`  
**Result:** changes requested

This review covers the second-round fixes and simplifications added after
`external-rendering-code-review.md`. Most of the restructuring is sound and
reduces duplication, but three behavioral issues remain.

## Verification

The existing `build/debug` directory referenced a compiler that is no longer
installed, so verification used a separate clean build directory with the
available system compiler and the existing local Skia/dependency sources.

- clean debug build: passed;
- headless CTest suite: **252/252 passed**;
- GPU-labelled CTest suite: **2/2 passed**;
- GPU tests also passed when CTest was invoked with the documented
  `CIRCLE_RENDERER=raster SDL_VIDEODRIVER=dummy` prefix, confirming that the
  per-test environment override works;
- `git diff --check ebbd5bc^..HEAD`: passed.

Two small diagnostic probes were also run for cases not represented in the
test suite. Their results are included with the relevant findings below.

## Findings

### 1. High: wrong-thread external GL destruction still touches Ganesh

`external_opengl_device::release()` catches a wrong-thread exception from
`render_device::shutdown()` and calls `render_device::abandon()`. That fallback
still calls `GrDirectContext::abandonContext()` and resets the final Skia
context reference on the wrong thread:

- [`src/opengl.cpp`](../src/opengl.cpp), `external_opengl_device::release()`;
- [`src/private/render_device.cpp`](../src/private/render_device.cpp),
  `render_device::abandon()`.

Ganesh treats `GrDirectContext` as a single-owner object. Its destructor uses
`ASSERT_SINGLE_OWNER`; a release Skia build may compile that guard out, but it
does not make cross-thread mutation or destruction valid. The new GPU test
only proves that the current release build does not crash in this scenario.
It does not prove thread safety.

The documentation therefore promises more than the implementation can safely
provide when it says that destruction on another thread abandons Circle's GPU
state. The simplest coherent contract is to keep invalidation and destruction
strictly on the owner thread. Actual cross-thread destruction would require
deferring cleanup to that thread or another explicit lifetime mechanism; a
`catch (...)` fallback is not sufficient.

### 2. Medium: a multi-button mouse sequence can leave a control pressed

Pointer routing retains `pointer_sequence_` until a release reports
`buttons == mouse_buttons::none`, but `scene::on_mouse_release()` clears
`mouse_grab_` and releases pointer handlers after every individual button
release.

Reproduction:

1. press the left button over a `button`;
2. press the right button while still holding the left one;
3. release the right button;
4. move outside the control;
5. release the left button.

The diagnostic probe ended with:

```text
pressed_after_multibutton=1
```

The final left-button release is not delivered to the original grabber, so its
transient state remains stuck. Grab cleanup should use the same end-of-sequence
condition as `pointer_sequence_` (`buttons == none`), with `cancel` remaining
an unconditional cleanup path. Intermediate releases still need to be
delivered without dropping the grab prematurely.

### 3. Medium: the IME area cache survives a new text-input session

`scene::update_input_method_area()` publishes an area only when its rectangle
differs from the cached `input_method_area_`. Changing focus between two text
editors stops and starts text input, but does not invalidate that cache.

For two editors with identical geometry, the diagnostic probe reported:

```text
ime_starts=2 ime_stops=1 ime_area_updates=1
```

The second text-input session receives no `set_text_input_area()` call. An
external host is allowed to clear its candidate-area state when text input is
stopped or started, so equality with the previous session is not enough.
Invalidate the cached area whenever the focused item changes; the next
presentation frame will then publish it once for the new session while still
deduplicating subsequent frames.

## Complexity assessment

The remaining second-round changes are appropriate and are not materially
over-engineered:

| Change | Assessment |
|---|---|
| Central acceptance of a consumed pointer sequence | Good; fixes accepted-state overwrites during drag. |
| `std::optional<pointer_sequence>` | Good; keeps related pointer state together. |
| `scene::cancel_pointer_sequence()` | Good; necessary host escape hatch for a lost release/cancel. |
| Scene-pulled IME area | Good direction; removes platform callbacks from drawing and snapshot paths. |
| Sub-millisecond remainder in `runtime` | Good; keeps timing policy out of every host loop. |
| `frame_kind` instead of two coupled booleans | Clearer and harder to misuse. |
| Shared snapshot failure handling | Good removal of duplicated policy. |
| Shared key-name table | Good removal of duplicated mappings. |
| Per-test SDL environment override | Verified and appropriate. |

The decision not to invert the typed `send_*_event` wrappers is also reasonable:
items still consume the complete `event&`, so the wrapper object and payload
copy would remain necessary.

## Recommendation

Fix the three findings above before treating the second review as fully
resolved. No broader redesign is needed: the pointer and IME fixes are local,
while the OpenGL fix mainly requires choosing and enforcing one honest owner-
thread lifetime contract.

## Resolution

| Finding | Commit |
|---|---|
| 2. Multi-button release dropped the grab early | Keep the pointer grab until all buttons are released |
| 3. IME area cache survived a new text-input session | Republish the IME area after a focus change |
| 1. Wrong-thread external GL destruction touched Ganesh | Enforce owner-thread external GL destruction |

The OpenGL fix chooses the strict contract: invalidation and destruction stay
on the owner thread. Wrong-thread destruction no longer abandons Ganesh; it
reports the violation and terminates, like destroying a joinable
`std::thread`. The previous cross-thread test and `render_device::abandon()`
were removed. Each behavioral fix has a regression test; the full suite,
including both GPU tests, passes (256/256).
