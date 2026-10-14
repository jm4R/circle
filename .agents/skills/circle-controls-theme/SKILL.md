---
name: circle-controls-theme
description: Reference for Circle's GUI controls (control/abstract_button/button/check_box/radio_button/switch_control/text_field/password_field/text_area/slider/progress_bar/spin_box/combo_box/menu/tool_tip/dialog/tab_bar/group_box/separator), the window theme system (window::theme, light_theme/dark_theme), the overlay/popup mechanism, and the project's QML-Quick-Controls API-compatibility rules. Use this skill whenever you add or modify a GUI control, touch window theming, work with popup/overlay/modal behavior, or need to decide whether a new control member's name/type/default/signal should match Qt Quick Controls conventions.
---

# Circle controls and theming

Class hierarchy and per-control property tables:
[docs/architecture.md §13 "Themes and GUI Controls"](../../../docs/architecture.md#13-themes-and-gui-controls)
(note: this is the *second* "§13" in the doc — "Missing Features" is numbered the same by a
pre-existing doc typo; the controls section is the one after it, near the end of the file).

## Control hierarchy at a glance

```
item
├── control                — hover/press/focus/theme plumbing shared by all controls
│   ├── abstract_button    — activation + optional checked state
│   │   ├── button / check_box / radio_button / switch_control
│   │   ├── menu_item
│   │   └── tab_button
│   ├── slider / progress_bar / spin_box / combo_box
│   ├── separator / group_box / tab_bar
│   └── popup → menu / tool_tip / dialog
├── text → label
├── text_input → text_field → password_field   (QML TextInput → TextField)
└── text_edit → text_area                      (QML TextEdit → TextArea)
```

`control::hovered`/`control::pressed` are reactive presentation state. A control is a mouse
target **only while effectively enabled** — disabling one also clears its transient
hover/press state, so don't add code that reads `hovered`/`pressed` on a disabled control
expecting stale-but-valid values. Activation (buttons, selection controls) fires on left-button
release *inside* the control, or Space/Enter while focused; a release outside cancels it — mirror
this pattern rather than inventing new activation semantics for a new control.

The default controls paint directly through Skia; they don't build hidden rectangle/text
subtrees except where composition genuinely adds behavior (`password_field`, `spin_box`,
`group_box`, and the overlay controls own real child items). `text_field` and `text_area` are not
`control`s: like QML, they inherit their editor (through `detail::text_control<Editor>`, which
paints the background and placeholder before the inherited text) and track their theme-derived
defaults (color, padding, font size) so explicit assignments survive theme changes. Don't reach for a hidden
`rectangle` child to render a new control's background if a direct `draw()` override is enough —
that's the established pattern here.

## Window theme

Each `window` owns `property<circle::theme> theme`, defaulting to `light_theme()`
(`dark_theme()` is the other built-in palette). Themes are plain value objects — build a
customized one without subclassing:

```cpp
auto compact = dark_theme();
compact.control_height = 30;
compact.accent = 0xe36a2e;
window.theme = compact;
```

Assigning a theme recursively notifies the content tree and requests a new frame; moving a
subtree into a window sends the same notification, so controls update their implicit geometry
and repaint from their *destination* window's theme. There is no process-global control theme —
different windows can legitimately use different themes, so never cache a theme value across
windows or assume `app`-level global state for styling.

## Overlay and popups

A `scene` (every `window` is one) renders a private root with two full-size children:
`content_item` (normal application content) and `overlay` (rendered last, hit-tested first).
Controls must reach theme, overlay, focus and text input through `item::scene()`, never
`item::window()`, which is `nullptr` for offscreen scenes. `item::map_to_scene()` is
the inverse of `map_to_local()`, including ancestor transforms and flickable scroll offsets — use
it when a popup needs to leave a clipped subtree without changing its visual anchor point.

`popup` moves itself to the overlay when opened; its backdrop handles outside-click dismissal and
modal input blocking, and it saves/restores the window's focus item. `open_at()`/`open_below()`
constrain popup geometry to the window and flip an anchored popup above its anchor when there's
insufficient space below — reuse these instead of hand-computing popup placement for a new
overlay-based control (as `combo_box`'s dropdown and `tool_tip` already do).

## Adding/changing a control: the QML-compatibility contract

The compatibility target is the Qt Quick Controls QML surface translated to Circle naming
(lowercase types, `snake_case` members). **A smaller implemented subset is fine; an implemented
member must keep the QML name, type, default, mutability, signal signature, and
user-vs-programmatic emission semantics.** Before adding or renaming a control member, check
whether Qt Quick Controls already has that member and match it — don't invent a parallel name.
Convenience helpers may exist *in addition*, but only when clearly documented as Circle
extensions (e.g. `password_field`, `separator`, `open_at()`/`open_below()`,
`menu_item::shortcut`), and they must never replace the QML member itself.

Corrections already applied and worth knowing as prior art for the same category of fix:
- `text_field::text` (not `value`) — matches QML naming.
- The single-line editor is `text_input` (QML TextInput) and the multi-line one `text_edit` (QML
  TextEdit, plain text). Both derive from `detail::text_editor`, which owns the shared QML members
  and editing model; positions are `int` UTF-16 code units like QML and derived state is read-only
  observable (`const property<T>&` over a private property). Beware that a derived class method
  named like one of its virtual hooks (`relayout()`, `byte_at()`, ...) silently overrides it.
- `abstract_button::toggled()`/`spin_box::value_modified()` have no payload; `toggled()` fires
  only for an *interactive* state transition (not a programmatic `checked = true`).
- Activation is `menu_item::triggered()`, not an indexed signal on `menu`.
- `tool_tip` uses signed timing properties with QML defaults (`delay == 0`, `timeout == -1`) and
  a `show()` method.

### Known incompatibilities not yet fixed — don't treat these as settled API

If you're touching one of these areas, read the corresponding numbered item in architecture.md
§"QML API compatibility and unresolved design decisions" *before* changing the public surface —
each remaining gap has an architectural prerequisite (a `read_only_property<T>` type,
requested versus active focus, a `container` base for `tab_bar`, etc.).
Text naming, close-policy flags and standard dialog buttons have already landed.
Don't casually rename e.g. `radio_button::group` or add
ad-hoc read-only-looking properties without checking whether this list already specifies the
intended replacement shape:

1. `property<T>` is publicly assignable everywhere, but QML exposes members like
   `Control.hovered`, `Slider.position`, `ComboBox.currentText` as read-only.
2. Text naming is resolved: `text_item` is exposed through the public `text`
   alias, with `text` as its property and `value` a compatibility reference.
   `label` inherits this API.
3. Signals sharing a name with a property follow a settled rule (architecture.md "Signals that
   share a name with a property"): a signal equivalent to a property change is not added — use
   `value_changed()` (so `popup::opened.value_changed()`, no `shown`; QML `<name>Changed` is always
   `<name>.value_changed()`) — and any other colliding signal is named `<name>_changed` (e.g.
   `mouse_area::pressed_changed(mouse_event&)` for QML `MouseArea.pressed(mouse)`). Apply the
   suffix only on a collision. `mouse_event` in `circle/event.hpp` is the QML `MouseEvent` payload.
4. `radio_button::group` (string-based) is provisional pending a real `button_group` object.
5. Popup has `close_policy` flags, dim and native numeric enter/exit transitions.
   Requested `focus` versus read-only active focus remains unresolved. `opened`
   is read-only; `closed` fires after the exit transition.
6. Dialog has standard-button flags, `dialog_button_box`, result codes and
   replaceable header/footer/content references. Default parts are owned;
   custom parts require external ownership. Provisional accept/reject text and
   visibility properties, `finished` and `no_result` were removed. The full
   button-box Container contract remains incomplete.
7. `spin_box` is integer-valued; `double_spin_box` is the separate floating-point
   control with `decimals`. Their previous conflation is resolved.
8. `tab_bar` needs a `container` base (observable content/count/current-index +
   add/insert/move/remove/take/item-at) before its subcontrol ownership rules are final.

Attached ToolTip and ScrollIndicator are available through
`item::attached<tool_tip_attached>()` and
`flickable.attached<scroll_indicator_attached>()`; keep referenced indicator
owners alive. Tooltips share one popup per scene.

When in doubt about whether a gap is "intentional subset" vs. "bug", check this list first —
most of the ordinary remaining gaps (Button `flat`/`highlighted`, CheckBox `tristate`, Switch
dragging, Slider live/snap, ComboBox model-role members, ...) are just unimplemented QML surface,
not open design questions, and are safe to fill in following the existing QML member's contract
directly.
