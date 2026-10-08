# Rendering and animation architecture

## Overview

Circle has one retained scene render path and three schedulers:

- native `application::exec()`, backed by SDL;
- browser RAF under Emscripten;
- any external framework loop driving `runtime` and `scene` directly.

Rendering is reactive by default. A clean scene does not draw. Timers,
animations, live sources or an explicit RAII request can demand paced continuous
ticks. Timing belongs to `runtime`; frame destination and presentation belong
to a `render_target` and its owner.

```
property mutation
    → item::redraw()
    → scene::request_update()
    → update_requested (coalesced)
    → scheduler calls scene::render_if_needed(target)
    → polish → acquire → clear → shared item/effect render → submit
    → target owner presents when applicable
```

## Runtime clock and scheduling contract

`runtime` is thread-affine and independent of SDL. It owns:

- the font database and shortcut registry;
- deterministic `timer` deadlines;
- the current `animation_driver`;
- balanced continuous-frame demand.

`runtime::advance(delta)` advances due timers and the default manual animation
driver. `runtime::state()` returns:

- `continuous_frames`: tick at the host/display cadence;
- `next_timer`: maximum duration a blocking loop may sleep.

`wake_requested` informs a sleeping scheduler that a deadline or continuous
state changed. `continuous_render_changed` is the transition notification.
`request_continuous_frames()` returns a move-only token whose destruction
releases its request.

A scheduler must advance and render on the runtime/scene construction thread.
Long elapsed durations are allowed; repeating timer backlog is coalesced rather
than replayed without bound. Pass the raw elapsed duration to
`runtime::advance()`; the runtime converts it to its millisecond clock and
preserves the sub-millisecond remainder between calls.

## Native application scheduler

`application` derives from `runtime` and adds SDL initialization ownership,
event polling and a non-owning window registry.

In reactive mode it:

1. waits for an SDL event or the next runtime timer deadline;
2. drains queued SDL events;
3. advances the runtime by real elapsed time;
4. calls `render_if_dirty()` on each window.

In continuous mode it polls events, advances the runtime, emits
`before_frame`, and forces every window to redraw. Native swap interval or SDL
raster presentation normally provides pacing.

The legacy `request_continuous_render()` and
`release_continuous_render()` methods store/remove runtime tokens. New
non-application code should keep the token returned by
`runtime::request_continuous_frames()`.

## Browser scheduler

Under Emscripten, `application::exec()` registers the same per-frame processing
with browser RAF and does not return:

- every RAF callback polls SDL;
- after polling, Circle restores RAF timing before advancing timers and
  animations because SDL raster initialization may temporarily select
  `setTimeout` scheduling;
- a clean reactive scene performs no draw;
- continuous demand advances and redraws on RAF;
- logical `window::vsync` does not replace the browser scheduler;
- `quit()` cancels the browser loop and exits asynchronously.

The browser backend currently permits one SDL presentation window/canvas. This
does not imply support for adopting a foreign WebGL context.

## External host scheduler

An embedding host constructs `runtime`, a `scene` (usually a small subclass
for cursor/IME services), and a concrete target. It connects scene/runtime wake
signals into its own scheduling primitive:

```cpp
bool frame_requested = true;

scene.update_requested.connect([&] { frame_requested = true; });
runtime.wake_requested.connect([&] { host.wake(); });
runtime.continuous_render_changed.connect(
    [&](bool active) { host.enable_frame_ticks(active); });

void tick(std::chrono::milliseconds elapsed)
{
    const auto state = runtime.advance(elapsed);
    frame_requested = frame_requested || state.continuous_frames;

    if (frame_requested)
    {
        frame_requested = false;
        if (scene.render_if_needed(target) == circle::render_result::rendered)
            host.present();
    }

    host.wait_until_event_or(runtime.state().next_timer);
}
```

For CPU embedding, `target` is `raster_target`. For direct GPU embedding it
is `external_opengl_target`; that target submits Circle work, while the host
owns buffer swap/presentation. See
[External framework integration](external-framework-integration.md).

## Scene dirty and frame contract

Every `scene` starts pending. `request_update()` emits
`update_requested` only on a clean-to-pending transition, so a burst of
property changes schedules one host frame.

`render_if_needed()` returns `up_to_date` for a clean scene.
`render()` forces an attempt. Both use this order:

1. reject recursive rendering with `busy`;
2. drain the scene-local polish queue;
3. clear the pending flag;
4. acquire the target frame;
5. apply background clear/preserve policy;
6. render the private root (content, then overlay);
7. submit/end the target;
8. emit `frame_rendered`.

Target acquisition failure restores pending state. A mutation made during
painting re-arms the scene for a later frame. An exception invokes
`abort_frame()`, restores pending state, and propagates.

`window::render_if_dirty()` and `redraw()` are thin scheduler-facing
facades over this scene algorithm and the internal SDL presentation target.

## Render targets and one drawing path

All targets supply a `gfx::context` to the same recursive
`item::render()`/`draw()` path:

- the private SDL target wraps window GPU/raster presentation;
- `raster_target` owns or borrows CPU RGBA8888 premultiplied memory;
- `texture_target` creates a Circle-owned GPU result;
- `external_opengl_target` wraps a host-owned native GL/GLES FBO.

Logical scene size is independent of physical target size. DPR is applied at
frame acquisition. Input, layout and IME rectangles remain logical.

`scene::snapshot()` and `window::snapshot()` render through these same
top-level targets. Snapshot rendering is observational: it polishes and draws
without consuming `update_pending()` or emitting `frame_rendered`, so a pending
presentation cannot be lost. CPU export is an explicit readback.

## Scene-local polish

`item::set_polish_needed()` enqueues an attached item only in its owning
scene. The queue stores tracking references and filters items moved to another
scene. The render pass drains children-first work, including polish scheduled
across siblings, with an iteration cap for cycles. Unattached trees retain
their flags and use explicit `polish_tree()` traversal.

This prevents rendering scene A from settling scene B and keeps deferred layout
work deterministic.

## Layers, source capture and effects

`item.layer` and `shader_effect_source` are item-local source captures, not
top-level render targets. They use `gfx::make_surface()` from the current frame
context, so intermediates are raster on a raster frame and use the exact owned
or borrowed Ganesh device on a GPU frame.

Content revisions invalidate captures. Presentation-only changes may reuse a
local source while invalidating ancestors. Effect and layer caches include
device identity; rendering on a replacement device cannot reuse incompatible
textures. Live recursive sources use runtime scheduling and can wake an
external host without SDL events.

## Animation drivers

`animation_driver` is runtime-owned. `animation_driver::instance()` resolves
the current thread's runtime rather than a process-global application.

| Driver | Tick source | Intended use |
| --- | --- | --- |
| `manual_animation_driver` | `runtime::advance(delta)` | default for all schedulers |
| `timer_driver` | runtime `timer` | optional fixed-period driver |
| `vsync_driver` | `application::before_frame` | optional native-window integration |

Starting the first animation changes runtime continuous demand to true; finishing
the last changes it back to false. Registrations are callback-safe: animations
can start, stop or be destroyed during a tick, and newly scheduled work begins
on the next tick.

`number_animation` interpolates a `property<unit>` using duration, easing and
loop count. `running` is writable; `start()` and `stop()` are convenience
methods.

## Presentation and expose events

Presentation belongs to the target owner:

- SDL GPU window target submits and swaps;
- SDL raster window target uploads and presents;
- raster/texture offscreen targets do not present;
- external GL target submits but never swaps the host drawable.

An SDL expose event forces `window::redraw()` even if the retained scene is
clean. An external framework should map its equivalent repaint/expose callback
to `scene::render()` or re-arm with `request_update()`.

## Key signals and files

| Signal | Meaning |
| --- | --- |
| `scene::update_requested` | first pending update since the last completed frame |
| `scene::frame_rendered` | non-snapshot target submission completed |
| `runtime::wake_requested` | host wait/deadline state changed |
| `runtime::continuous_render_changed` | paced-frame demand transition |
| `application::before_frame` | native application continuous iteration |

| File | Responsibility |
| --- | --- |
| `include/circle/runtime.hpp`, `src/runtime.cpp` | host clock, timers, fonts, shortcuts, demand |
| `include/circle/scene.hpp`, `src/scene.cpp` | dirty state, input and frame algorithm |
| `include/circle/render_target.hpp` | raster and Circle-owned texture targets |
| `include/circle/opengl.hpp`, `src/opengl.cpp` | borrowed GL device/FBO |
| `include/circle/animation_driver.hpp` | driver contract and manual driver |
| `src/application.cpp` | native SDL and browser schedulers |
| `src/window.cpp` | SDL scene host and presentation facade |
