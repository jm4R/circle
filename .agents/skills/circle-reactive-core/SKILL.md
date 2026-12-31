---
name: circle-reactive-core
description: Reference for Circle's property<T>, readonly_property<T>, ptr<T>/tracking_ptr<T>, signals, BIND/BIND_EQ, numeric, typed and grouped animations, PropertyAction, Behavior of any type and timers. Use whenever writing or reviewing reactive properties, bindings, ownership, signals or animation playback in this repository.
---

# Circle reactive core

Use the project documentation as the source of truth. Read the linked sections
relevant to the task before changing this subsystem; do not duplicate their
architecture or API descriptions in this skill.

- [Properties, bindings and signal lifetimes](../../../docs/user-guide.md#properties-bindings-and-signals).
- [Animation groups, actions, Behavior and timers](../../../docs/user-guide.md#timing-and-animation).
- [Property notification and interception internals](../../../docs/architecture.md#reactive-core).
- [Playback and publication ownership](../../../docs/architecture.md#animation-behavior-and-transitions).
- [Pointer ownership and lifetime](../../../docs/architecture.md#object-ownership-and-tree-lifecycle).

- [Lifetime stress coverage and reproduction](../../../docs/architecture.md#lifetime-stress-coverage).

- [Public export annotations, ABI allowlist and internal-test linkage](../../../docs/architecture.md#shared-library-exports).

- [Performance workloads, reproduction and timing budgets](../../../benchmarks/README.md).

- [Read-only state, private writers and notification/binding contracts](../../../docs/user-guide.md#read-only-observable-state).

- [Font cache shutdown, sanitizer limitations and headless discovery](../../../docs/architecture.md#font-cache-shutdown-and-sanitizer-coverage).

- [Binding cycles (converging ones settle; others are reported without `NDEBUG`)](../../../docs/architecture.md#notification-and-binding-protocol)
  and the [Timer running-as-control contract](../../../docs/user-guide.md#timing-and-animation).
