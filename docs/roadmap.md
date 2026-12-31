# Missing features and roadmap

## Direction

The next work should turn the existing feature set into a dependable UI engine
before adding more isolated controls or effects. Circle already has a retained
item tree, reactive properties, native and WebAssembly rendering, external
hosting, controls, text editing, layouts and effects. The highest-value work is
now to stabilize the public contracts shared by all of those systems.

The order below is dependency-driven. A later phase should not redefine a
public contract established by an earlier one. Each numbered deliverable should
normally be a separate commit with tests and an accompanying documentation
update.

This roadmap records dependency order, not a list of wholly unimplemented
features. Qt Quick compatibility updates include text naming/alignment/fitting,
button and MouseArea gestures, popup close/dim and numeric transitions, standard
dialog buttons, GridLayout, attached tooltips/scroll indicators and native SkSL
and compatibility effects. Window title, visibility and flags plus SDL
draggable-region APIs are also available. See the [QML coverage inventory](qml-guide.md#coverage-inventory) for member-level
compatibility and the [user guide](user-guide.md) for supported native APIs.


## Current gaps at a glance

This section distinguishes missing work from native alternatives. More detail
about a partial Qt contract belongs in the [QML guide](qml-guide.md), not in a
second implementation log.

| Category | Still missing or incomplete |
| --- | --- |
| Existing visual APIs | Anchor `horizontalCenterOffset`/`verticalCenterOffset` and baseline anchors; `Item.baselineOffset` and layout baseline alignment (`align_baseline` exists, but layouts treat it as vertical centering, while Qt aligns the first-line baselines of a row's `Qt.AlignBaseline` items and grows the row to fit them); MouseEvent flags and full MouseArea filtering/propagation; image network sources/sourceSize/mipmap; shaped/rich text; editor overwrite mode and cursor delegates. |
| Existing control APIs | Switch dragging/positions; ComboBox editing/roles/`find()`; ScrollBar `active` while the attached content moves (Circle's Flickable also does not report `moving` during wheel scrolling, which activates Qt's bars); TextField/TextArea press payloads/background replacement; GroupBox label metrics; TabBar attached metadata; DialogButtonBox alignment/position/platform layout; ScrollView-like `scroll_area` content size derived from the implicit size of its single content child (Circle measures the children rectangle of the content). |
| Existing view/window APIs | ListView sections, headers/footers, variable cells and broader transitions; StackView targeted navigation/attached state and pages that keep an explicit size (Circle always resizes pages to the view); positioner alignment and LayoutMirroring; fuller Window visibility/state/screen/flags. |
| Missing components | Pane and Frame (empty padded/framed panels whose single child provides the content size); a richer input-method abstraction, AnchorAnimation and further value interpolators (vector/rotation). Action-based menu/button sharing and further standard controls need explicit design, not ad-hoc aliases. |
| Declarative DSL | CHILD always attaches through `item::add`, so it cannot fill a default content slot (`scroll_area::add_content`, `menu_bar`/`menu` entries; popups and dialogs do fill their `content_item`) the way a QML default property does. CHILDREN needs its list model to exist when BODY runs and exposes no repeater handle (`count`, `item_at`). A `shortcut` needs its scene at construction instead of resolving it once attached. There are no property aliases, and BIND expressions cannot capture. User-writable values (`text`, `checked`) need `value_changed` glue to stay in sync with a model. |
| Missing mechanisms | Desktop accessibility adapters, KeyNavigation/attached Keys priority, localization catalogs, ICU word boundaries, bidi alignment/mirroring, multi-point gesture handlers, binding-loop detection and broader host/platform services. |
| Deliberate native differences | C++ construction rather than a QML document engine; bindings instead of state interpretation; numeric scale/opacity rather than separate render-thread animators; SkSL rather than Qt shader packages. |

### Already available — not backlog

Do not re-add these as missing: Grid/Flow, size-negotiating linear/GridLayout,
native Component/Loader factories, StackView core lifecycle, attached ToolTip
and ScrollIndicator, Behavior of any type, sequential/parallel groups and typed
PropertyAction, Popup/ListView numeric transitions, Dialog standard buttons,
native SkSL ShaderEffect, ToolButton/ToolBar/ToolSeparator, MenuBar/MenuBarItem,
Drawer, ConicalGradient/DropShadow/OpacityMask, window title/visibility/flags
and SDL draggable-region hit tests. Their subsets are documented, not
claims of complete Qt coverage.

### Completed API and integration updates

- **Animations and DSL:** owned/nested sequential and parallel groups share one
  clock, preserve unused sequential tick time and cancel children on stop or
  destruction. Typed PropertyAction assigns immediately. Numeric from = 0 is
  explicit; NaN means unset/reset. Multi-level COMPONENT/BODY/DECLARE inheritance
  uses free-template child lookup and explicit BODY types, without virtual
  inheritance. Behavior owns a NumberAnimation or a typed
  PropertyAnimation, not arbitrary groups.
- **Visual and control APIs:** Text has the text property (value remains an alias),
  alignment, fitting/minimum sizes, styles and font capitalization. Image has
  fill modes/alignment; buttons have release/cancel/hold signals, focus reasons
  and the `icon` group with `display` (no icon themes);
  MouseArea has gesture payloads and drag. Popup has close policies, dim and numeric
  enter/exit transitions; Dialog has standard buttons, results, replacement parts
  and DialogButtonBox. ListView has native add_transition/displaced transitions.
- **Window integration:** `title`, `minimum_width`/`minimum_height`,
  `visibility` with the Qt show/hide methods,
  `flags` (frameless, stays-on-top, does-not-accept-focus and the native
  `fixed_size`), native system-move requests and SDL draggable-region hit tests
  are available. Wayland
  uses the hit-test path; direct start_system_move() remains unsupported there.
- **Embedded rendering:** embedded_view is the facade for frame-driven native
  OpenGL/OpenGL ES hosts. Views isolate runtimes, timers, animations, mutable fonts
  and posted input while sharing a per-context Ganesh device. Current-context
  discovery covers GLX/EGL/Windows/macOS, with current-FBO refresh and context
  replacement/abandonment. The default preserve and opt-in host_resets GL-state
  policies, synchronous neutral input, bounded asynchronous event queue and
  optional cursor/clipboard/IME services are implemented. The explicit
  runtime/scene/raster_target/external_opengl_device APIs remain the advanced
  CPU, offscreen, reactive and custom-loader path.

Embedded views require owner-thread lifecycle/rendering, a current native GL/GLES
context and a zero-origin viewport matching logical size times DPR. The host owns
presentation. Plugins must resolve the same shared circle-core image and destroy
their view before unload. Borrowed WebGL/Vulkan/Metal/Direct3D remain unsupported.
See [external integration](external-framework-integration.md) for the full contract.

### API migration notes

- Slider defaults to `no_snap`. Set `snap_mode = slider::snap_always` to retain
  stepped dragging when `step_size` is positive.

- Replace `combo_box::count()` and `menu::count()` with the read-only `count`
  property. Use `*control.count` for an integer snapshot or `BIND_EQ(control.count)`
  for a live value. Repeater count and Item child extents are also read-only.
  Item `z` now uses `unit`, including in explicitly typed callbacks.

- The `align_*` values of Text, Image and the text editors now equal the layout
  `alignment_flag` values. Code that uses the names only needs a rebuild; replace
  hard-coded or stored numbers.
- `reset_horizontal_alignment()` of Text and the text editors is gone, and an
  assigned `align_left` no longer keeps right-to-left text at the left. Set
  `align_by_text_direction = false` for that.
- `menu` is as wide as the theme's `menu_width` (200) instead of its widest item,
  and longer labels end with an ellipsis. Set `width` on a menu or `menu_width` in
  the theme for another width.
  `padding` now also insets its items.
- Single-line labels of controls, GroupBox and Dialog titles and placeholders end
  with an ellipsis when too long instead of running past the control. `text`
  itself only does so with `elide` set.
- `behavior` is now `behavior<T>`: write `behavior<unit>` where you name the type.
  Calls of `behavior_on()` do not change, but need `circle/behavior.hpp`.
  `color_animation` is an alias of `property_animation<color>`.
- `item::visible` reads false below a hidden ancestor, also for the content of a
  closed popup. A child's `value_changed()` then reports the ancestor's changes
  too. `child_visibility_changed` still reports only children hidden or shown
  themselves.
- `item::enabled` reads false below a disabled ancestor. Keep the value elsewhere
  if you need the one assigned to the item. Dimming both a group and its child by
  `enabled` now applies twice. Custom controls use `enabled` instead of
  `effectively_enabled()` and `enabled.value_changed()` instead of
  `on_effective_enabled_changed()`.
- `flickable` and `list_view` no longer clip by default. Set `clip = true` where
  content must stay inside; `scroll_area` still clips its content.
- `list_view` no longer replaces a `current_index` of -1 or past the end, and
  `model->reset()` keeps the index. A model filled with `reset()` instead of
  insertions starts without a current row, so assign `current_index = 0`.
- Popup, Dialog, Menu, Drawer and ToolTip are no longer items:
  - They stay with their parent, so `x` and `y` are relative to it. Use
    `open_at()` for scene coordinates.
  - They are not in `children()` and do not convert to `item_ptr`. Use
    `set_parent()` instead of `parent->add(popup)`, and `child_host()` where a
    function takes the parent item.
  - Children belong to `content_item`, inset by `padding`. Set `padding = 0` to
    keep the old positions.
  - `anchors` only has `center_in()`.
  - A plain Popup stays inside the window only with `margins = 0`.
  - `focus` replaces `take_focus` and is false for a plain Popup, which then
    ignores Escape.
- Replace Popup dismissal booleans with close_policy.
- `tab_bar::count()` is now the read-only `count` property inherited from
  `container`; `add_tab()` still returns an owned `tab_button`.
- Replace `radio_button::group` strings with sibling `auto_exclusive` (the
  RadioButton default) or an explicit `button_group`.
- Observe `active_focus`, not `focus`, for "receives keys" state; `focus` is now
  a scoped request. Use `focus_policy` instead of relying on every control
  taking click focus. Timer `running` now starts/stops it; use `restart()`
  where start() previously restarted a running timer.
- Replace Dialog accept/reject text/visibility helpers and finished/no_result
  with standard buttons and integer result codes. Retain external owners for
  custom Dialog parts.
- Keep transition owners alive while assigned to Popup/ListView tracking references.
- Shader files use native SkSL, not Qt .qsb packages. Loader asynchronous creation
  is deferred owner-thread polish, not background incubation or QML loading.

For usage, see the [user guide](user-guide.md); for detailed compatibility, see
the [QML guide](qml-guide.md).

### Deliberate policy and temporary substitutes

- State/PropertyChanges/AnchorChanges interpretation is not planned for the
  current native model. Bind desired values explicitly; anchor topology changes
  still need explicit configuration. Binding restoration, transactions, wildcard
  matching and anchor rollback are not supplied.
- Translation bindings are a temporary application workaround. Catalogs,
  language selection, plural rules/extraction and built-in translated messages
  remain planned, not implemented.
- Scale/OpacityAnimator are not separate types by design. NumberAnimation
  publishes reactive values on the owner thread, not independently on a render
  thread. It is a visual substitute with different observation/pacing semantics.
- Loader is optional. Its asynchronous flag defers owner-thread construction,
  not resource loading or worker incubation.
- Material is not a missing widget: a per-scene palette/motion theme exists,
  while a Material style/attached API and global style system do not.
- Qt .qsb, custom vertex shaders and foreign GPU backends are deferred
  integrations, not prerequisites for native ShaderEffect.

See [native QML substitutes](qml-guide.md#native-substitutes-for-qml-mechanisms)
for binding examples and the limits of these alternatives.

## Foundations and unresolved decisions

Before completing dependent public APIs, resolve:

1. **Observable read-only values — resolved.** `readonly_property<T, Owner>`
   stores the value and restricts writes to the owner. `property_view<T>`
   provides a common read-only handle. Signals and bindings preserve publication order.
2. **Requested versus active focus — resolved.** `focus` is a scoped request,
   `active_focus` a read-only view; `focus_scope` and Popup are scopes and
   adoption/restoration follow Qt rules. As in Qt, a plain Popup takes focus
   only when its `focus` is true.
3. **Ownership of replaceable subcontrols — resolved as a rule.** Created parts
   are owned, supplied parts are observed (Dialog parts, Container entries).
   New replaceable parts such as backgrounds must follow the same rule;
   tracking_ptr alone never defines ownership.
4. **ButtonGroup and Container — resolved.** ButtonGroup and `auto_exclusive`
   replaced the string radio groups; `container` is TabBar's base, not
   owned-LIFO StackView's.
5. **Diagnostics — resolved for anchors, timers and binding cycles.** Invalid
   anchors are rejected and reported through `report_diagnostic()`;
   Timer.running is the control as in QML. Binding cycles that do not settle
   are stopped and reported with the location of the binding, by default only
   in builds without `NDEBUG`.
6. **Property shape inconsistencies.** Image source dimensions and derived
   control states now use restricted views. Font is not `property<font>`.
7. **Scheduling and scale.** Optional native vsync pacing is first-window
   oriented; large Repeater insertion can repeatedly scan siblings. Measure
   these independently from deferred layout batching.
8. **Overlay contracts.** Nested/concurrent popup focus restoration and the
   full content/action replacement model need coverage before being frozen.
9. **GPU backend beyond OpenGL.** Ganesh renders only through OpenGL, which
   macOS has deprecated since 10.14 and caps at 4.1 (translated to Metal on
   Apple Silicon). Ganesh's Metal backend is the intended macOS target: a Metal
   render device with a `CAMetalLayer` window surface, keeping the
   backend-neutral effects and layers, while OpenGL remains for borrowed host
   contexts. Whether to move every platform to Graphite, Skia's successor to
   Ganesh, is a separate long-term decision.

The phases below give dependency order and exit criteria, not promised dates.

## Phase 0 — Establish a release-quality baseline

1. **CI configured:** `.github/workflows/build.yml` builds with GCC and Clang,
   runs the raster headless suite, GPU/plugin integration under Xvfb/Mesa, and
   both WebAssembly smoke paths on hosted Ubuntu runners.
   `.github/workflows/platform-builds.yml` builds Circle with its examples and
   runs the raster suite on Windows (MSVC) and macOS in Release, and cross-builds
   Android/arm64. Mesa coverage does not establish physical-GPU coverage, and GPU
   integration is not run on Windows or macOS.
2. **Sanitizer jobs configured:** native raster CI has separate AddressSanitizer
   and UndefinedBehaviorSanitizer jobs, including shared-library link flags and
   fail-fast runtime options. Repeated subtree ownership/polish and runtime
   replacement stress tests run in that suite. GPU integration additionally
   repeats plugin unload/reload and synthetic context replacement; physical
   driver resets and OS suspend/resume remain platform-validation work.
   Local GCC ASan+UBSan raster validation now passes with leak detection enabled.
   Skia-facing translation units exclude vptr checks because release Skia lacks
   RTTI; public-only consumers retain those checks. Allocation hooks, deterministic
   Catch2 headless setup and last-font-service cache cleanup are covered.
   Configure required status checks in repository settings before treating
   these jobs as a merge gate.
3. **Implemented:** native public compiled types/functions use explicit
   `CIRCLE_API`; automatic Windows exports are disabled. Hidden implementation
   objects feed the shared library and a non-installed internal-test archive.
   Linux links against a reviewed ABI owner allowlist and audits exported symbols
   after linking; a public-only consumer and real plugins verify the shared path.
   Windows and macOS CI link the public consumer and plugins against the shared
   library, but no PE/Mach-O export audit equivalent to the ELF allowlist exists.
4. **Implemented:** optional native `perf` Release preset measures six cases:
   scene hit-test traversal, layout/polish, 64 KiB text layout, 1 MiB editing,
   PNG decode and raster layer/effect rendering. JSON reports include median/p95
   and investigation budgets; `--check` optionally enforces Release budgets.
   CI collects reports without timing gates on variable hosted runners.
   See [workloads and initial measurements](../benchmarks/README.md).
5. Documentation is now split into user guide, contributor architecture, QML
   migration/coverage and this roadmap. Keep those contracts synchronized with
   implementation and tests.

Exit criterion: every supported platform configuration has a repeatable build
and smoke path, sanitizer failures block changes, exported ABI is intentional,
and the current performance envelope is measurable.

### Current foundation verification

Latest local validation of the foundation changes (GCC 14.3.0 on Linux):

| Configuration | Result |
| --- | --- |
| Native raster/dummy | 408 CTest cases passed, including the shared-library consumer. |
| GCC ASan + UBSan raster/dummy | 408 cases passed with leak detection enabled and no leak suppressions; vptr remains enabled in the public consumer and excluded at the Skia boundary. |
| Native OpenGL | Eight GPU cases / 208 assertions passed on NVIDIA; repeated dynamic-plugin unload/reload and context replacement also passed. |
| WebAssembly Debug | Build passed; WebGL/SwiftShader and raster browser smoke tests both passed in temporary Chromium. |
| Performance Release | All six p95 investigation budgets passed. |

Native Windows/macOS export inspection remains unverified. Local Chromium used a
temporary no-sandbox wrapper because this container does not provide the browser
sandbox; the hosted workflow keeps Chromium's sandbox and instead lifts Ubuntu's
AppArmor restriction on unprivileged user namespaces. The temporary browser is
not a repository asset.

## Phase 1 — Stabilize reactive and focus contracts

1. **Implemented:** pointer-sized `property_view<T>` handles keep writers
   private/protected, adapt notifications without exposing mutable callback
   payloads, and work directly in BIND/BIND_EQ. Existing const-reference members,
   Behavior state and derived image/control/view state are migrated. Slider and
   ScrollBar pressed retain their Qt-compatible writable contract. Direct view
   reads follow ordinary reference lifetime rules; captured bindings follow writer
   movement and destruction. Publication ordering and reentrant callbacks are
   covered by contract tests.
2. **Implemented:** requested `focus` is exclusive per focus scope and read-only
   `active_focus` marks the receiving item and its enclosing scopes.
   `focus_scope`, Popup scopes, Qt adoption on attachment, popup restoration
   and yielding on hide/disable/reparent/destruction are covered by tests.
3. **Implemented:** deterministic Tab/Shift+Tab traversal with tab/backtab
   reasons, `active_focus_on_tab`, `next_item_in_focus_chain()`,
   `scene::move_focus()`, popup tab fences and Control `focus_policy`. Tests
   cover disabled, hidden, overlay, editor and dynamically inserted items.
4. **Completed:** `text_item` is exposed through the `text` alias, permitting
   the QML-compatible `text` property; `value` remains a compatibility reference.
5. **Implemented:** Timer `running` controls scheduling (start/stop/restart,
   interval/repeat restarts), anchor contract violations are rejected with
   deterministic diagnostics, and binding cycles that do not settle are
   reported in debug builds.

Exit criterion: public derived state cannot be assigned accidentally, focus is
observable and deterministic across every scene mode, and later controls no
longer need provisional property shapes.

## Phase 2 — Accessibility and complete keyboard operation

1. **Implemented:** a backend-neutral semantic tree (`accessible_node`) with role,
   name, description, value, state, bounds, actions and children.
2. **Implemented:** controls describe themselves through
   `item::describe_accessibility()`, the attached `accessible` overrides role/
   name/description/ignored, and semantic invalidation follows visual
   invalidation with a once-per-frame adapter flush.
3. **Implemented:** standard controls operate from the keyboard: buttons,
   toggles, sliders, spin and combo boxes, tab bars, menus (arrows, Return and
   plain-letter mnemonics), dialogs (Escape rejects) and editors (Menu key or
   Shift+F10 opens the context menu). StackView has no built-in keys, as in Qt.
4. **Implemented:** `accessibility_adapter` with a recording adapter in
   headless tests and a WebAssembly ARIA DOM mirror as the first native stack,
   verified by the browser smoke test. Desktop AT-SPI/UI Automation/
   NSAccessibility bridges remain future adapters outside control logic.
5. **Implemented:** `&` mnemonics on button-family controls (Alt routing in
   the scene) and `visual_focus`, which limits focus rings to keyboard reasons.

Exit criterion: the controls gallery is fully usable without a pointer and its
semantic tree can be validated in headless tests and inspected through one
native accessibility stack.

## Phase 3 — Make text internationalization correct

1. **Implemented (native):** detail::text_shaping uses SkShaper/HarfBuzz with
   font fallback and ICU; Text, TextInput and TextEdit draw shaped blobs and
   share caret maps. Left-to-right paragraphs shape once and are cached; the
   only fast path is an ICU-equivalent ASCII line-break segmenter. WebAssembly
   still uses glyph advances (no HarfBuzz/ICU in its Skia build).
2. **Implemented:** cursor movement, keyboard selection, Delete, hit testing
   and password masks use grapheme clusters (Backspace removes a code point, as
   in Qt); public positions remain UTF-16 units. Word navigation follows Qt's
   QTextLayout SkipWords rules (spaces, separator runs, other runs) rather than
   ICU word boundaries.
3. **Implemented:** Unicode line breaking, script/font fallback runs and
   bidirectional reordering for rendering and carets; right-to-left text aligns
   right by default (`align_by_text_direction`, `effective_horizontal_alignment` on
   Text/TextInput/TextEdit, one alignment for all TextEdit paragraphs like Qt
   Quick); Row/Grid/Flow gained
   `layout_direction` (layouts already had it). LayoutMirroring (anchors and
   control internals) and bidi-aware selection highlights remain.
4. **Implemented:** `input_method_state` (surrounding text, cursor/anchor,
   hints, caret) pushed to hosts on change, commit replacement ranges and
   host-reported input-panel visibility/rectangle. Not yet bridged into the
   WebAssembly hidden text field; no explicit show/hide requests.
5. **Implemented:** `test/text_conformance_test.cpp` covers combining marks,
   emoji ZWJ sequences, Arabic joining and direction, Hebrew and mixed-direction
   carets, CJK line breaking, font fallback and editor/shaping agreement.
   Font-dependent checks skip when the machine lacks a fallback font.
6. **Future localization:** introduce translation catalogs, a language-selection
   service and translated built-in control messages. Application-owned language
   bindings are the temporary native substitute, not a completed catalog system.

Exit criterion: rendering, cursor motion, selection, wrapping and IME agree on
the same shaped text model for representative international input.
Status: met on native platforms; WebAssembly still lacks HarfBuzz/ICU, and
selection highlights in bidirectional lines are a single logical span.

## Phase 4 — Move resource loading off the render thread

1. **Implemented:** `runtime::run_in_background()` with a shared worker pool,
   owner-thread completions, cancellation, error diagnostics, a thread-safe
   wake hook and a closed queue after runtime destruction.
2. **Implemented:** Image I/O and decode run in a pure decoder (on a worker when
   `asynchronous`); GPU upload stays in Skia at first draw. `status`,
   `progress`, error diagnostics and cancellation on source change or
   destruction are covered by tests.
3. **Implemented:** `runtime::images()` is a bounded LRU cache keyed by source
   with pixel-byte accounting; GPU resources stay in device caches.
4. Font discovery still runs synchronously; move it only if profiling shows
   it matters.

Exit criterion: a slow or failed image load cannot block a frame, publish into a
destroyed runtime or retain resources after plugin unload.
Status: met for asynchronous images; worker threads are joined when the
library unloads and caches belong to runtimes.

## Phase 5 — Finish the ordinary application surface

1. **Implemented:** `int_validator`, `double_validator`, a partial-matching
   `regular_expression_validator` and Qt-syntax `input_mask` drive
   TextInput/TextField `acceptable_input` and gate accepted/editing_finished.
   TextArea has no validator, matching Qt. Error presentation stays an
   application binding on `acceptable_input`; masked `text` keeps blanks
   (documented deviation).
2. **Implemented:** `button_group` (with attached `group`) and AbstractButton
   `auto_exclusive` replaced the provisional string radio group API.
3. **Implemented:** `container` with explicit owned/observed entries is the base
   of `tab_bar`, which also gained `position`.
4. **Implemented:** Popup `close_policy`, standard dialog buttons, requested
   versus active focus, and a `container`-based `dialog_button_box` with
   attached `button_role` for custom buttons.
5. `grid_layout`, attached scroll indicators, ListView current item/highlight/
   key navigation/positioning and CheckBox tristate are implemented. Remaining
   ordinary control gaps are recorded in the coverage inventory.

Exit criterion: common desktop and embedded forms can be built without private
helpers or provisional public APIs.

## Phase 6 — Extend native animation composition

1. Common native `animation` playback, owned groups, runtime clock, cancellation
   and natural completion are implemented. Extend direction/pause/current-time
   semantics only when needed, without replacing the ownership contract.
2. **Implemented:** sequential/parallel groups, typed immediate PropertyAction,
   `pause_animation` steps, `property_animation<T>` and `color_animation`. Scale/opacity deliberately use
   number_animation, not separate render-thread Animator types.
3. Current state-dependent UI values deliberately use explicit bindings, not
   a State/PropertyChanges interpreter. Automatic change restoration, anchor
   rollback and state-matching transitions are not planned as a requirement of
   this delivery. Document where the native idiom differs instead of claiming
   full QML state semantics.
4. **Implemented:** native typed transitions now also drive StackView
   push/pop/replace enter/exit and positioner populate/add/move. They still do
   not provide state matching; control-internal transitions stay style code.

Exit criterion: native animation composition can be interrupted safely without
leaking registrations; state-dependent values stay declarative through bindings.

## Phase 7 — Broaden input and platform integration

1. **Implemented:** per-device/per-ID routing with independent item grabs,
   handler grabs and per-point exclusive arbitration. Multi-point gesture
   handlers (PinchHandler) remain.
2. **Implemented:** timestamp-based velocity tracking for handler points and
   Flickable, transform-correct drag deltas and decelerating flick physics.
   Multi-point handler filters, overshoot bounds and drag thresholds remain.
3. **Implemented:** binary MIME access, typed in-process payloads,
   `drag_finished` and `drag_type` automatic with a host platform-drag hook
   (scene virtual and embedded service). SDL still cannot initiate outgoing
   platform drags, so SDL windows drag internally.
4. `application_state` (Qt Application.state) now follows SDL background/
   foreground and focus events; backgrounding cancels pointer sequences and
   low-memory warnings clear the image cache. Platform validation of
   suspend/resume, multi-monitor DPR and context recovery on Windows, macOS and
   WebAssembly remains.

Exit criterion: touch-oriented interfaces and native data transfer work without
special cases in controls or host adapters.

## Deferred integrations

- Qt `.qsb` and custom vertex-shader compatibility beyond the implemented
  native SkSL `shader_effect` contract.
- Borrowed Vulkan, Metal or Direct3D rendering.
- Native texture export and adoption of an existing native window.
- Additional legacy-shaped graphical-effect adapters beyond the implemented
  `conical_gradient`, `drop_shadow` and `opacity_mask` port subset.

These are valuable but should not preempt correctness, accessibility,
international text, non-blocking resources or stable public contracts.

## Recommended first implementation tranche

Start with Phase 0 and the first three items of Phase 1:

1. CI plus sanitizer configurations run on hosted runners; enable required
   checks, then extend lifetime stress coverage.
2. Explicit export annotations and Linux ABI owner auditing are implemented;
   add PE/Mach-O export audits to the Windows/macOS jobs.
3. `readonly_property<T, Owner>` and derived-state migrations are implemented.
4. Requested versus active focus and Tab/Shift+Tab traversal are implemented.

This tranche has the largest leverage: it protects all later work, removes
several documented API blockers and enables accessibility and control cleanup
without another compatibility-breaking migration.
