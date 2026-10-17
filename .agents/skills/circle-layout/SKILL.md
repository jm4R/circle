---
name: circle-layout
description: Reference for Circle's anchors, positioners, size-negotiating row_layout/column_layout/grid_layout with attached item::layout() hints, and repeater<T>. Use whenever you position, anchor, align, stretch, space or arrange items, write a positioner/layout, debug derived geometry, or use a repeater/list model in a container.
---

# Circle layout

Use the project documentation as the source of truth. Read the linked sections
relevant to the task before changing this subsystem; do not duplicate their
architecture or API descriptions in this skill.

- [Anchors, positioners and layout hints](../../../docs/user-guide.md#item-geometry-and-layout).
- [Polish and layout implementation contracts](../../../docs/architecture.md#deferred-polish-and-layout).
- [Models and delegate lifecycle](../../../docs/architecture.md#models-and-delegate-lifecycle).

- [Performance workloads, reproduction and timing budgets](../../../benchmarks/README.md).

- [Read-only state, private writers and notification/binding contracts](../../../docs/user-guide.md#read-only-observable-state).

- [Anchor validation and the diagnostics handler](../../../docs/architecture.md#anchors-and-positioners);
  tests capture messages with `set_diagnostic_handler()`.
