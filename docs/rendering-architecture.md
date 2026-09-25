# Rendering & Animation Architecture

## Overview

Circle uses an event-driven architecture with two rendering modes: **reactive**
(default) and **continuous**. On native platforms a clean reactive loop blocks
and consumes 0% CPU. Under Emscripten the browser still invokes the application
callback once per animation frame, but a clean reactive frame does no drawing.
Animation timing is decoupled from the render pipeline via a replaceable
`animation_driver` singleton.

```
Native `application::exec()`
  │
  ├─ reactive: SDL_WaitEvent ──▶ render dirty windows
  │
  └─ continuous: poll events ──▶ before_frame() ──▶ redraw every window

Browser RAF
  │
  └─ process_frame(false) ──▶ poll SDL events
                                  │
                    ┌─────────────┴─────────────┐
                    ▼                           ▼
              reactive: draw dirty       continuous: before_frame
              window if needed           + redraw the sole window
```

## Event Loop

The per-frame work lives in `application::process_frame(bool wait_for_event)`.
`application::exec()` chooses how that work is scheduled. On native platforms
it owns a blocking loop with one of two modes, depending on whether any
subsystem has requested continuous rendering.

### Reactive mode (`continuous_render_ == 0`)

Default mode. The loop blocks on `SDL_WaitEvent` until an event arrives (timer, input, window
expose, etc.). After waking up, it drains all remaining queued events via `SDL_PollEvent`,
then renders every dirty window exactly once.

```
WaitEvent(ev)                 // blocks — 0% CPU when idle
handle_event(ev)              // may set dirty_ = true on windows
while (PollEvent(ev))         // drain remaining queued events
    handle_event(ev)          // coalesces multiple changes
for (w : windows)
    w->render_if_dirty()      // renders only if dirty_ == true
```

**Event coalescing**: if multiple timers fire within the same period (e.g. during a render),
their events queue up and are all processed before a single render. This is equivalent to
Qt's `QEvent::UpdateRequest` coalescing.

### Continuous mode (`continuous_render_ > 0`)

Active when at least one subsystem (e.g. vsync animation driver) has called
`request_continuous_render()`. The loop never blocks — it polls events, emits
`before_frame`, then redraws every window. The animation driver measures its
own elapsed delta. GPU buffer
swap (or raster `SDL_RenderPresent`) with vsync enabled provides natural frame
pacing on native platforms.

```
while (PollEvent(ev))         // non-blocking drain
    handle_event(ev)          // skip render events to avoid redundancy
before_frame()                // animation driver measures delta and ticks
for (w : windows)
    w->redraw()               // GPU swap / SDL_RenderPresent may block on vsync
```

**Reference counting**: `request_continuous_render()` increments a counter,
`release_continuous_render()` decrements it. The loop switches to continuous mode when the
counter goes from 0 → 1, and back to reactive when it returns to 0.

### Emscripten scheduler

Under Emscripten, `exec()` registers `process_frame(false)` with
`emscripten_set_main_loop_arg()` and does not return. The browser owns
scheduling:

- every RAF callback polls SDL events;
- reactive mode renders only if the window is dirty;
- continuous mode emits `before_frame` and redraws the window every callback;
- changing the logical `vsync` property does not replace RAF scheduling;
- `quit()` cancels the browser loop, stops timers, and schedules a forced
  runtime exit.

The browser backend permits one SDL presentation window per page. This
scheduler is an internal compatibility adapter, not yet a public host-driven
rendering API.

## Rendering Pipeline

### Dirty flag

Each `window` has a `dirty_` flag. When a property changes (e.g. `item.x = 10`), the item
calls `window::request_update()` which sets `dirty_ = true`. No event is posted — the event
loop handles rendering after processing all pending events.

```
property change → item::redraw() → window::request_update() → dirty_ = true
```

### Window rendering

`window::render_if_dirty()` (private, called by `application::exec()`) checks `dirty_` and
calls `redraw()` if set:

```
render_if_dirty()
    if (!dirty_) return
    redraw()
        clear background
        content_item->render(ctx)       // recursive scene graph traversal
        gfx::flush(ctx)                 // GPU swap / raster SDL_RenderPresent
        dirty_ = false
        frame_rendered()                // signal for FPS counters, etc.
```

### Offscreen layers and effects

`item.layer` and `shader_effect_source` use a shared capture implementation.
Content revisions invalidate cached source snapshots; presentation-only
changes reuse the local capture while invalidating ancestor captures.
`multi_effect` consumes existing texture providers when possible and caches
its composed output separately from the source. Idle, nonrecursive effects
do not request continuous rendering. Live recursive sources currently use a
16 ms timer to advance feedback in the reactive event loop.

Capture surfaces and composition use Ganesh GPU targets when available, with
raster as an explicit/headless fallback. Window framebuffers and offscreen
surfaces honor the context's device pixel ratio. See [GPU Rendering](gpu-rendering.md)
for backend selection, resources, recovery, and hardware verification, and
[Layers and MultiEffect](effects.md) for API and Qt implementation references.

### SDL_EVENT_WINDOW_EXPOSED

When the OS requests a repaint (e.g. after uncover), `handle_event` calls `redraw()` directly,
bypassing the dirty check. This ensures the window is always visually correct.

## Animation System

### animation_driver

Global singleton that manages all active `number_animation` instances. Two built-in
implementations are provided:

```
animation_driver (abstract)
├── timer_driver     ← make_timer_driver()   (default)
└── vsync_driver     ← make_vsync_driver()   (optional)
```

**Public API:**

```cpp
class animation_driver
{
public:
    static animation_driver& instance();
    static void install(std::unique_ptr<animation_driver> driver);
    bool running() const;

protected:
    virtual void started() = 0;   // first animation registered
    virtual void stopped() = 0;   // last animation finished
    void advance(int delta_ms);   // tick all animations
};
```

**Lifecycle:**

```
number_animation::start()
    → animation_driver::instance().add(this)
    → if first animation: driver->started()

number_animation::stop()
    → animation_driver::instance().remove(this)

animation_driver::advance(delta)
    → for each animation: animation->advance(delta)
    → remove finished animations
    → if last removed: driver->stopped()
```

### timer_driver (default)

Uses a 16ms `circle::timer` (≈62 Hz), equivalent to Qt's `QUnifiedTimer`. The timer starts
on `started()` and stops on `stopped()`, consuming 0 resources when no animations are active.

```
started()  → start 16ms repeating SDL timer
stopped()  → stop timer
tick()     → compute delta from steady_clock → advance(delta)
```

**Characteristics:**
- Works with reactive event loop (no mode switch)
- Animation precision depends on SDL timer + event loop latency
- Effective FPS may be lower than 62 due to event coalescing (≈49–62 fps)
- Suitable for simple UI animations where frame-perfect timing is not critical

### vsync_driver

Synchronizes animation ticks with the application's frame scheduler. On native
platforms, GPU buffer swap or raster `SDL_RenderPresent` blocking normally
provides display pacing. Under Emscripten, browser RAF provides pacing instead.
The driver handles logical vsync state, continuous rendering, and animation
ticking as a single concern.

```
started()  → app->set_vsync(true) + app->request_continuous_render()
stopped()  → app->release_continuous_render() + app->set_vsync(false)
tick       → connected to app->before_frame() signal; computes elapsed delta
```

**Characteristics:**
- Activates continuous mode and logical vsync automatically — single line to
  enable
- FPS normally matches display refresh rate (e.g. 120 Hz, 60 Hz)
- Zero event coalescing — tick and render happen in the same iteration
- When animations finish, automatically returns to reactive mode; native
  platforms block at 0% idle CPU, while the Emscripten callback remains
  RAF-driven without drawing clean frames

### Usage

```cpp
// Default: timer-based (like Qt Widgets) — nothing to configure
anim->start();

// Vsync: one line switches globally (like Qt Quick / Flutter)
animation_driver::install(make_vsync_driver());
anim->start();
```

### number_animation

Interpolates a `property<unit>` from one value to another over a given duration using an
easing curve. The animation does not know or care which driver is active.

```cpp
class number_animation : public object
{
public:
    property<unit>         from;
    property<unit>         to;
    property<int>          duration{250};          // ms
    property<easing_curve> easing{easing::linear};
    property<int>          loops{1};               // -1 = infinite
    property<bool>         running;                // read-only

    signal<> finished;

    void start();
    void stop();
};
```

**advance(delta_ms):**

```
elapsed_ += delta_ms
t = clamp(elapsed / duration, 0, 1)
eased_t = easing(t)
*target = from + eased_t * (to - from)
if (elapsed >= duration)
    if (more loops) elapsed = 0
    else            running = false; finished()
```

## Comparison with Qt and Flutter

| Aspect                  | Circle                | Qt Quick            | Flutter              |
|-------------------------|-----------------------|---------------------|----------------------|
| Idle CPU                | Native: 0%; web: RAF callback, no draw | 0% (WaitEvent) | 0% (no frame cb) |
| Event coalescing        | drain + render once   | UpdateRequest merge  | markNeedsPaint       |
| Default anim timing     | 16ms timer            | 16ms timer          | platform vsync       |
| Vsync anim timing       | vsync_driver          | QSGRenderLoop       | always-on            |
| Driver scope            | global singleton      | global singleton    | global (Ticker)      |
| Driver switching        | `install()` at runtime | env var / code      | test bindings only   |
| Render trigger          | dirty flag per window | UpdateRequest event | markNeedsPaint       |
| Anim ↔ driver coupling  | none (friend only)    | none (QAnimation)   | none (Ticker)        |

## Key Signals

| Signal                           | Emitted when                              | Typical use                |
|----------------------------------|-------------------------------------------|----------------------------|
| `window::frame_rendered`         | After every `redraw()` completes          | FPS counter                |
| `application::before_frame`      | Each iteration in continuous mode          | vsync animation ticking    |

## File Map

| File                          | Responsibility                                    |
|-------------------------------|---------------------------------------------------|
| `include/circle/animation_driver.hpp` | Abstract driver + factory declarations      |
| `src/animation_driver.cpp`            | timer_driver, vsync_driver implementations  |
| `include/circle/number_animation.hpp` | Animation properties and interface          |
| `src/number_animation.cpp`            | start/stop/advance logic                    |
| `include/circle/application.hpp`      | Event loop, before_frame, continuous render |
| `src/application.cpp`                 | exec() with reactive/continuous modes       |
| `include/circle/window.hpp`           | dirty flag, vsync property, frame_rendered  |
| `src/window.cpp`                      | request_update, render_if_dirty, redraw     |
| `src/private/gfx.hpp`                | SDL wrappers: events, vsync, timers         |
| `src/private/gfx.cpp`                | SDL implementation                          |
