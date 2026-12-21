# Shared tracking state experiment

Use Circle and reactive-cpp on `codex/shared-tracking-state` together.
The local reactive-cpp commit is `fe13b72`. The default CPM revision predates
`owner_equal()`. With the two repositories checked out next to each other,
configure a separate build directory from Circle's root.

```sh
cmake --preset debug -B build/shared-debug -DCPM_reactive-cpp_SOURCE:PATH="$PWD/../reactive-cpp"
cmake --build build/shared-debug
CIRCLE_RENDERER=raster SDL_VIDEO_DRIVER=dummy ctest --test-dir build/shared-debug --output-on-failure

cmake --preset perf -B build/shared-perf -DCPM_reactive-cpp_SOURCE:PATH="$PWD/../reactive-cpp"
cmake --build build/shared-perf --target circle-performance
python3 scripts/run_benchmarks.py build/shared-perf/benchmarks/circle-performance --output build/shared-perf/results.json
```

## Semantics

The first observer allocates a shared state with `std::make_shared`. Each
handle keeps its adjusted address and shares the state. The state does not
own the object. Copies and moves no longer subscribe to a signal. Creating
the first handle from a `ptr` can throw on allocation failure, so this
conversion has lost its previous `noexcept` guarantee.

`ptr<T>`, `trackable<T>` and `tracking_ptr<T>` expose
`const signal<>& before_destroyed() const noexcept`. Subscribe through a
live handle with `connect()` or `+=`. Manual emission no longer compiles.
Use the returned connection to disconnect your own callback. Avoid
`disconnect_all()` and `signal_blocker` on this signal. Both still compile
and can interfere with binding cleanup or tree notifications.

All handles expire and dependent bindings detach before the first public
`before_destroyed()` callback. This prevents a callback that changes another
binding input from evaluating the binding with an expired argument. Failed
construction still skips public callbacks.

Two expired handles compare equal to null. Use `owner_equal()` when the
identity of the expired object matters. Container and ButtonGroup use it
to remove the correct entry even during nested destruction. The scene
uses it to find a removed subtree through an expired parent link, including
when a surviving descendant has focus.

A property holding a tracking pointer checks the address and lifetime on
assignment. Expiration alone emits no change signal. Container and ButtonGroup
explicitly clear their selection when the last selected item disappears.
Replacing the expired handle with an empty one publishes one change so
bindings on `current_item` and `checked_button` can recompute.

A binding that takes a tracked object directly stops evaluating as soon as
the handle expires, including during another binding's invalidation callback.
Creating a binding on a dying owner produces an expired provider. Assigning
it leaves the destination unbound and preserves the last value.

## Measurements

Linux x86-64, GCC 13.3, Release. Measurements include the same local ListView
and Repeater changes in all three builds. The starting point was Circle
`bc6cfa5` with reactive-cpp `5e5908d`. The second build used Circle
`daf80ea` with reactive-cpp `69605af`. The third used Circle `0398c9f` and
reactive-cpp `4f7e6be` before the binding and notification fixes.
Each cell gives the median of three runs of
the [Circle harness](../benchmarks/README.md) in milliseconds per operation,
with the median and p95 reported separately. Runs rotated through the three
builds on the same logical CPU.

| Case | Initial | Layout and signal fixes | Shared state |
| --- | ---: | ---: | ---: |
| `hit_test_1024_leaves` | 0.0380 / 0.0396 | 0.0375 / 0.0428 | 0.0322 / 0.0355 |
| `row_layout_256` | 0.1829 / 0.1901 | 0.1781 / 0.1861 | 0.1739 / 0.1792 |
| `text_layout_64k` | 4.0162 / 4.1942 | 3.9884 / 4.1527 | 3.9115 / 4.0269 |
| `text_layout_64k_unique` | 10.9355 / 11.5568 | 11.1616 / 11.6396 | 10.8881 / 11.7228 |
| `text_edit_1m_insert_undo` | 3.8974 / 4.0677 | 4.3658 / 4.8383 | 3.9201 / 4.1003 |
| `png_decode_256` | 0.1260 / 0.1309 | 0.1283 / 0.1327 | 0.1286 / 0.1444 |
| `raster_layer_effect_256` | 5.0423 / 5.0893 | 5.0698 / 5.1400 | 5.0559 / 5.1781 |

The shared state reduced the row layout median by 2.3% relative to the
second build. All nine runs stayed within the investigation budgets.
Three runs on one machine cannot establish that small differences are
repeatable. The text edit results in particular vary across builds.

In a separate single-threaded microbenchmark with 64 handles to one object,
copying and dropping a handle took 26.51 ns after the lookup fix and 4.52 ns
with shared state. This measures a warmed state, excluding first allocation.
The handle shrank from 40 to 24 bytes, while the lifetime signal grew from
16 to 40 bytes. A standalone `trackable<int>` grew from 24 to 48 bytes.
The owning `ptr<int>` stayed at 24 bytes, with the larger signal stored
alongside its object. Measure peak memory and creation/destruction of typical
trees before adopting this design.
