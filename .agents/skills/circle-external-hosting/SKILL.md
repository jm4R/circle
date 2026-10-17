---
name: circle-external-hosting
description: Reference for embedding Circle in an external framework that owns the window, event loop, CPU framebuffer or native OpenGL/OpenGL ES context. Use this skill whenever you build or review a Qt/Godot/custom-engine adapter, use `embedded_view`, drive `runtime` and `scene` without `application::exec()`, translate host events, implement cursor/IME/clipboard services, use `raster_target` or `external_opengl_target`, or handle external resize, context loss and shutdown. Do not use it for an ordinary Circle-owned `application` and `window` unless their host boundary is being changed.
---

# Circle external hosting

Use the project documentation as the source of truth. Read the linked sections
relevant to the task before changing this subsystem; do not duplicate their
architecture or API descriptions in this skill.

- [Public integration guide, lifecycle, input and shutdown](../../../docs/external-framework-integration.md).
- [Subsystem ownership boundaries](../../../docs/architecture.md#subsystem-boundaries).
- [Runtime isolation and host scheduling](../../../docs/architecture.md#runtime-and-scheduling).
- [Scene dirty/frame algorithm](../../../docs/architecture.md#scene-frame-algorithm).
- [Borrowed GPU device internals](../../../docs/architecture.md#borrowed-devices).

- [Lifetime stress coverage and reproduction](../../../docs/architecture.md#lifetime-stress-coverage).

- [Public export annotations, ABI allowlist and internal-test linkage](../../../docs/architecture.md#shared-library-exports).

- [Font cache shutdown, sanitizer limitations and headless discovery](../../../docs/architecture.md#font-cache-shutdown-and-sanitizer-coverage).

- [Current foundation verification and remaining platform checks](../../../docs/roadmap.md#current-foundation-verification).
