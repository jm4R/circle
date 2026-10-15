# Native animation groups

`number_animation`, `sequential_animation` and `parallel_animation` implement
the common `animation` lifecycle: writable `running`, `loops` (default 1,
negative for infinite), `start()`, `stop()` and natural-completion `finished()`.
Stopping or destroying an animation does not emit finished. A numeric animation's
unset `from` is represented by NaN and reads the target's current value at start;
explicit `from = 0` is distinct from leaving it unset.
Assign NaN again to reset the start value to the target's current value on the
next run.

Groups own their children. Append an owning `ptr<animation>` or use the native
`add<T>(args...)` helper, which returns a non-owning tracking pointer. Inspect
children with `animations()` and destroy them with `clear()` while stopped.
The child list cannot change while running. Children may include nested groups;
ownership cycles and independently starting a grouped child are rejected.

```cpp
#include <circle/number_animation.hpp>
#include <circle/parallel_animation.hpp>
#include <circle/sequential_animation.hpp>

circle::sequential_animation sequence;
auto fade = sequence.add<circle::number_animation>(panel->opacity);
fade->from = 0;
fade->to = 1;
fade->duration = 150;

auto together = sequence.add<circle::parallel_animation>();
auto grow = together->add<circle::number_animation>(panel->scale);
grow->to = 1.2f;
grow->duration = 200;
auto move = together->add<circle::number_animation>(panel->x);
move->to = 100;
move->duration = 300;
sequence.start();
```

Keep the sequence and targets alive while playing. Construct the top-level group
with a current runtime, or pass an explicit runtime to its constructor. Only the
top-level group registers with the driver's clock; nested groups and leaves are
advanced by it, not independently ticked. A group can own children constructed
without a runtime, since they use the group's clock. Runtime/driver lifetime and
owner-thread requirements are the same as for existing numeric animations.

Sequential playback carries a tick's unused time into the next child. Parallel
playback supplies the same delta to each child and waits for the longest one.
Finite/infinite child and group loops are supported. Zero-time group iterations
are bounded to one repetition per tick to avoid spinning on an infinite action
sequence; an empty group finishes immediately. Setting loops=0 skips playback,
including for standalone and grouped numeric animations; completion is immediate
and the target is not assigned.

Destroying a target or stopping a child cancels its group on the next advancement;
group stop propagates to running descendants. Completion/sample callbacks may
stop/restart/destroy the group without leaving a registered driver tick. The
existing standalone NumberAnimation and Behavior registration-reuse/allocation
contracts are retained. Numeric durations at or below zero still use the existing
one-millisecond minimum; they are not an immediate arbitrary-value assignment.

This is a native subset, not QML document playback: no string-based target
lookup, paused/direction/current-time API, state-matched Transition selection,
or animator/render-thread split is introduced.

## Scale and opacity

Use `number_animation` on `item::scale` or `item::opacity`. Circle properties
are ordinary reactive numeric properties, so no separate ScaleAnimator or
OpacityAnimator is needed for the visual result. There is a deliberate semantic
difference from Qt's [Animator](https://doc.qt.io/qt-6/qml-qtquick-animator.html):
Qt animators can operate on scene-graph/render-thread state and update the QML
property at completion. Circle publishes intermediate property samples on the
runtime owner thread, so bindings observe every sample and a blocked owner
thread stops progress. Separate Qt-style render-thread animators are not
implemented, by design.

For automatic animation of property/binding changes rather than explicit
playback, use [Behavior](behavior.md). Behavior currently owns a number_animation,
not an animation group.

## PropertyAction

`property_action<T>` performs a typed assignment immediately when its step
starts, without a runtime tick. This matches the purpose of Qt's
[PropertyAction](https://doc.qt.io/qt-6/qml-qtquick-propertyaction.html), not a
numeric interpolation: strings, booleans, colors and other property value types
can be assigned. Its native `value` property and `set_target(property<T>&)`
replace QML's string-based property lookup.

```cpp
#include <circle/property_action.hpp>

auto show = sequence.add<circle::property_action<bool>>(panel->visible);
show->value = true;
```

Place it at the desired point in a sequential/parallel group, or call `start()`
standalone (no runtime required for a standalone action). `finished()` is
synchronous on successful assignment. Target moves are tracked and destruction
cancels the action. It assigns once per start; loops=0 skips assignment, while
repeating instantaneous actions should be expressed by the containing group's
loops. Assignment has ordinary property semantics: it replaces a binding and
does not implement state changes, binding restoration or a bypass for Behavior.
No target or an interrupted/destroyed action does not emit finished.
