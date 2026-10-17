# Performance baselines

Build the optional native Release harness and run the headless cases:

```sh
cmake --preset perf
cmake --build build/perf --target circle-performance
python3 scripts/run_benchmarks.py build/perf/benchmarks/circle-performance --output build/perf/performance.json
```

Add `--check` to fail when a p95 exceeds `benchmarks/budgets.json`. Enforcement
requires a Release build. CI collects the report as a `performance` artifact;
it does not enforce absolute timing budgets on variable hosted runners.

Each result is milliseconds per operation: two untimed warmups followed by 21
batched measurements. Median is sample 11 and p95 is sample 20 after sorting.
Setup, font discovery, PNG encoding and initial rendering are outside timing.
Cases fail if fixture creation, decoding, edit/undo or rendering fails.
The effect fixture checks nonzero alpha outside the source before timing, so
an empty effect cannot silently become the reported baseline.

| Case | Operation |
| --- | --- |
| `hit_test_1024_leaves` | An unsuccessful transformed hit-test across 32 branches with 32 plain leaves each. |
| `row_layout_256` | Toggle container width, negotiate 256 fill-width children and drain polish. |
| `text_layout_64k` | Full layout of a 64 KiB ASCII document of one repeated paragraph at 480 logical pixels with word wrapping; repeats hit the shaping cache. |
| `text_layout_64k_unique` | The same with distinct paragraphs, which outnumber the shaping cache, so HarfBuzz shaping runs for every paragraph. |
| `text_edit_1m_insert_undo` | Insert near the end of a 1 MiB ASCII document and undo; maintain a fixed document size. |
| `png_decode_256` | Create a PNG codec and decode a pre-encoded solid 256×256 image into a reused buffer. No disk I/O or GPU upload. |
| `raster_layer_effect_256` | Change a 128×128 source color, recapture its layer and render blur plus shadow into a transparent 256×256 raster frame. |

The workloads intentionally isolate these paths. They do not establish complex
script shaping speed, complex-image throughput, cold loading, memory budgets or GPU
frame/presentation performance. The existing GPU integration benchmark remains
separate. Compare runs with the same build mode, compiler, font environment,
CPU power settings and workload; treat budget overruns as investigation signals.

Initial reference: native Linux x86_64, AMD Ryzen 5 8600G, GCC 14.3.0, Release
without LTO, DPR 1. These are one local run, not portable hardware guarantees.
They predate HarfBuzz shaping; with shaping (same machine, GCC 13.3.0) the text
cases measured 3.93 ms (repeated) and 10.74 ms (unique) median, and editing
2.30 ms.

| Case | Median ms | p95 ms | Investigation budget ms |
| --- | ---: | ---: | ---: |
| `hit_test_1024_leaves` | 0.034 | 0.036 | 0.500 |
| `row_layout_256` | 0.396 | 0.410 | 2.000 |
| `text_layout_64k` | 1.403 | 1.432 | 10.000 |
| `text_layout_64k_unique` | — | — | 30.000 |
| `text_edit_1m_insert_undo` | 1.984 | 2.002 | 10.000 |
| `png_decode_256` | 0.128 | 0.129 | 1.000 |
| `raster_layer_effect_256` | 5.058 | 5.092 | 10.000 |
