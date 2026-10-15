# Behavior

Behavior animates changes of a property<unit>, including binding updates.
It intercepts requested values before publication. Each animation sample is
published without removing the source binding.

## Usage

Include circle/behavior.hpp. Construct with a current runtime (or an animator
explicitly associated with one) before starting playback. A runtime is sufficient;
an SDL application/window is not required.

```cpp
auto rectangle_obj = root->add<rectangle>();
rectangle_obj->width = 100;

auto animation = make_ptr<number_animation>();
animation->duration = 250;
animation->easing = easing::linear;

auto& behavior = rectangle_obj->behavior_on(
    rectangle_obj->width, std::move(animation));

rectangle_obj->width = 300;
behavior.enabled = false; // settle at the last requested target
```

The returned reference belongs to the receiver of behavior_on; do not retain
it after that object is destroyed. Behavior is not an item or visual child.
Only one controller may be attached to a property. A null animator or one that
is running or already has a target is rejected with std::logic_error.

The supplied animator is owned by Behavior. Its identity, configuration and
existing signal connections are retained; no configuration fields are copied.
number_animation is noncopyable and nonmovable through its object base, so
ptr transfers ownership without relocating the object. A by-value configuration
snapshot is deliberately not part of this API.

This first implementation supports property<unit> and number_animation.
The common `animation` base and sequential/parallel groups now exist, but
Behavior still intentionally accepts an owned `number_animation`, not arbitrary
groups or actions. This preserves the supplied animator's identity and its
retargeting/output contract. See [animation groups](animations.md) for explicit
ordered/parallel playback and [native patterns](qml-native-patterns.md) for
state-dependent binding changes and temporary translations.

Configure the owned animator through behavior.animation(). Behavior controls
from, to, running and its output. Do not manually start/stop/rebind that animator
or set from/to while attached. duration, easing and loops remain configurable.
Standalone number_animation(target) and default construction plus set_target()
continue to work; a standalone animator can also be a local stack object.

## State and transitions

- Attachment keeps the current value and any existing binding. Initialize
  properties before attaching, or temporarily disable Behavior.
- New requests restart from the current published value, using the same
  animator and registration. An active restart keeps running=true and does not
  stop/start the driver. A repeated target does not restart the current run.
- A different target equal to the current sample cancels the old run.
- enabled=false or duration<=0 publishes new goals immediately.
- Disabling during a run settles at the latest goal.
- running() and target_value() expose read-only properties.
- loops is preserved, including infinite loops. Retargeting restarts loop count.
  Within a run duration/easing/loops are read on each tick, as in the existing
  animator; Behavior's duration<=0 bypass applies when receiving a new request.
- detach() settles at the last goal and removes interception without breaking
  a binding. The detached Behavior remains stored by its owner until teardown.
- Ordinary assignment breaks the source binding, but keeps Behavior.
- Replacement of a binding keeps Behavior and animates the new binding result.
- Source invalidation / property.detach() removes the source, but an existing
  animation may finish at its last goal.
- Property destruction or move-assignment replacing a controlled destination
  revokes the old registration and stops its animation.
- Move construction transfers the registration; copying copies only the visible
  value. No special atomic multi-animation start is promised for transaction.
- Destruction cancels without publishing a final geometry value or finished.
  The target can die before the object storing Behavior (derived fields are
  destroyed before base-class storage), so publication uses a revocable handle.

A change requested by a callback of an animation sample is a new request.
Old runs are invalidated on restart; they cannot overwrite the new run or emit
a stale finished after that callback. Animations registered during a driver's
tick receive their first sample on the following tick.

## Dependency and reproducible local build

The implementation spans Circle and reactive-cpp. The dependency changes are in
the isolated sibling worktree ../reactive-cpp-behavior, based on commit
5af5a338629e07ec16fed71e125cd243cbd86496. They are uncommitted local changes.
The original ../reactive-cpp working tree has unrelated user modifications;
these were preserved and are not required for Behavior.

Configure Circle with the CPM source override:

```sh
cmake -S . -B build/codex-debug \
  -DCPM_reactive-cpp_SOURCE=/absolute/path/to/reactive-cpp-behavior
cmake --build build/codex-debug -j2
SDL_VIDEODRIVER=dummy build/codex-debug/test/circle-test
./build/codex-debug/examples/experiments/circle-experiments  # open the Behaviors tab
```

Use the existing Skia configuration, or supply skia_DIR for a new build.
If the build already sets FETCHCONTENT_SOURCE_DIR_REACTIVE-CPP, update that
override to the same source directory as well; it takes precedence over CPM.
A clean checkout needs BOTH sets of changes. Until the reactive-cpp changes
are published and Circle's dependency updated, using remote develop alone
does not provide the required property::intercept API.

To test the dependency separately:

```sh
cmake -S ../reactive-cpp-behavior -B ../reactive-cpp-behavior/build/debug \
  -DCMAKE_BUILD_TYPE=Debug
cmake --build ../reactive-cpp-behavior/build/debug -j2
../reactive-cpp-behavior/build/debug/test/circle-reactive-test
```

## Internal implementation

property<T>::intercept accepts a void(change_request<T>&) callback.
request.value() exposes the requested value; request.defer() postpones the write.
By default the original value commits in the original notification phase.
request.deferred() reports that decision. The noncopyable request and its value
reference are valid only during the callback; copy the target for asynchronous use.
There is one controller, not a multicast signal. Empty callbacks are rejected.

```cpp
auto channel = target.intercept([](circle::change_request<float>& request) {
    if (should_animate(request.value())) {
        // Save the goal and schedule animation using the publication channel.
        request.defer();
    }
});
```

The callback is invoked in place, without copying std::function per request.
Revocation during a callback marks the registration inactive immediately but
defers destruction of that callback until all nested invocations have unwound,
including exception unwinding. A shared local registration protects that
unwinding; no per-request allocation is needed, including weak_ptr captures.
The returned interceptor_handle<T> provides current(), publish(), valid() and
reset(). It is a standalone public type in property.hpp, alongside
change_request<T> and property<T>. Its internal registration state lives in
detail::interceptor_state<T>. Copies share one revocable registration; destruction of a handle alone
does not revoke it. Behavior explicitly resets its registration on teardown.
publish() bypasses interception and preserves the source provider.

property::assign returns whether a value was published synchronously; receiving
a deferred goal returns false. Nested requests supersede outer pending requests.
Publication uses stack-only guards linked through publication_guards_, one
private pointer in the property.
Destruction or movement invalidates pending guards; nested writes and exception
unwinding do not allocate. The previously unused provider_observer member was
removed to make room for that pointer and the optional interception shared_ptr.
On the tested 64-bit ABI, property<float> is again 112 bytes (not 144), matching
the pre-Behavior layout; signal remains 16 bytes. Scalar construction and ordinary
writes allocate nothing, including writes with existing signal connections.
Interception allocates only when explicitly installed. Allocations of the value
type, bindings and user callbacks are separate from this guarantee.

The standalone circle-reactive-memory-test executable checks the original size
budget and counts allocations without a test framework's bookkeeping. Run it
alongside circle-reactive-test in the dependency's test build directory.

value_changing is intentionally emitted AFTER storing the new value. It is the
first propagation phase: binding::get reads the new source value and updates
dependent properties. value_changed is the second, observer-notification phase.
Moving value_changing before the assignment would make bindings read the old
value and break the existing glitch tests. It is not a cancellable pre-write
event and cannot replace interception without redesigning binding evaluation.
KDBindings uses a pre-write valueAboutToChange signal, but its binding evaluation
model is different; see its [Property implementation](https://github.com/KDAB/KDBindings/blob/main/src/kdbindings/property.h).

signal keeps its callback container alive during emission and
disconnects remaining slots if the signal itself is destroyed.

The animation driver traverses a fixed initial range of registration records.
Removal is deferred until the outermost tick ends; each invocation retains only
its current record, so callback-driven vector growth is safe. An epoch marks
restarted/new registrations eligible for the next tick, including records
reused after stopping within a tick. No vector snapshot is allocated per frame.
number_animation retains its internal execution state across external callbacks
and checks owner/generation before continuing. Its output callback stays in that
state until an in-progress invocation returns, rather than being copied per
sample. These records protect unwinding without extending the owner's lifetime.

The first activation can allocate the tick record/callback and driver capacity.
Steady-state full ticks and active restarts allocate nothing internally; stopped
animators reuse their record on the next activation. User callbacks, bindings or
other work triggered by samples may of course allocate independently.
test/animation_memory_test.cpp checks full ticks (including the first tick and
completion), active restarts and reuse, and injects failures into each successive
Behavior construction allocation to verify registration rollback.

Behavior does not accept animation groups/actions or arbitrary-value
interpolators. Standalone native groups and typed PropertyAction are provided
separately in [animation composition](animations.md). State-selected transitions,
ColorAnimation and member-pointer Behavior overloads are not implemented.
