# Circle for QML developers

Circle borrows Qt Quick's component vocabulary and reactive approach, not its
document engine. Write native C++ using the [imperative API or DSL](user-guide.md).
The tables below describe useful equivalents and limits, not source compatibility
or a promise that every Qt member is implemented. See [Roadmap](roadmap.md) for
missing features and dependency order; see [Architecture](architecture.md) only
when changing library internals.

## Start with the native model

| QML concept | Circle idiom | Important difference |
| --- | --- | --- |
| QML document/imports | C++ types/headers and COMPONENT | No parser, imports, JavaScript engine or meta-object lookup. |
| Declarative property expression | `property<T>`, BIND, BIND_EQ | List dependencies explicitly; use typed C++ values. |
| Signal handler / Connections | signal::connect or +=; `SLOT` in DSL bodies | Manage callback lifetime; scoped_connection gives RAII disconnection. |
| `Item.parent` and `children` | `child->parent()` and `parent->children()` | Call `new_parent->add(child)` to move an item. A binding to `child->parent()->width` keeps its original source until replaced or invalidated. |
| Parent-owned child | `add<T>()` | Attaching an existing tracking pointer does not transfer ownership. |
| id | Local tracking pointer or public DECLARE child | A C++ name, not a runtime identifier registry. |
| Component/Loader | Types/lambda factories, optional component/loader | No QML URL loading or background incubation. |
| ListModel/roles | `list_model<T>`/`vector_model<T>` | Rows are typed values, not dynamic role dictionaries. |
| State-selected values | One explicit binding per target | No automatic change rollback or state-transition matcher. |
| qsTr and catalogs | Application-owned language bindings temporarily | Library localization is planned, not available. |
| ShaderEffect | Local SkSL fragment file | No Qt .qsb or custom vertex stage. |

Public editor positions use UTF-16 code units even though strings remain UTF-8.
Property assignment removes an existing binding; Behavior preserves bindings
while publishing animation samples. Shape paths and gradients are typed values,
not QML object lists. COMPONENT inheritance is supported; BODY must name its
own explicit component type, and inherited child declarations can be reused.

## API compatibility rules

For an implemented Qt Quick member, match the Qt 6 QML name translated to
snake_case, type, default, mutability, signal signature and user-versus-programmatic
emission. A smaller subset is acceptable; a differently named helper is not a
replacement for an existing Qt member. Clearly label native extensions.

Examples: TextField.text, AbstractButton.toggled() without payload and emitted
only on interactive changes, SpinBox.value_modified() without payload,
MenuItem.triggered() rather than a menu-index activation signal, and ToolTip's
signed delay/timeout with defaults 0/-1.

Text is exposed as the text alias of text_item so it can have a text member. Flow similarly aliases
flow_item to permit its flow property. ListView.add becomes add_transition to
preserve inherited item::`add<T>()` and declarative child construction.
Dialog button constants open_button/close_button/reset_button avoid method/signal
collisions. These are explicit C++ adaptations, not arbitrary API renamings.

### Signals that share a name with a property

C++ cannot declare two members with the same name, so a QML signal named like
a property of the same type needs a native rule. Circle applies two rules, in
this order, and only where such a collision exists; every other signal keeps
its QML name:

1. **A signal equivalent to a property change is not added.** When the QML
   signal is emitted exactly when a property changes (to a known value), the
   property's `value_changed()` already is that signal, so no separate member
   exists. The same holds for every QML `<name>Changed` notification signal: it
   is always `<name>.value_changed()`.
2. **Any other colliding signal gets the `_changed` suffix.** When the signal
   carries information the property change does not (a payload, an
   accept/ignore decision, or emission at a different moment), the property
   keeps the QML name and the signal is named `<name>_changed`. Because of
   rule 1, a `<name>_changed` member therefore always stands for the colliding
   QML signal `<name>(...)`, never for the `<name>Changed` notification.

| QML member | Circle | Rule |
|---|---|---|
| `Popup.opened` property + `opened()` | `popup::opened` and `opened.value_changed()` (true) | 1: `opened()` is emitted when `opened` becomes true; the former `popup::shown` signal was removed |
| `AbstractButton.pressed` property + `pressed()` | `pressed` and `pressed.value_changed()` (true) | 1: the read-only `pressed` only changes on interactive presses |
| `TapHandler.tapCount` + `tapCountChanged()` | `tap_handler::tap_count.value_changed()` | 1: the former `tap_count_changed` signal was removed |
| `MouseArea.pressed` property + `pressed(MouseEvent)` | `mouse_area::pressed` and `pressed_changed(mouse_event&)` | 2: the signal carries the event and its `accepted` flag |

`popup::closed` is emitted after the exit transition, while the read-only
`opened` becomes false when closing starts. The native `transition` uses typed
item-property targets and parallel numeric animations; it is reusable across
popup and ListView instances, not a state/PropertyChanges system.

### Native extensions and provisional APIs

PasswordField, the generic Separator and floating-point DoubleSpinBox are native
extensions rather than Qt Quick Controls types. Positioned tooltip helpers,
TabBar.activated(index) and MenuItem.shortcut are provisional
helpers. `window_flags::fixed_size` is a native extension without a Qt flag;
system-move requests and SDL draggable-region hit tests are native helpers.

Do not remove useful provisional APIs before their replacements exist.
Remaining foundational decisions are tracked in
[Roadmap](roadmap.md#foundations-and-unresolved-decisions).
StackView intentionally has its own owned-page lifecycle, not a Container base.

## Behavioral differences to account for

- Scale/opacity animations publish intermediate reactive values on the runtime
  owner thread. They give the visual effect of ScaleAnimator/OpacityAnimator,
  but not Qt Animator's independent render-thread scene-graph updates. A blocked
  owner thread stops progress.
- Loader asynchronous creation means deferred polish on that same thread.
  Native factories/owners are sufficient without Loader; its existence is a
  convenience, not a requirement for dynamic UI.
- Positioners arrange own-sized children; layouts negotiate size. As in Qt
  Quick, Column keeps each child's x and horizontal anchors (Row its y and
  vertical anchors), only shifting them when the cross-axis padding changes. Do not mix
  anchors with layout-managed geometry. Non-fill children keep preferred size
  even when they overflow a smaller cell.
- Image tiling, crop and pad stay within item bounds, as in Qt Quick.
  Image smooth sampling matches the QML default; mipmap remains unavailable.
  Loading is synchronous unless `asynchronous` is set, as in QML.
- `Qt.Horizontal` and `Qt.Vertical` are `orientation::horizontal` and
  `orientation::vertical`. `Text.AlignRight`, `Image.AlignRight` and `Qt.AlignRight`
  are all `align_right`.
- Text, TextInput and TextEdit align right-to-left text right by default, as in
  Qt Quick, but the choice comes from the `align_by_text_direction` property
  instead of from whether `horizontalAlignment` was assigned:

  | QML | Circle |
  |---|---|
  | `horizontalAlignment` not set | nothing to set |
  | `horizontalAlignment: Text.AlignLeft`, also for right-to-left text | `align_by_text_direction = false` |
  | `Text.AlignRight`, `Text.AlignHCenter` | the same value, whatever the flag |
  | `horizontalAlignment = undefined` | `horizontal_alignment = align_left`, with the flag left `true` |
  | `effectiveHorizontalAlignment` | `effective_horizontal_alignment` |

  Assigning only `horizontal_alignment = align_left` therefore does not keep
  Hebrew or Arabic text at the left. `Text.AlignJustify` is not available.
- `elide` needs a width smaller than `implicit_width`. Circle does not tell an
  unset width from one equal to the implicit width, so `maximum_line_count` with
  `elide_right` ends the last line with an ellipsis even without a set width,
  where Qt just drops the remaining lines.
- Opacity zero preserves input. Non-layered overlapping children receive opacity
  individually; layer.enabled gives subtree group opacity.
- Popup release-outside close policies require modal capture. Opened becomes
  false at closing start; closed follows exit playback.
- Transition references and custom Dialog parts do not transfer ownership.
  Retain external ptr owners. Popup/ListView transitions preserve bindings,
  take precedence over Behavior and restore temporary opacity/scale.
- The host boundary normalizes mouse/touch/pen and routes every device/ID
  sequence independently, but pointer handlers follow one point each; there is
  no PinchHandler or other multi-point handler yet.
- Wayland title-bar movement needs set_system_move_hit_test installed before
  input. A later direct start_system_move cannot supply the compositor serial.
- Skia effects preserve API intent, not pixel-identical Qt blur kernels.
  Prefer MultiEffect for combined effects; Qt5Compat-shaped adapters are available
  for selected effects still present in Qt 6.

## Native substitutes for QML mechanisms

### States: explicit bindings

For the current Circle application model, QML State/PropertyChanges is treated
as syntax sugar over reactive properties. Do not introduce a state interpreter
just to select colors, assets, visibility, opacity or sizes. Express the desired
value for every case in one binding, with explicit priority for overlapping
conditions:

```cpp
circle::property<bool> live{true};
circle::property<bool> pressed{false};
circle::property<bool> hovered{false};

panel->visible = BIND_EQ(live);
panel->opacity = BIND((pressed, p), (hovered, h),
                      p ? 0.6f : (h ? 1.0f : 0.8f));
```

The source properties must outlive their bindings. Configure a
[Behavior](user-guide.md#behavior) on a target if its binding changes
should animate, or use [explicit animation groups](user-guide.md#numeric-and-grouped-playback) for an
ordered operation. Popup/ListView native transitions remain available for their
specific entry/exit and delegate use cases.

No standalone State, PropertyChanges, AnchorChanges or state-matching Transition
engine is implemented in this delivery, by design. A binding computes the
current desired value; it does not reproduce Qt's automatic restoration of
overwritten bindings, transactional multi-property state application, anchor
rollback or wildcard transition matching. Geometry can usually be expressed
through numeric bindings; changes to anchor topology still need explicit native
anchor configuration rather than pretending they are ordinary value bindings.

### Translations: temporary application bindings

Circle does not yet implement `tr`/`qsTr`, translation catalogs or a library
language-selection service. A translation mechanism is planned for future work;
none is implemented in this delivery. Until then, application-owned bindings can
select translated strings and update them when the language changes:

```cpp
circle::property<std::string> language{"pl"};
label->text = BIND((language, lang),
                   lang == "pl" ? std::string{"Zapisz"}
                                : std::string{"Save"});
```

Keep the language property alive for as long as the text binding. For a larger
application, the binding can call its own dictionary lookup; include a reactive
catalog/revision dependency if dictionary contents may change without changing
the language. This is an application workaround, not a built-in translation
catalog API. Plurals, extraction tooling, locale formatting, fallback rules and
built-in control messages are not supplied by it. Built-in Circle button/menu
strings remain English until a library localization mechanism exists.

## Coverage inventory

### QtQuick and QtQml

| QML type | Circle equivalent | Status and important gap |
|---|---|---|
| Item | `item` | **partial**: core tree, geometry, anchors, requested `focus`/read-only `active_focus`, `active_focus_on_tab`, `next_item_in_focus_chain()`, transforms and layer exist. `visible` and `enabled` include the ancestors as in Qt, but `visible` of an item without a parent keeps its own value, and hiding takes the active focus until the item is shown again; many attached and read-only Qt properties do not. |
| cursorShape | `item::cursor_shape` | **ready** on every item instead of only MouseArea and handlers. Shapes the platform lacks get the closest one. |
| FocusScope | `focus_scope` | **complete** for scoped requests, active-focus forwarding, adoption and restoration. Unlike Qt Quick Controls, a plain `control` is not itself a focus scope; Popup is. |
| Rectangle | `rectangle` | **ready** for the used visual primitive subset. |
| Image | `image` | **partial**: all seven fill modes, alignment, smooth sampling, read-only painted sizes, `asynchronous`, `cache`, `status` and `progress` exist; network URLs, `sourceSize`, mipmap and `autoTransform` do not. |
| BorderImage | `border_image` | **partial**: nine-slice source, per-axis `stretch`/`repeat`/`round` tiling and synchronous loading exist; async/cache/mirror/status/progress do not. |
| Canvas, Context2D | `canvas`, `context_2d` | **partial**: paths, transforms, clipping, gradients, dashes and text with the QML names, the `paint` signal and `request_paint()`. Every paint starts empty and the result is a recording, not an image. `drawImage`, shadows, patterns, composite modes and pixel access are missing. |
| Text | `text` (alias of `text_item`) | **partial**: `text`, alignment with `align_by_text_direction` and `effective_horizontal_alignment`, HarfBuzz shaping with font fallback and bidi (native), fitting/minimum sizes, styles, Unicode capitalization, `maximum_line_count`, `elide` and the read-only `line_count` and `truncated` exist. Rich text and LayoutMirroring remain outside this subset. |
| TextInput | `text_input` | **partial**: QML member names and UTF-16 positions, selection, mouse/word selection, clipboard, undo, all echo modes, maximum length, alignment, padding, auto-scroll the `accepted`/`editing_finished`/`text_edited` signals, `validator`/`acceptable_input` and `input_mask` exist (with a mask, `text` keeps literals and blanks, unlike Qt); `wrap_mode`, overwrite mode and cursor delegates do not. |
| IntValidator, DoubleValidator, RegularExpressionValidator | `int_validator`, `double_validator`, `regular_expression_validator` | **partial**: QValidator states, bounds, decimals and notation in the C locale; the regex validator supports a documented ECMAScript subset with partial matching. Locale-aware parsing is missing. |
| TextEdit | `text_edit` | **partial**: plain-text multi-line editing shares the TextInput editing model and adds the four wrap modes, tab stops, line navigation, `line_count`, `select_by_keyboard` and `append()`; rich text, `text_margin`, overwrite mode, cursor delegates and `TextEdit.flickable` do not exist. |
| MouseArea | `mouse_area` | **partial**: press/click/release/hold/double-click/motion payloads, wheel, cancellation, the drag group, `accepted_buttons` and `hover_enabled` (false by default, as in Qt) exist. Accepted buttons finish independently; payload handlers see the updated press state before its notifications. Unaccepted presses propagate to the items below; negative-z children are offered a press after their parent. Hover follows sibling stacking and containing ancestors and refreshes after scene changes. Item grabs suppress sibling hover. MouseArea.enabled preserves an accepted sequence; Item availability changes cancel it. An accepted press remains consumed after target removal in its handler; destruction silently removes the dying item from input routing. |
| Flickable | `flickable` | **partial**: scrolling, clipping, transform-correct drag deltas, `interactive` (which also stops wheel scrolling, so the wheel passes to the parent), timestamp-based velocity, decelerating flicks (`flick()`, `cancel_flick()`, `flick_deceleration`, `maximum_flick_velocity`), `moving`/`dragging`/`flicking` and movement/flick signals exist; overshoot/bounds behavior, drag thresholds and child-event stealing do not. |
| Row, Column | `row`, `column` | **partial**: basic positioning, Row `layout_direction` and populate/add/move transitions work, and hidden or zero-sized children are skipped as in Qt; `effectiveLayoutDirection`/LayoutMirroring are missing. |
| Grid | `grid` | **partial**: Qt 6 row/column flow, spacing, geometry behavior, `layout_direction` and populate/add/move transitions exist; alignment remains. |
| Flow | `flow` | **partial**: Qt 6 flow direction, wrapping, spacing, padding, `layout_direction` and populate/add/move transitions exist. |
| Repeater | `repeater<T>` / `CHILDREN` | **ready** as a typed native equivalent, also in TabBar, MenuBar, DialogButtonBox and Menu. In Menu, items inserted into the model stay in model order, while Qt 6.10 appends them to the menu. |
| Loader | `loader`, or `ptr<item>` and ordinary C++ control flow | **partial**: the added native factory adapter owns/replaces items, exposes status/progress and defers asynchronous creation to polish. No QML URL loading, interpreter or worker-thread incubation; a wrapper is not required for native dynamic construction. |
| Timer | `timer` | **ready**: interval, repeat, triggered_on_start, writable `running`, start/stop/restart and restart on interval/repeat change. |
| TableView | `table_view<T>` | **partial**: sizes from delegates, providers or explicit values, resizing by the user, `sync_view`, current cell with keys and clicks, and positioning exist. Measured sizes are kept when a column scrolls out of view, while Qt measures again; explicit sizes move with their row or column. The view keeps the selection itself instead of an ItemSelectionModel, and `select_by_mouse` replaces SelectionRectangle. `set_editor<T>()` replaces TableView.editDelegate. `columnMoved` and `alternatingRows` are missing. |
| TreeView, TreeViewDelegate | `tree_view<T>`, `tree_view_delegate` | **partial**: expanding and collapsing, also recursively, `expand_to()` and the keys and clicks of Qt. Nodes of a `tree_model<T>` replace model indexes, and `tree_item<T>` gives delegates `depth`, `expanded` and `has_children`. Selection and editing are those of `table_view`; collapsing drops the selection below the row. `rootIndex` is missing. |
| HorizontalHeaderView, VerticalHeaderView | `horizontal_header_view`, `vertical_header_view` | Show `labels`, or numbers, and follow `sync_view`. `cell_clicked` replaces a handler in the delegate. |
| GridView | `grid_view<T>` | **partial**: `cell_width`, `cell_height`, `flow`, `move_current_index_*()`, `position_view_at_index()` and all that ListView shares with it. Snap modes, `layoutDirection` and `verticalLayoutDirection` are missing. |
| ListView | `list_view<T>` | **partial**: typed model, delegate recycling, two orientations, native `add_transition`/`move_transition`/`displaced` transitions, `current_index`/`current_item`, an owned highlight with move duration/velocity, key navigation/wrapping, `position_view_at_index`, `index_at`, `spacing` and rows sized by their delegates exist. The view sets the width of its delegates, and `content_y` starts at 0 instead of a moving `originY`. `set_header<T>()` and `set_footer<T>()` replace the header and footer components; `headerPositioning` does not exist. `set_section<T>()` takes a function instead of section.property and criteria; `current_label_at_start` replaces labelPositioning, without NextLabelAtEnd. Snap/highlight ranges and an always-instantiated current item do not. |
| ListModel, ListElement | `list_model<T>`, `vector_model<T>` | **ready** as typed native model/row values; no runtime declarative `ListElement` object. |
| Gradient, GradientStop | `gradient`, `gradient_stop` | **ready** as value types for linear rectangle gradients, vertical by default as in Qt; object-list mutation API is not QML-shaped. |
| Component | `COMPONENT` macros, C++ types/lambdas, `component` factory | **ready** as native construction; `component` is an optional owned-item factory used by `loader`, not a QML document/compiler. |
| Connections | `signal::connect` | **ready** as the native C++ mechanism; no standalone compatibility type. |
| QtObject | `object` | **ready** as the non-visual base object. |
| qsTr / tr / translation catalogs | application language/dictionary bindings | **partial** temporary native workaround; library catalogs, language switching service and built-in localization are planned, not implemented. |
| Accessible | `item::attached<accessible>()`, `scene::accessibility_tree()` | **partial**: role, name, description and ignored overrides, control defaults, states, actions and a scene semantic tree with adapter notifications exist; per-property attached flags (checkable, editable, …) are derived rather than assignable, and action signals are dispatched through `scene::perform_accessibility_action()`. |
| Keys | `item::key_pressed`, `key_released` | **partial**: focused-key routing exists and connected handlers run before the item's own key handling (QML's default `BeforeItem` priority); an attached priority/forwarding API does not. |
| Font | `font` | **ready** as a value object for the supported text stack. |
| Easing | `easing_curve`, `easing` | **ready** for current number animation curves: the supplied polynomial, Expo, Circ, Back, Elastic and Bounce variants match default QEasingCurve samples on [0, 1]; custom easing parameters are not exposed. |
| Animation, NumberAnimation | `animation`, `number_animation` | **partial**: common playback/ownership interface and numeric animation exist; paused/direction/current-time and general property lookup are not supplied. |
| Behavior | `object::behavior_on()` / `behavior<T>` | **ready** for changes and bindings of any type with an owned `number_animation` (`property<unit>`) or `property_animation<T>`, including your own structures with `+` and `* float` or a `circle::interpolator<T>`. A type Qt cannot interpolate jumps at the end of the animation; in Circle it does not compile. Animation groups are not supported. |
| PropertyAnimation | `property_animation<T>` | **ready** for one target property; `properties`/`targets` lists do not exist. |
| ColorAnimation, PauseAnimation | `color_animation`, `pause_animation` | **ready**: sRGB channel interpolation with easing and an optional `from`, and timed pauses; both compose in groups. |
| SequentialAnimation, ParallelAnimation | `sequential_animation`, `parallel_animation` | **ready** for native owned/nested groups, loops (including QML's idle running state for zero loops), cancellation and time propagation; see the [animation guide](user-guide.md#numeric-and-grouped-playback) for the implemented subset. |
| PropertyAction | `property_action<T>` | **ready** for immediate typed assignments in groups or standalone. |
| AnchorAnimation | none | **missing**; outside the current implemented animation subset. |
| OpacityAnimator, ScaleAnimator | `number_animation` on opacity/scale | **partial** deliberate substitute: intermediate reactive values update on the owner thread, not Qt's render-thread-only Animator semantics. Separate types are not implemented by design. |
| State, PropertyChanges, AnchorChanges | explicit native bindings/control flow | **partial** native equivalent by choice: value selection is covered; automatic state restoration, transactional changes and anchor rollback are not implemented. |
| Transition | `transition` | **partial**: typed numeric targets and parallel playback for Popup, ListView, StackView and positioners exist; no QML state matching or reversible changes. Native animation groups are separate, not children of this transition adapter. |
| ShaderEffect | `shader_effect` | **partial**: native SkSL fragment shaders, reactive uniforms and texture inputs work on raster/Ganesh; no Qt `.qsb` packages or custom vertex shaders. |
| Shortcut | `shortcut` | **partial**: window/application contexts, text chords, alternatives, auto-repeat and ambiguity work, and an open modal or Escape-closable popup (not a tool tip) blocks window shortcuts; On macOS `Ctrl` is the Command key and `native_text` uses its symbols. StandardKey, multi-stroke sequences and translated key names are missing. |
| TapHandler | `tap_handler` | **partial**: passive/exclusive gesture policies, mouse button and modifier filters, point/press/tap state, multi-tap and long press work; device filters, per-frame `time_held` and `exclusive_signals` are missing. |
| DragHandler | `drag_handler` | **partial**: single-point per-axis threshold and direction recognition, permission-controlled item takeover with press cancellation, touch-independent mouse-button filtering, retained passive/exclusive grabs, paused delivery while disabled, target/null translations, Qt-style active/persistent translation publication in scene units, current local centroids and stable press positions, axis constraints, snap modes and point velocity work; multi-point/device filters remain missing. Attached `Drag` and `DropArea` exist as separate data-transfer APIs, including incoming external drops. |

### QtQuick.Controls

| QML type | Circle equivalent | Status and important gap |
|---|---|---|
| Control | `control` | **partial**: theme, read-only interaction state, `visual_focus`, `focus_policy` (wheel focus behaves as strong focus) `wheel_enabled` (false by default; Slider and SpinBox step on the wheel when enabled) and `hover_enabled` (true by default, not inherited from a parent control) exist; replaceable-subcontrol contracts remain incomplete. |
| AbstractButton, Button | `abstract_button`, `button` | **partial**: release/cancel/hold/double-click signals, `toggle()`, `auto_exclusive`, `auto_repeat` (with delay and interval), ButtonGroup membership, `&` mnemonics (underline always shown), inherited `focus_reason`, the `icon` group (`name`, `source`, `width`, `height`, `color`, `cache`) and `display` (`icon_only`/`text_only`/`text_beside_icon`/`text_under_icon`) exist. Button, ToolButton, MenuItem and TabButton lay icon and text out like the Basic style's IconLabel (24×24 icons, raster images scaled down only, `icon.color` following the text colour until assigned, a transparent colour showing the image's own colours), with the theme's `item_spacing` and padding instead of Basic's 6/8. `icon.name` never resolves (no icon themes), SVG needs Skia's SVG module, sources are file paths, and the action contract is missing. |
| ToolButton | `tool_button` | **ready**: a `button` (so `flat` and `highlighted` exist) with Basic metrics: a square `control_height` minimum, 6 px padding around the IconLabel content, 24×24 icons and text/icon in the focus colour with visual focus. As in Basic, `flat` and hover are ignored: the background is always drawn in the button surface colour (the pressed surface colour while down, checked or highlighted), at half opacity unless down, with a 2 px focus border on visual focus. |
| ButtonGroup | `button_group`, `item::attached<button_group_attached>()` | **ready**: exclusive/non-exclusive groups across parents, writable `checked_button`, read-only `check_state`, `clicked(button)`, `add_button`/`remove_button` and attached `group`. The `buttons` list is a method plus `buttons_changed`, not an assignable list property. |
| Label | `label` | **ready** for the supported text and themed-label subset, including the `text` property. |
| Popup | `popup` | **partial**: overlay, modality, focus-scope behavior with active-focus restoration, close policy, dim and numeric enter/exit transitions exist. Like QQuickPopup it is not an item: it stays with its `parent()` and shows a panel in the overlay. Parent-relative `x`/`y`, `margins` and `padding` with per-edge overrides, `content_item`, `available_width`/`available_height`, `anchors.center_in()` and fitting an implicit size to the window follow Qt 6.10. `padding` comes from the theme instead of Basic's 12, `focus` replaces the former `take_focus`, and `background`, insets, `popupType` windows and RTL mirroring are missing. |
| Drawer | `drawer` | **partial**: four scene edges, writable clamped `position`, `drag_margin` (10 logical pixels), `interactive`, mouse/touch swipes, and modal/dim defaults. Escape and outside release dismiss it. Basic-style background, exposed-edge border and animated dimming use Circle's theme. The built-in slide uses the theme's medium animation duration scaled by distance. An explicit `enter` or `exit` replaces the slide and sets `position` to the endpoint before playing. The implicit size is that of the single child plus the one-pixel inner-edge padding, as in Qt. Safe Area padding and RTL edge mirroring are unavailable. |
| FileDialog, FolderDialog | `file_dialog`, `folder_dialog` | **partial**: native dialogs through SDL with `open()`, `accepted`, `rejected`, `title`, `current_folder`, labels, `name_filters`, `file_mode` and the selected paths as strings instead of URLs. `close()`, `selectedNameFilter`, `defaultSuffix` and options are missing. |
| Dialog, DialogButtonBox | `dialog`, `dialog_button_box` | **partial**: standard buttons/roles, result codes, replaceable header/footer/content, a Container-based button box and attached `button_role` for custom buttons exist. Like Qt's, a dialog larger than the window shrinks and keeps its header and footer visible; unlike in Qt they lie inside `padding`. `alignment`, `position` and platform `buttonLayout` ordering do not. |
| ToolTip | `tool_tip`, `item::attached<tool_tip_attached>()` | **ready** for text, delay, timeout, visible and show/hide, backed by a shared per-scene popup; long text wraps within the window margins. |
| ProgressBar | `progress_bar` | **partial**: determinate and animated indeterminate modes plus read-only logical/visual positions work; inherited RTL mirroring is missing. |
| ScrollIndicator | `scroll_indicator`, `item::attached<scroll_indicator_attached>()` | **ready** for the standalone control and attached horizontal/vertical Flickable bindings with movement activity. |
| SpinBox | `spin_box` | **partial** integer subset. Both kinds look like desktop spin boxes, with two arrows above each other at the right edge and text at the left, while the Basic style puts − and + on both sides of centered text; `double_spin_box` is a Circle floating-point extension, not a Qt Quick Controls DoubleSpinBox type. |
| Overlay | `window::overlay()` | **ready** as the native per-window overlay target; no attached singleton wrapper. |
| Container | `container` | **partial**: `count`, `current_index`, `current_item`, add/insert/move/remove/take, `item_at`, increment/decrement exist with explicit owned-versus-observed entries; `contentModel`/`contentData`/`contentItem` are not exposed. |
| TabBar | `tab_bar` | **partial**: a `container` with `position` (header/footer) and `spacing`; `add_tab()`/`tab_at()` are convenience helpers. Every tab is as high as the tallest tab's implicit height, which is also the bar's implicit height (0 without tabs), as in Qt. Attached TabBar.index/tabBar/position metadata and content width/height are missing. |
| ToolBar | `tool_bar` | **partial**: a `pane` with `position` (header/footer, default header), the Basic surface-coloured background with the `control_height` (Basic 40) implicit height, zero padding and a `content_item()` filling the bar (never negative, like `availableWidth`/`availableHeight`) whose single child (usually a `row_layout`) provides the implicit size, as in Qt. Setting `padding` works, while the Basic style binds each side to the SafeArea margins and ignores it. `contentWidth`/`contentHeight` and SafeArea margins are missing. |
| MenuBar, MenuBarItem | `menu_bar`, `menu_bar_item` | **partial**: a `container` of `menu_bar_item`s with `menus`, `add_menu`/`insert_menu`/`remove_menu`/`take_menu`, `menu_at`, `count` and `spacing`; `menu` gained `title`. Items show the menu title (with `&` mnemonics), have `menu`, `highlighted` and `triggered()`, the Basic 12/16/6 padding and a `surface_pressed` background while down or highlighted; the bar has the Basic surface background and `control_height` implicit height. Items keep their implicit size at the top of the bar whatever its height, as in the Row content item. As in Qt, a press (or Space, or Alt+mnemonic) opens the menu below its item and a second press closes it, hovering another item while a menu is open switches menus, Left/Right in an open menu move to the neighbouring enabled menu with wrap-around, Escape closes and focus returns to the item focused before. The `delegate` cannot be replaced, `add_menu(title)` creates an owned menu while an existing menu is only observed (`take_menu()` returns an empty ptr for it), native menu bars (`requestNative`) are not supported, and keyboard navigation on the bar itself (Left/Right/Down without an open menu) is missing. |
| ToolSeparator | `tool_separator` | **ready**: `orientation` (`vertical` by default, `horizontal`) with the Basic 13×34 implicit size (a 1×30 line inside 6/2 px padding) in the theme border colour. The read-only `horizontal`/`vertical` booleans are spelled as the `orientation` enum values, as in `scroll_bar`. |
| StackView | `stack_view` | **partial**: native owned push/pop/replace/clear/get, current item, depth, empty state, focus transfer and push/pop/replace enter/exit transitions with `busy` exist; targeted navigation and attached metadata are missing. |

### QtQuick.Layouts

| QML type | Circle equivalent | Status and important gap |
|---|---|---|
| Layout | `item::layout()` / `layout_attached` | **ready** for minimum/preferred/maximum/fill/alignment/margin/stretch hints and grid placement/span metadata consumed by the corresponding layouts. |
| RowLayout, ColumnLayout | `row_layout`, `column_layout` | **ready** for linear size negotiation, margins, alignment, stretch factors, RTL and uniform cells. |
| StackLayout | `stack_layout` | Current page, count, implicit size and min/preferred/max hints. |
| GridLayout | `grid_layout` | **ready** for automatic/explicit placement, spans, size negotiation, spacing, alignment, RTL and uniform cell widths/heights. |

### QtQuick.Window

| QML type | Circle equivalent | Status and important gap |
|---|---|---|
| Window | `window` | **partial**: rendering, dimensions, focus, DPR, themes, `title`, `minimum_width`/`minimum_height`, `visibility` with `show`/`hide`/`show_minimized`/`show_maximized`/`show_normal`/`show_full_screen`, and `flags` (frameless, stays-on-top, does-not-accept-focus, plus the native `fixed_size`) exist. `closing` with an `accepted` flag, `close()` and quitting after the last window work as in Qt. Native system-move requests and SDL draggable-region hit-tests are extensions; Wayland uses the latter, not direct `start_system_move`. Screen selection, `maximumWidth`/`maximumHeight` and the rest of Qt's flags remain missing. |
| Screen | `window::screen` / `screen` | **partial**: observable per-window geometry, usable/virtual desktop, name, orientation and scale exist; hardware identity and physical DPI are unavailable from portable SDL3. |

### Effects and shapes

| QML type | Circle equivalent | Status and important gap |
|---|---|---|
| Item.layer / ShaderEffectSource | `item.layer`, `shader_effect_source` | **partial**: live/frozen captures, explicit updates, source bounds/resolution and feedback exist; an item of a fractional size is captured at its own scale, not stretched to whole pixels as in Qt; frozen ShaderEffectSource defers configuration until scheduleUpdate or resumed live playback; layer.effect accepts MultiEffect only, without the full Qt texture-format/sampling surface. |
| MultiEffect | `multi_effect` | **ready** for the documented source/blur/shadow/color/mask subset; Skia kernels are not pixel-identical to Qt, and an unscaled, unrotated effect is drawn from a whole pixel, so its content stays sharp at fractional positions. |
| RectangularShadow | `rectangular_shadow` | **ready** for the source-free rounded-rectangle shadow subset. |
| Glow | `glow` | **ready** for the supported Qt 5 compatibility semantics. |
| InnerShadow | `inner_shadow` | **ready**. |
| RectangularGlow | `rectangular_glow` | **ready**. |
| DropShadow | `drop_shadow` | **ready** for the implemented Qt5Compat source/radius/color/spread/offset/sample/cache subset. |
| OpacityMask | `opacity_mask` | **ready** for source, mask_source, invert and cached. |
| RadialGradient | `radial_gradient` | **ready** for the Qt 5 GraphicalEffects item, including the `source` alpha mask. |
| ConicalGradient | `conical_gradient` | **ready** for the Qt5Compat gradient item with angle, offsets and optional source-alpha mask; not a ShapePath conical fill. |
| Shape, ShapePath | `shape`, `shape_path` | **partial**: solid and linear-gradient fill, stroke and dash patterns with line and angle-arc segments exist; `PathCubic`, `PathQuad`, `PathArc`, `PathSvg` and radial or conical fills do not. |
| PathAngleArc, PathLine | `path_angle_arc`, `path_line` | **ready**. |

### Virtual keyboard

| QML type | Circle equivalent | Status and important gap |
|---|---|---|
| InputContext / Qt.inputMethod | scene text-input hooks, `scene::input_method_query()`, neutral composition events | **partial**: committed text with replacement ranges, preedit text/range, caret rectangle, surrounding text, cursor/anchor and hints cross the host boundary; host-reported `input_panel_visible`/`input_panel_rectangle` exist. `show()`/`hide()` requests, locale and the WebAssembly surrounding-text bridge are missing. |

### Additional controls and data transfer

| QML type/mechanism | Circle equivalent | Remaining limit |
| --- | --- | --- |
| CheckBox | check_box (`check_state`, `tristate`) | `nextCheckState` is the protected virtual `advance_check_state()`, not an assignable function. |
| RadioButton | radio_button (`auto_exclusive` by default) | Complete for sibling exclusivity and ButtonGroup membership. |
| Switch | switch_control | The handle can be dragged and `position` is read-only as in Qt; there is no `visualPosition`. |
| Dial | `dial` | All properties and signals of Qt, except that `moved` is emitted only when the position changes. |
| Slider | slider | Supports live updates, all three snap modes, position and visual_position. |
| ComboBox | combo_box | A string vector or `set_model(rows, &row::name)` in place of textRole; read other roles from your model with current_index, there is no currentValue. highlighted_index, highlighted(index), text_at(index) and find(text) exist. The list scrolls and opens above the control when there is no room below. `editable`, `edit_text`, `accepted`, `validator`, `acceptable_input` and `select_all()` work as in Qt; after picking a row from the list the editor keeps the focus. |
| TextField / TextArea | text_field / text_area | `focus_policy` is `tab_focus` by default, next to `active_focus_on_press`; as in Qt there is no `visual_focus`. No pressed/released/hold payload signals or replaceable backgrounds. |
| Pane, Frame | `pane`, `frame` | Padding, implicit size from a single child and blocked clicks as in Qt. The background cannot be replaced. |
| BusyIndicator | `busy_indicator` | `running`; it stops at once instead of fading out. |
| GroupBox | group_box | Partial label metrics/replacement API: the content starts below the title's height (at least `small_control_height`), as Qt's topPadding follows the label, but the label is not replaceable. |
| MenuSeparator | `menu_separator` | **ready** with the Basic metrics in the theme border colour. |
| Menu / MenuItem | `menu` / `menu_item` | Submenus support `add_menu`, `insert_menu`, `menu_at`, `remove_menu`, `take_menu`, `dismiss`, `cascade`, `overlap`, `current_index`, and the item properties `menu`, `sub_menu`, `highlighted` and `arrow`. A menu taller than the window scrolls; as in Qt's styles the theme sets its width (`menu_width`, 200) and longer labels are elided, except that shortcuts, which Basic does not show, widen it when a long label needs the room. Circle defaults to cascading menus and observes supplied submenus. Detaching a submenu preserves its external owner. Items show their `icon`. The icon of a menu itself, RTL mirroring, native menus and the Action/content replacement model are unavailable. |
| ScrollView / ScrollBar | scroll_area / scroll_bar | Native composition, not a complete Qt ScrollView attached API. As in Qt it is a `pane` and a focus scope, without background and with zero padding; the scroll bars lie along the padded view. The implicit size is the content size with padding. The default content size is the children rectangle of the content, not the implicit size of a single content child, so several children or an explicitly sized child still scroll. As with ScrollView `wheelEnabled` (true by default), the area takes every wheel event over it, even at the end of its content, so an enclosing flickable does not take over; with `wheel_enabled` false the wheel passes through without scrolling the area. Like the ScrollView Flickable, the view (`flickable_item()`) is never smaller than zero, and `content_x`/`content_y` stand for its content position: a wheel, a bar drag or a resize moves it without removing a binding on them. As in ScrollBar, `size` stays within [0, 1], a size that would end the thumb past 1 pulls `position` back to 1 − size, and dragging keeps a binding on `position`. |
| Drag / DropArea | attached drag / drop_area | Internal drags with MIME strings, binary data and in-process payloads; incoming native drops; `dragType: Automatic` hands off to host platform drags where the host implements them (not SDL windows); `dragFinished` exists. Drag images are missing. |
| Control.palette, Control.font, palette propagation | `item::adjust_theme()`, `scene::theme` | One function changes colours, metrics and the font for an item and its descendants; popups start from the scene theme, as in Qt. There is no per-role `palette` object and no `font` on controls other than Label and the text fields. |
| Material attached style | per-scene theme | No Material style/attached singleton; native palette and motion tokens instead. |

## Reading Qt references

Use Qt 6 Quick/Controls documentation when deciding member contracts. Do not
treat Qt Widgets classes as QML types. GraphicalEffects adapters refer to
Qt5Compat.GraphicalEffects available in Qt 6, not a promise to implement removed
Qt 5 modules. Circle has no Qt runtime dependency.

- [Qt Quick](https://doc.qt.io/qt-6/qtquick-qmlmodule.html)
- [Qt Quick Controls](https://doc.qt.io/qt-6/qtquick-controls-qmlmodule.html)
- [Qt Quick Layouts](https://doc.qt.io/qt-6/qtquick-layouts-qmlmodule.html)
- [Qt Quick Effects](https://doc.qt.io/qt-6/qtquick-effects-qmlmodule.html)
- [Qt 5 Compatibility Graphical Effects](https://doc.qt.io/qt-6/qt5compat-graphicaleffects.html)

### Read-only state migration

QML's `readonly property` maps to `readonly_property<T, Owner>`; only `Owner`
can write it. Derived observables use `readonly_property<T, Owner>` or borrowed `property_view<T>` handles rather than writable properties
or raw const property references. Read syntax and BIND dependencies remain the
same; explicitly typed notification callbacks now accept
`const property_view<T>&`. Do not assign derived image source dimensions,
ListView count, ComboBox current text, control hover or button/MouseArea press
state. Change their inputs or deliver input events instead. Subclasses publish
control state through the protected API of their base class.

[Slider.pressed](https://doc.qt.io/qt-6/qml-qtquick-controls-slider.html#pressed-prop)
and [ScrollBar.pressed](https://doc.qt.io/qt-6/qml-qtquick-controls-scrollbar.html#pressed-prop)
remain writable; [AbstractButton.pressed](https://doc.qt.io/qt-6/qml-qtquick-controls-abstractbutton.html#pressed-prop)
and [Control.hovered](https://doc.qt.io/qt-6/qml-qtquick-controls-control.html#hovered-prop)
are observable derived state. This distinction is intentional, not a blanket
rule making every control state immutable.
