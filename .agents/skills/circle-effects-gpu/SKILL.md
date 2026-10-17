---
name: circle-effects-gpu
description: Reference for Circle's visual effects, layer/source capture, Skia Ganesh/OpenGL/WebGL versus raster backends, GPU resource lifetime, DPR/recovery, snapshots and application/window render-loop modes. Use this skill for effects, `item.layer`, `shader_effect_source`, GPU/raster differences, `src/private/gfx.*`, `window::snapshot()`, `CIRCLE_RENDERER`, hardware diagnostics or browser/native frame scheduling. For embedding Circle in a foreign loop or borrowed context, also use `circle-external-hosting`.
---

# Circle effects and GPU rendering

Use the project documentation as the source of truth. Read the linked sections
relevant to the task before changing this subsystem; do not duplicate their
architecture or API descriptions in this skill.

- [Layer/effect/shader API and examples](../../../docs/user-guide.md#layers-effects-and-shaders).
- [Rendering hooks and transforms](../../../docs/architecture.md#rendering-hooks-and-transforms).
- [Capture and effect caching](../../../docs/architecture.md#layers-and-effect-caches).
- [Backends, lifetime, DPR and recovery](../../../docs/architecture.md#backends-devices-and-dpr).
- [Runtime and frame scheduling](../../../docs/architecture.md#runtime-and-scheduling).
- [Borrowed-context integration](../../../docs/external-framework-integration.md).

- [CI, sanitizer presets and software-GL validation limits](../../../docs/architecture.md#continuous-integration).

- [Public export annotations, ABI allowlist and internal-test linkage](../../../docs/architecture.md#shared-library-exports).

- [Performance workloads, reproduction and timing budgets](../../../benchmarks/README.md).

- [Read-only state, private writers and notification/binding contracts](../../../docs/user-guide.md#read-only-observable-state).

- [Font cache shutdown, sanitizer limitations and headless discovery](../../../docs/architecture.md#font-cache-shutdown-and-sanitizer-coverage).

- [Current foundation verification and remaining platform checks](../../../docs/roadmap.md#current-foundation-verification).
