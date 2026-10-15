# Circle engine roadmap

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
and compatibility effects. Window borderless and SDL draggable-region APIs are
also available. Consult [the coverage inventory](qml-usage-coverage-plan.md)
and [remaining compatibility gaps](qml-port-remaining-gaps.md) for current status.

## Phase 0 — Establish a release-quality baseline

1. Add CI for GCC and Clang native builds, the raster headless suite, the GPU
   integration suite under a virtual display, and both WebAssembly smoke paths.
2. Add AddressSanitizer and UndefinedBehaviorSanitizer jobs for the native
   raster suite; add focused lifetime stress tests for item ownership, runtime
   replacement, plugin unload and context loss.
3. Replace automatic shared-library exports with an explicit `CIRCLE_API`
   annotation and maintain a public-symbol allowlist. Keep private Skia, SDL and
   current-context implementation types hidden.
4. Add small performance baselines for scene traversal, layout/polish, text
   layout, large text editing, image decode and layer/effect rendering. Record
   budgets rather than relying on informal visual checks.
5. Reconcile stale architecture statements with implemented layouts, text
   controls and external hosting, then make the coverage document the single
   inventory of supported and partial APIs.

Exit criterion: every supported platform configuration has a repeatable build
and smoke path, sanitizer failures block changes, exported ABI is intentional,
and the current performance envelope is measurable.

## Phase 1 — Stabilize reactive and focus contracts

1. Introduce an observable `read_only_property<T>` or property view with a
   private writer capability. Migrate existing const references and derived
   control state without changing notification ordering.
2. Separate requested `focus` from read-only `active_focus`; define focus scopes,
   adoption on scene attachment, restoration after popup closure and behavior
   during reparenting or destruction.
3. Implement deterministic Tab/Shift+Tab traversal, focus reasons and a public
   way to move focus forward/backward. Cover disabled, hidden, overlay and
   dynamically inserted items.
4. **Completed:** `text_item` is exposed through the `text` alias, permitting
   the QML-compatible `text` property; `value` remains a compatibility reference.
5. Resolve the remaining foundational inconsistencies: make timer running state
   coherent with animation control, turn anchor contract violations into
   deterministic diagnostics, and document binding-cycle behavior.

Exit criterion: public derived state cannot be assigned accidentally, focus is
observable and deterministic across every scene mode, and later controls no
longer need provisional property shapes.

## Phase 2 — Accessibility and complete keyboard operation

1. Define a backend-neutral semantic tree with role, name, description, value,
   state, bounds, actions and parent/child relationships.
2. Derive default semantics from controls while allowing explicit overrides on
   items. Make semantic invalidation follow the same ownership and scene rules
   as visual invalidation.
3. Implement keyboard-only operation for every standard control, including
   menus, dialogs, tab bars, stack navigation and text controls.
4. Add one native accessibility adapter first, with a mock adapter used by
   deterministic headless tests; keep platform adapters outside control logic.
5. Add mnemonic labels and visible focus indication controlled by focus reason.

Exit criterion: the controls gallery is fully usable without a pointer and its
semantic tree can be validated in headless tests and inspected through one
native accessibility stack.

## Phase 3 — Make text internationalization correct

1. Add a shaping abstraction backed by SkShaper/HarfBuzz and preserve a simple
   fast path only where it produces equivalent glyph runs.
2. Replace code-point cursor movement with grapheme-cluster boundaries; make
   selection, deletion, hit testing and password masking operate on the same
   boundary model while public positions remain UTF-16 units.
3. Add Unicode line breaking, script/font fallback runs and bidirectional text.
   Then implement horizontal direction and alignment consistently in text,
   editors, positioners and controls.
4. Extend the input-method boundary with surrounding text, selection updates,
   cursor/anchor state and keyboard visibility.
5. Add conformance fixtures for combining marks, emoji ZWJ sequences, Arabic,
   Hebrew, mixed-direction text, CJK line breaking and fallback fonts.
6. **Future localization:** introduce translation catalogs, a language-selection
   service and translated built-in control messages. Application-owned language
   bindings are the temporary native substitute, not a completed catalog system.

Exit criterion: rendering, cursor motion, selection, wrapping and IME agree on
the same shaped text model for representative international input.

## Phase 4 — Move resource loading off the render thread

1. Introduce a runtime-owned task/result service whose worker work never touches
   the item tree and whose completion is delivered on the runtime owner thread.
2. Split image I/O, decode and GPU upload. Add status, progress, error and
   cancellation semantics compatible with item destruction and source changes.
3. Add a bounded decoded-image cache with explicit keys and memory accounting;
   keep per-device GPU resources in the existing device-identity caches.
4. Apply the same service to expensive font discovery or asset preparation only
   after image lifetime and shutdown behavior are proven.

Exit criterion: a slow or failed image load cannot block a frame, publish into a
destroyed runtime or retain resources after plugin unload.

## Phase 5 — Finish the ordinary application surface

1. Add text validators, input masks and validation/error presentation shared by
   `text_input`, `text_field` and `text_area`.
2. Add `button_group`, then remove the provisional string radio group API.
3. Introduce the `container` base and migrate `tab_bar`; define ownership for
   replaceable subcontrols before exposing them publicly.
4. Popup `close_policy`, standard dialog buttons and `dialog_button_box` are
   implemented. Finish requested versus active focus and the remaining
   button-box Container contract.
5. `grid_layout` and attached scroll indicators are implemented. Finish the
   common `list_view` navigation/current-item surface and the highest-use
   ordinary control gaps recorded in the coverage inventory.

Exit criterion: common desktop and embedded forms can be built without private
helpers or provisional public APIs.

## Phase 6 — Extend native animation composition

1. Common native `animation` playback, owned groups, runtime clock, cancellation
   and natural completion are implemented. Extend direction/pause/current-time
   semantics only when needed, without replacing the ownership contract.
2. Sequential/parallel groups and typed immediate PropertyAction are implemented.
   Pause steps and interpolated color animations remain future extensions.
   Scale/opacity deliberately use number_animation, not separate render-thread
   Animator types.
3. Current state-dependent UI values deliberately use explicit bindings, not
   a State/PropertyChanges interpreter. Automatic change restoration, anchor
   rollback and state-matching transitions are not planned as a requirement of
   this delivery. Document where the native idiom differs instead of claiming
   full QML state semantics.
4. Native typed numeric Popup/ListView transitions already exist, but do not
   provide state matching. The common animation-group lifecycle now exists;
   extend that foundation to positioners, stack navigation and controls after the general
   ownership model is covered by destruction and reentrancy tests.

Exit criterion: native animation composition can be interrupted safely without
leaking registrations; state-dependent values stay declarative through bindings.

## Phase 7 — Broaden input and platform integration

1. Replace the single active pointer sequence with per-device/per-ID routing,
   independent grabs and multi-point gesture arbitration.
2. Add velocity tracking and transform-correct flick physics, then multi-point
   handler filters.
3. Attached Drag/DropArea and incoming SDL external drops exist. Expand the
   neutral data/action API beyond string MIME payloads and address outgoing
   platform drags (which SDL cannot initiate).
4. Expand suspend/resume, multi-monitor DPR and context-recovery tests on Linux,
   Windows, macOS and WebAssembly.

Exit criterion: touch-oriented interfaces and native data transfer work without
special cases in controls or host adapters.

## Deferred until driven by a concrete consumer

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

1. CI plus sanitizer configurations.
2. Explicit shared-library export annotations and an ABI audit.
3. `read_only_property<T>` with migrations of existing derived properties.
4. Requested versus active focus, followed by Tab/Shift+Tab traversal.

This tranche has the largest leverage: it protects all later work, removes
several documented API blockers and enables accessibility and control cleanup
without another compatibility-breaking migration.
