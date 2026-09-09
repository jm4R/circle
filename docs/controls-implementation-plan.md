# GUI controls implementation plan

## Goals

Circle's controls should be useful without a separate styling package, keep
behavior separate from painting where that improves reuse, and update when the
owning window's theme changes. The first control set targets the widgets most
commonly needed by desktop and embedded applications.

The public API follows Circle's existing lowercase type names and reactive
properties. Controls use Skia directly for their default appearance and may
compose existing items for complex content.

## Design decisions

- A `theme` is a value object owned by `window::theme`. It contains semantic
  colors and shared control metrics rather than widget-specific drawing code.
- Items receive a recursive theme-change notification when they enter a window
  or when the window theme changes. This lets controls update both rendering
  and implicit geometry without global state.
- `light_theme()` and `dark_theme()` are the built-in starting points. Users can
  copy either value, change selected fields, and assign it to a window.
- `control` provides the common hovered, pressed, focus, enabled, and theme
  plumbing. `abstract_button` adds activation and checked-state behavior.
- Default controls paint with Skia. `text_field` composes the existing
  `text_edit`, preserving its selection, undo, clipboard, and UTF-8 behavior.
- Theme lookup is dynamic. A control moved between windows immediately adopts
  its new window's theme.

The Elements library informed the split between input behavior, state, and
styling. Circle deliberately uses a per-window theme instead of Elements'
global theme so independent windows can have different appearances.

## Delivery sequence

### 0. Prerequisites and theme infrastructure

1. Add the `theme` value type and built-in light/dark factories.
2. Add `window::theme`, use its background color when clearing, and propagate
   theme changes through the item tree.
3. Add a protected item hook for theme-dependent controls and tests for theme
   values and propagation.

### 1. Button family and labels

1. Add `control` and `abstract_button` behavior bases.
2. Add `label`, `button`, and keyboard activation (Space/Enter).
3. Add `check_box`, `radio_button`, and `switch_control` with shared toggle
   behavior. Radio buttons are exclusive among siblings with the same group;
   an empty group means the default sibling group.
4. Test mouse cancellation, keyboard activation, toggling, exclusivity,
   disabled controls, implicit sizes, and theme refresh.

### 2. Text input

1. Add a themed `text_field` that embeds `text_edit`.
2. Expose value, placeholder, read-only state, and `editing_finished` while
   keeping the underlying editor available for advanced selection operations.
3. Test value synchronization, placeholder state, focus delegation, read-only
   behavior, and theme geometry.

### 3. Value controls

1. Add `progress_bar` with clamped visual progress and determinate rendering.
2. Add horizontal/vertical `slider` with min/max/value/step, click-to-position,
   dragging, keyboard adjustment, and a `moved` signal.
3. Test normalization, range changes, snapping, pointer interaction, keyboard
   interaction, and degenerate ranges.

### 4. Selection controls

1. Add `combo_box` with a string model, current index/text, activation signal,
   mouse selection, and keyboard navigation.
2. Implement its initial drop-down as a non-clipping child hit target so it
   participates in Circle's existing transforms and mouse grab behavior.
3. Test model replacement, index repair, opening/closing, selection, and
   keyboard behavior.

### 5. Integration and documentation

1. Add a controls gallery showing both themes and all interaction states.
2. Extend `architecture.md` with the control hierarchy, theme inheritance, and
   behavioral contracts.
3. Run the complete unit suite and keep each phase in a separate commit.

## Follow-up controls, in priority order

These build on the first delivery but should not be mixed into it:

1. Overlay infrastructure with outside-click dismissal, modal input blocking,
   focus restoration, placement, and stacking.
2. `popup`, `menu`, `menu_item`, `tool_tip`, then a `combo_box` popup backend.
3. `spin_box`, `text_area`, `password_field`, and validation/error states.
4. `tab_bar`, `group_box`, `separator`, and toolbar controls.
5. `dialog`, message dialogs, and standard button roles.
6. Accessibility roles/actions, mnemonic labels, and full Tab/Shift+Tab focus
   traversal. Keyboard activation is included in the first delivery, while
   traversal needs a window-level focus-chain design.

## Acceptance criteria

- Light and dark themes can be assigned independently to different windows.
- Existing primitives remain source-compatible.
- Every first-delivery control has a useful implicit size, disabled appearance,
  keyboard behavior where applicable, and deterministic unit tests.
- Theme changes repaint the full window and refresh theme-dependent geometry.
- All existing and new tests pass under the raster test configuration.

## Implementation status

The first delivery (sections 0-5) is implemented. The overlay-backed and
accessibility controls remain follow-up work in the priority order above.
