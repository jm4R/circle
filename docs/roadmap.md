# Missing features and roadmap

This document lists only work that is not finished. What exists is described in the
[user guide](user-guide.md), member-level compatibility in the
[QML coverage inventory](qml-guide.md#coverage-inventory), and API changes in the
[changelog](../CHANGELOG.md).

## Direction

The next work should turn the existing feature set into a dependable UI engine
before adding more isolated controls or effects. Contracts shared by many
subsystems come first, because later work should not redefine them. Each item
should normally be a separate commit with tests and documentation. The order gives
dependencies, not promised dates.

## Current gaps at a glance

More detail about a partial Qt contract belongs in the [QML guide](qml-guide.md).

| Category | Still missing or incomplete |
| --- | --- |
| Existing visual APIs | MouseEvent flags and full MouseArea filtering/propagation; image network sources/sourceSize/mipmap; rich text; editor overwrite mode and cursor delegates. |
| Existing control APIs | Replaceable appearance; TextField/TextArea press payloads; GroupBox label metrics; TabBar attached metadata; DialogButtonBox alignment/position/platform layout; ScrollView-like `scroll_area` content size derived from the implicit size of its single content child (Circle measures the children rectangle of the content). |
| Existing view/window APIs | ListView headers that stay in view and broader transitions; StackView targeted navigation/attached state and pages that keep an explicit size (Circle always resizes pages to the view); positioner alignment and LayoutMirroring; fuller Window visibility/state/screen/flags. |
| Missing components | In TableView and TreeView moved columns and transitions; a richer input-method abstraction, AnchorAnimation and a RotationAnimation with a direction. Action-based menu/button sharing and further standard controls need explicit design, not ad-hoc aliases. |
| Declarative DSL | CHILDREN needs its list model to exist when BODY runs and exposes no repeater handle (`count`, `item_at`). There are no property aliases, and BIND expressions cannot capture. User-writable values (`text`, `checked`) need `value_changed` glue to stay in sync with a model. |
| Platforms | An Android application project and runs on devices; directional focus, remote control keys and an application template for Android TV. |
| Missing mechanisms | Desktop accessibility adapters, KeyNavigation/attached Keys priority, localization catalogs, ICU word boundaries, LayoutMirroring, multi-point gesture handlers and broader host/platform services. |

### Deliberate policy and temporary substitutes

These are not gaps to fill:

- UI is constructed in C++, not by a QML document engine.
- State/PropertyChanges/AnchorChanges interpretation is not planned. Bind desired
  values explicitly; anchor topology changes still need explicit configuration.
  Binding restoration, wildcard matching and anchor rollback are not supplied.
- Scale/OpacityAnimator are not separate types. NumberAnimation publishes reactive
  values on the owner thread, not independently on a render thread.
- Loader's asynchronous flag defers owner-thread construction, not resource loading
  or worker incubation.
- Material is not a missing widget: a per-scene palette/motion theme exists, while a
  Material style/attached API and a global style system do not.
- Shaders use SkSL rather than Qt shader packages.

Application-owned translation bindings are a temporary workaround until
[localization](#text-and-localization) exists. See
[native QML substitutes](qml-guide.md#native-substitutes-for-qml-mechanisms) for
binding examples and the limits of these alternatives.

## Foundations and unresolved decisions

Before completing dependent public APIs, resolve:

1. **Replaceable appearance.** A control draws itself, so changing more than theme
   values means deriving from it and painting all of it. Optional `background` and
   `indicator` parts, as in Qt, could replace single parts while the direct painting
   stays the default. New parts follow the existing ownership rule: created parts are
   owned, supplied parts are observed.
2. **Overlay contracts.** Nested/concurrent popup focus restoration and the full
   content/action replacement model need coverage before being frozen.
3. **Font shape.** Font is a group of properties, not `property<font>`.
4. **Scheduling and scale.** Optional native vsync pacing is first-window oriented;
   large Repeater insertion can repeatedly scan siblings. Measure these
   independently from deferred layout batching.
5. **GPU backend beyond OpenGL.** Ganesh renders only through OpenGL, which macOS
   has deprecated since 10.14 and caps at 4.1 (translated to Metal on Apple
   Silicon). Ganesh's Metal backend is the intended macOS target: a Metal render
   device with a `CAMetalLayer` window surface, keeping the backend-neutral effects
   and layers, while OpenGL remains for borrowed host contexts. Whether to move every
   platform to Graphite, Skia's successor to Ganesh, is a separate long-term decision.

## Before the first beta

These change public contracts, so they come before the release:

1. One description of platform services (clipboard, cursor, input method, file
   dialogs, drags) used by every scene, instead of virtual functions of `scene` and
   separate fields of `embedded_platform_services`. This also connects
   `embedded_platform_services::start_drag`, which is declared but never called, and
   lets embedded hosts report an asynchronous clipboard.
2. One virtual way to find the item that takes the children of a container. Adding a
   child to a `pane`, `tool_bar` or `scroll_area` through an `item_ptr` currently
   bypasses the content item.
3. Control hierarchy as in Qt: `tool_bar` and `scroll_area` are panes; text controls
   gain `visual_focus` and `focus_policy`, and `control` gains `hover_enabled`.
4. One type for horizontal/vertical orientation and one for text alignment, and the
   corrected name `set_emergency_family`.
5. A public `gfx::context` without SDL and device members.
6. ARIA roles for tables and trees with rows, columns and levels; value ranges and
   increase/decrease for sliders and spin boxes; explicit "not selected" and
   "collapsed" states.

The release itself needs live runs on Windows, macOS and Wayland, a tagged
reactive-cpp version and a Circle version tag.

## Platform verification

### Current foundation verification

The [hosted workflows](architecture.md#continuous-integration) do not verify:

- the exported symbols of the Windows and macOS libraries, which have no equivalent of
  the ELF allowlist;
- GPU rendering on Windows and macOS, and on physical GPUs in CI;
- driver resets, OS suspend/resume, context recovery and multi-monitor DPR changes.

Configure required status checks in repository settings before treating the jobs as a
merge gate.

## Memory and rendering cost

1. Reduce the cost of a plain item, about 14 KB against 2 KB in Qt, by observing its
   own properties without a signal connection for each and creating anchor and layer
   data on first use. Create the list of a `combo_box` when it opens.
2. Skip items outside the clipped area, allowing for painting outside their bounds.
3. Redraw only the changed part of a scene. Today a blinking cursor repaints the
   whole window, which matters most for raster targets and embedded views.
4. Make `shortcut` independent of popups and tool tips, so that the core does not
   depend on controls.
5. Move font discovery off the owner thread only if profiling shows it matters.

Exit criterion: the [benchmarks](../benchmarks/README.md) show the gain of each step
without changes of behavior.

## Accessibility

1. Bridge the semantic tree to AT-SPI, UI Automation and NSAccessibility through
   `accessibility_adapter`, outside control logic.
2. Update only the changed elements of the ARIA DOM mirror instead of rebuilding it,
   so that screen readers keep their place.
3. Check the browser and desktop paths with real screen readers.

Exit criterion: the widget gallery can be used with a screen reader in a browser and
on each desktop system.

## Text and localization

1. Shape text in WebAssembly, whose Skia build lacks HarfBuzz and ICU, and bridge the
   input-method state into its hidden text field.
2. Add LayoutMirroring for anchors and control internals, and selection highlights
   that follow bidirectional runs instead of a single logical span.
3. Add explicit requests to show and hide the input panel.
4. Introduce translation catalogs, a language-selection service, plural rules,
   extraction and translated built-in control messages.
5. Add rich text to `text`, starting with styled runs and links.

Exit criterion: rendering, cursor motion, selection, wrapping and IME agree on the
same shaped text model on every platform, and an application can switch its language.

## Input

1. Multi-point gesture handlers (PinchHandler) and multi-point handler filters.
2. Overshoot bounds of Flickable and configurable drag thresholds.
3. Outgoing operating-system drags from SDL windows, which SDL cannot start yet.

Exit criterion: touch-oriented interfaces and native data transfer work without
special cases in controls or host adapters.

## Android applications and Android TV

Planned after the first beta. CI cross-builds the library for Android/arm64, but
the repository has no application project and nothing has run on a device.

1. Package an example as an APK with SDL's Android activity, and run it on a phone
   and in an emulator. Check the GLES renderer, density, rotation, suspend/resume
   with context loss, touch scrolling, the on-screen keyboard and the clipboard.
   Build with 16 KB page alignment.
2. Map the keys Android adds: Back closes the topmost popup or page before it
   leaves the application, and the center key of a remote control activates the
   focused control.
3. Move focus with the arrow keys to the nearest control in that direction, as an
   option of a scene or focus scope next to the Tab chain. Controls that use arrows
   themselves, such as sliders, lists and editors, keep them. Explicit targets
   belong to the missing KeyNavigation. Keyboards and gamepads on other
   platforms can use the same mechanism.
4. Support Android TV: an application template with the leanback launcher entry,
   a banner and an optional touchscreen, plus a theme with larger controls and a
   focus indication visible from a distance.

Exit criterion: the widget gallery runs on a phone, and every control in it can be
reached and used on a television with a remote control alone.

## Deferred integrations

- Qt `.qsb` and custom vertex-shader compatibility beyond the native SkSL
  `shader_effect` contract.
- Borrowed WebGL, Vulkan, Metal or Direct3D rendering.
- Native texture export and adoption of an existing native window.
- Additional legacy-shaped graphical-effect adapters beyond `conical_gradient`,
  `drop_shadow` and `opacity_mask`.

These are valuable but should not preempt correctness, accessibility,
international text or stable public contracts.
