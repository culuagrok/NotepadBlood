# Windows editor benchmark · 26 December 2026

## Blood editor engine vs RichEdit (Phase 9 paired results)

Both backends live in the same 1,003,008-byte (979.50 KiB) single-file release executable (`0` bundled DLLs). We ran paired trials comparing the default RichEdit backend against `--engine` (Blood piece-tree buffer + DirectWrite/Direct2D viewport) on the same Windows machine, alternating which backend launched first in each round.

### Startup, first paint and memory

The first three rows are medians of eight alternating pairs after warm-up (`benchmark-engine-20261226-173723-v03.csv`). The 10, 50 and 100 MiB rows are paired diagnostic runs (`benchmark-engine-20261226-173830-v03.csv`). All fixtures use the standard mixed-language CRLF format (128 bytes/line with Vietnamese text and emoji).

| Workload | RichEdit ready | Engine ready | Speedup | Engine first paint | RichEdit WS | Engine WS | Engine peak WS |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Blank | 92.60 ms | 67.95 ms | 1.36× | 67.95 ms | 19.07 MiB | 30.43 MiB | 30.43 MiB |
| 64 KiB | 115.35 ms | 77.22 ms | 1.49× | 209.83 ms | 20.06 MiB | 33.81 MiB | 34.36 MiB |
| 1 MiB | 380.01 ms | 78.62 ms | 4.83× | 204.49 ms | 24.23 MiB | 34.81 MiB | 35.37 MiB |
| 10 MiB | 2.85 s | 88.9 ms | 32.1× | 225.2 ms | 53.5 MiB | 44.4 MiB | 45.0 MiB |
| 50 MiB | 15.26 s | 145.4 ms | 104.9× | 268.8 ms | 179.9 MiB | 86.6 MiB | 162.8 MiB |
| 100 MiB | 30.91 s | 267.1 ms | 115.7× | 417.2 ms | 338.2 MiB | 139.4 MiB | 312.0 MiB |

### Typing, input-to-paint, recovery pause, idle CPU and scrolling

Paired 1 MiB TypeScript probes (`benchmark-engine-20261226-173628-v03.csv` for realistic TypeScript code; `benchmark-engine-20261226-173552-v03.csv` for the synthetic every-line-emoji fixture). Each probe waits 4 idle seconds, sends 160 individual `WM_CHAR` messages (25 ms apart), monitors `WM_NULL` responsiveness across the 3-second recovery checkpoint, and runs 60 wheel-scroll frames with synchronous `UpdateWindow`.

| Metric (1 MiB TypeScript code) | RichEdit | Blood Engine | Target | Status |
| --- | ---: | ---: | ---: | --- |
| Ready | 251.8 ms | 82.1 ms | ≤ 80 ms (plain) | Met (78.6 ms median) |
| First painted text | 315.1 ms | 184.2 ms | — | 1.7× faster |
| First successful edit (input-to-paint) | 83.7 ms | 8.0 ms | — | 10.4× faster |
| Character handling median | 3.51 ms | 0.40 ms | — | 8.7× faster |
| Character handling p95 | 4.93 ms | 0.96 ms | ≤ 2 ms | Met (5.1× faster) |
| Input-to-paint p95 | 31.27 ms | 4.66 ms | — | 6.7× faster |
| Longest pause during recovery | 12.17 ms | 4.00 ms | — | 3.0× lower |
| Idle CPU (4 s window) | 46.9 ms | 0.0 ms | — | 0 ms |
| Scrolling (60 painted frames) | Async* | 363 FPS | ≥ 60 FPS | Met (6× above goal) |

\*RichEdit coalesces `WM_MOUSEWHEEL` asynchronously without repainting inside `UpdateWindow`, whereas the Blood engine renders and presents every scrolled frame via Direct2D (`D2D1_PRESENT_OPTIONS_IMMEDIATELY`). On the synthetic fixture that repeats a color emoji `📝` on every single visible line (`1MiB`), `key_p95` was 1.05 ms and recovery pause was 2.48 ms, while Direct2D color-font glyph decomposition capped sustained full-screen emoji scrolling at 37 FPS (input-to-paint p95 31.19 ms).

### Extended stress workloads and microbenchmarks

Stress fixtures were generated outside Blood source discovery (`scripts/stress-engine.ps1`, `stress-engine-20261226-175533.csv`):

| Workload | Ready | First paint | Key p95 | Working set | Peak WS |
| --- | ---: | ---: | ---: | ---: | ---: |
| 500 MiB (4,096,000 lines, Vietnamese + emoji) | 1,494.1 ms | 1,621.5 ms | — | 561.2 MiB | 1,517.8 MiB |
| 10 MiB minified single-line TypeScript (160 edits) | 83.1 ms | 200.4 ms | 1.69 ms | 41.1 MiB | 101.8 MiB |
| 20 simultaneous mixed-script tabs | 122.6 ms | 122.6 ms | — | 44.0 MiB | 45.3 MiB |

Selected `blood bench engine` (`-O3`) buffer/indexing medians:
- Load + full line-index build: 1 MiB in **0.355 ms**, 10 MiB in **3.75 ms** (complete line indexing is O(N) SIMD `find_byte`).
- Local edit in 100 MiB buffer (middle): **304.7 ns** (peak RSS 113.0 MiB).
- Line lookup in 100 MiB buffer: **301.7 ns**; visible viewport slice in 10 MiB buffer: **272.3 ns**.
- Multi-cursor transaction + undo/redo in 10 MiB buffer: **1.69 µs**.

### Target assessment and regressions explained

- **Targets met**: EXE size (**979.5 KiB** vs ≤ 2 MiB, 0 bundled DLLs), Open 1 MiB (**78.62 ms** vs ≤ 80 ms), Open 10 MiB (**88.9 ms** vs ≤ 250 ms), Open 100 MiB (**267.1 ms** vs ≤ 2 s), Character handling p95 (**0.96 ms** on TS / **1.05 ms** on mixed-emoji vs ≤ 2 ms), Scrolling (**363 FPS** on TS code vs ≥ 60 FPS).
- **Missed / nuanced targets**:
  - **Blank startup (67.95 ms median vs ≤ 60 ms goal)**: 7.95 ms over the aspirational 60 ms target, though **26.6% faster** than RichEdit (92.60 ms, 8/8 paired wins) in the same build. Process creation, Direct2D/DirectWrite factory initialization, and frame window creation account for the fixed ~65 ms floor.
  - **Blank working set (30.43 MiB vs ≤ 20 MiB goal)**: +11.36 MiB above RichEdit (19.07 MiB) on an empty tab because Direct2D (`d2d1.dll`), DirectWrite (`dwrite.dll`), and the D3D11/DXGI GPU swapchain add fixed driver/surface working set. Above ~5 MiB of open text the Blood engine uses dramatically less RAM than RichEdit (44.4 vs 53.5 MiB at 10 MiB; 139.4 vs 338.2 MiB at 100 MiB).
  - **Every-line color-emoji scrolling (37 FPS)**: Direct2D `D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT` decomposes color emoji bitmaps per line at native DPI; plain and syntax-highlighted code skips color-font decomposition and runs at 363 FPS.
- **Optimizations made during Phase 9**:
  - Single-pass SIMD-guided `normalize_bytes_and_eol` in `app/document.blood` cut 100 MiB peak working set from 412.0 MiB to 312.0 MiB and eliminated intermediate full-file copies.
  - Content-keyed `IDWriteTextLayout` caching, cached per-target brush effects, conditional `ENABLE_COLOR_FONT`, `D2D1_PRESENT_OPTIONS_IMMEDIATELY`, and single-paint wheel sync cut TypeScript input-to-paint p95 to 4.66 ms and boosted scrolling from 35 FPS to 363 FPS.
  - Bounded `line_prefix_for_lex` (`16 KiB`), `MAX_RENDER_LINE_BYTES` (`8 KiB`), `MAX_RENDER_STYLE_SPANS` (`256`), and O(N) linear `style_spans_to_utf16` eliminated a >3-minute hang on 10 MiB minified single-line files, bringing typing p95 down to 1.69 ms.

- [Method](benchmark-method.md) · [8-round paired startup](../logs/benchmark-engine-20261226-173723-v03.csv) · [10/50/100 MiB paired stress](../logs/benchmark-engine-20261226-173830-v03.csv) · [1 MiB TypeScript probe](../logs/benchmark-engine-20261226-173628-v03.csv) · [1 MiB mixed-emoji probe](../logs/benchmark-engine-20261226-173552-v03.csv) · [500 MiB / minified / 20-tab stress](../logs/stress-engine-20261226-175533.csv)

## Single-window code editor

The executable shrank from 3,360,256 to 696,832 bytes (79% smaller). The 406,250-byte ZIP contains only the executable and the app license. The editor retains syntax highlighting and multiple cursors.

### Startup and memory

We compared the original Blood build (`6ed5f7d`) with the simplified release (`3c59c0d`). Each of the first three rows is a median of eight pairs after warm-up. Each larger size had one diagnostic pair. The large-file run preceded a change to how the editor schedules a retry after a failed capture and skips captures during encoding changes. Both builds used the same mixed-language fixtures.

| File | Before | After | Working set before | Working set after |
| --- | ---: | ---: | ---: | ---: |
| Blank | 74.62 ms | 72.04 ms | 18.62 MiB | 18.49 MiB |
| 64 KiB | 95.62 ms | 96.22 ms | 19.66 MiB | 19.48 MiB |
| 1 MiB | 357.96 ms | 367.77 ms | 24.01 MiB | 23.65 MiB |
| 10 MiB | 2.98 s | 2.99 s | 62.22 MiB | 52.46 MiB |
| 50 MiB | 17.06 s | 15.71 s | 229.10 MiB | 179.54 MiB |
| 100 MiB | 34.16 s | 31.71 s | 437.15 MiB | 337.74 MiB |

The 100 MiB trial used about 99 MiB less memory. The blank window opened slightly faster, but 64 KiB and 1 MiB startup medians rose 0.6% and 2.7%. Large Unicode files still take seconds to open. RichEdit uses automatic font selection for these files to preserve glyphs such as emoji and Korean text. Large ASCII files can skip that work during import. Restored tabs load their native editor when first selected. The application still reads clean files from disk during session recovery.

### Typing and idle CPU

In one 1 MiB probe with highlighting enabled, median character handling was 1.45 ms before and 1.47 ms after. The 95th percentile fell from 3.28 to 2.55 ms. The longest observed pause increased from 6.66 to 20.29 ms. Both processes recorded zero CPU milliseconds over the four-second idle sample. This short sample cannot establish a sustained typing improvement.

- [Method](benchmark-method.md) · [Startup measurements](../logs/benchmark-20261226-142407.csv) · [Summary](../logs/benchmark-20261226-142407-summary.csv) · [Build hashes](../logs/benchmark-20261226-142407.json)
- [Large-file measurements](../logs/benchmark-20261226-142054.csv) · [Build hashes](../logs/benchmark-20261226-142054.json)
- [Typing measurements](../logs/benchmark-20261226-142348.csv) · [Build hashes](../logs/benchmark-20261226-142348.json)

## Historical Windows feature build

The earlier portable build added multi-cursor editing, trackers, syntax highlighting, secondary windows and offline diagram and math rendering. It loaded WebView2 only when a Markdown preview requests rich content. These startup tests leave preview and background images off. They do not measure the memory of a running WebView or additional windows.

| Document | Blood ready | Go ready | Blood working set | Go working set |
| --- | ---: | ---: | ---: | ---: |
| Blank | 85.0 ms | 119.6 ms | 18.39 MiB | 55.55 MiB |
| 64 KiB | 103.3 ms | 135.5 ms | 19.42 MiB | 62.88 MiB |
| 1 MiB | 362.8 ms | 144.8 ms | 24.40 MiB | 65.59 MiB |
| 10 MiB diagnostic | 2.90 s | 0.185 s | 62.3 MiB | 96.1 MiB |

Medians use eight measured pairs after warm-up, except for one 10 MiB probe. Blood reached a responsive window sooner for all eight blank and small-file pairs. Go reached it sooner in every 1 MiB pair. Blood had the smaller working set in every pair. The Blood executable is 3,271,680 bytes, plus a 165,968-byte WebView2 loader. The ZIP including notices is 1,411,542 bytes.

[Raw results](../logs/benchmark-20261226-123915.csv) · [Medians](../logs/benchmark-20261226-123915-summary.csv) · [Build hashes](../logs/benchmark-20261226-123915.json) · [10 MiB probe](../logs/benchmark-20261226-124020.csv)

## Earlier streaming optimization

**The streaming loader cut 10 MiB startup from 62.29 seconds to a median of 2.87 seconds.** For 1 MiB, the median fell from 945 ms to 389 ms. Blood used less resident memory in every repeated pair. Go still reached a responsive window sooner for both larger files.

## Launch to responsive window

| Document | Blood before | Blood after | Go in the earlier run | Blood time saved |
| --- | ---: | ---: | ---: | ---: |
| Blank | 116.5 ms | 112.4 ms | 149.1 ms | 3.6% |
| 64 KiB | 143.2 ms | 127.3 ms | 170.2 ms | 11.1% |
| 1 MiB | 945.1 ms | 389.4 ms | 175.4 ms | 58.8% |
| 10 MiB diagnostic | 62.29 s | 2.87 s | 0.207 s | 95.4% |

Blank through 1 MiB use eight measured runs per app and workload, excluding warm-ups. The apps alternated going first. At 1 MiB the slowest optimized launch (559 ms) beat the fastest original launch (927 ms). The blank-launch ranges overlap, so the small difference there could reflect normal variation.

The 10 MiB comparison uses one completed baseline trial and the median of three optimized trials. Blood took 3.089, 2.859 and 2.872 seconds. Go ran first in each diagnostic. The roughly 22× speedup is an estimate for this specific mixed-script fixture. Even after optimization, the app still waits for RichEdit to finish loading the document.

![Median startup and working set for the optimized Windows builds](benchmark.svg)

## What changed

A native timing probe isolated the cost in RichEdit. Passing the whole 1 MiB fixture through `WM_SETTEXT` took about 816 ms. Initial wrapping took only a few milliseconds. Temporarily disabling automatic font switching made insertion faster but dropped glyphs. That experiment is excluded from the results above.

The shipped version uses `EM_STREAMIN` with Unicode plain text. It keeps automatic font selection enabled and checks the final character count. Window styles are applied before loading tabs. Color and wrapping changes leave fallback fonts intact. A regression test exercises surrogate pairs across buffer boundaries, long multilingual text, a missing final newline and subsequent editing.

## Other measurements

Each cell lists **Blood / Go** in the earlier streaming run. Working set and private bytes were sampled one second after readiness, along with cumulative process CPU time. Close time includes session persistence and process exit.

| Metric | Blank | 64 KiB | 1 MiB |
| --- | ---: | ---: | ---: |
| Working set (MiB) | 20.35 / 57.78 | 21.47 / 65.41 | 26.68 / 67.82 |
| Private committed memory (MiB) | 7.46 / 73.71 | 8.03 / 80.76 | 13.29 / 83.06 |
| Peak working set (MiB) | 20.35 / 60.49 | 21.47 / 67.09 | 26.68 / 69.02 |
| CPU time (ms) | 85.94 / 226.56 | 125.00 / 257.81 | 562.50 / 257.81 |
| Close time (ms) | 47.50 / 70.89 | 47.84 / 70.91 | 50.59 / 76.11 |

Blood's 1 MiB median working set increased from 25.41 to 26.68 MiB. CPU time fell from 1,125 to 562.5 ms. The executable remained 616,960 bytes (0.59 MiB), compared with 35,957,760 bytes (34.29 MiB) for Go.

## Reproducibility

Windows x64 build 26100 on an AMD Ryzen 7 4800H with 16 logical CPUs. Blood 0.0.23 and Clang 20.1.8. NotepadGo 1.7.0 at `a4644e3`, Go 1.27.5 and MyGo 1.0.0-beta.13. The Go binary and input files matched the baseline hashes. The apps use different UI frameworks, bundled resources, features and default window sizes. These are application measurements on one machine.

- [Method and commands](benchmark-method.md). Run the large probe three times to reproduce the latest diagnostic.
- Optimized build · [Raw measurements](../logs/benchmark-20261226-102715.csv) · [Medians and ranges](../logs/benchmark-20261226-102715-summary.csv) · [Hashes](../logs/benchmark-20261226-102715.json)
- 10 MiB · [Trial 1](../logs/benchmark-20261226-102646.csv) · [Trial 2](../logs/benchmark-20261226-110338.csv) · [Trial 3](../logs/benchmark-20261226-110344.csv)
- Baseline `9e14497` · [Raw measurements](../logs/benchmark-20261226-101442.csv) · [Medians and ranges](../logs/benchmark-20261226-101442-summary.csv) · [10 MiB](../logs/benchmark-20261226-101611.csv)
