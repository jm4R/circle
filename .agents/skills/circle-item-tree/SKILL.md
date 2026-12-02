---
name: circle-item-tree
description: Reference for Circle's `item` base class — the visual tree node every UI element derives from — covering tree and scene association, ownership, requested/active focus and focus scopes, scene-local deferred `polish()` work, invalidation, rendering, transforms, opacity and hit-testing. Use this skill whenever you subclass `item`, add or move children, implement `draw()`/`render_content()`, schedule polish, depend on `item::scene()`/`window()`, touch `focus`/`active_focus`/`focus_scope`, or debug stale geometry or repaint behavior.
---

# Circle item tree

Use the project documentation as the source of truth. Read the linked sections
relevant to the task before changing this subsystem; do not duplicate their
architecture or API descriptions in this skill.

- [Public ownership and tree usage](../../../docs/user-guide.md#ownership-and-the-visual-tree).
- [Tree lifecycle and scene association](../../../docs/architecture.md#object-ownership-and-tree-lifecycle).
- [Focus scopes, requested versus active focus and adoption](../../../docs/architecture.md#scene-association-and-focus);
  public usage in [keyboard focus](../../../docs/user-guide.md#keyboard-focus).
- [Scene-local polish](../../../docs/architecture.md#deferred-polish-and-layout).
- [Rendering, transforms and hit-testing](../../../docs/architecture.md#rendering-hooks-and-transforms).

- [Lifetime stress coverage and reproduction](../../../docs/architecture.md#lifetime-stress-coverage).

- [Public export annotations, ABI allowlist and internal-test linkage](../../../docs/architecture.md#shared-library-exports).

- [Performance workloads, reproduction and timing budgets](../../../benchmarks/README.md).

- [Read-only state, private writers and notification/binding contracts](../../../docs/user-guide.md#read-only-observable-state).
