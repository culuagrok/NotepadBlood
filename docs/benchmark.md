# Windows editor benchmark · 27 December 2026

## v0.4.1 — Phase 11 and 12 fixes

The fixes in v0.4.1 cause no measurable slowdown. We compared the last v0.4.1 code change (`58b0562`) with Phase 12 (`b145996`) and RichEdit on the same machine, rotating which one ran first. All values are medians after a warm-up round.

| Metric | v0.4.1 | Phase 12 | RichEdit | Rounds |
| --- | ---: | ---: | ---: | ---: |
| Blank first completed paint | 142.98 ms | 146.14 ms | 151.57 ms | 8 |
| 1 MiB first completed paint | 166.92 ms | 167.20 ms | 433.26 ms | 8 |
| 10 MiB first completed paint | 146.28 ms | 139.63 ms | — | 3 |
| 100 MiB first completed paint | 260.00 ms | 266.15 ms | — | 3 |
| Blank working set | 29.10 MiB | 29.09 MiB | 21.35 MiB | 8 |
| 1 MiB working set | 38.18 MiB | 38.25 MiB | 26.55 MiB | 8 |
| 100 MiB working set (peak) | 140.36 (310.81) MiB | 140.48 (310.81) MiB | — | 3 |
| TypeScript input through paint p95 | 4.27 ms | 4.37 ms | 27.80 ms | 3 |
| TypeScript scroll paints/s | 379.3 | 369.7 | 29.3 | 3 |
| Mixed-emoji input through paint p95 | 6.74 ms | 6.80 ms | 21.54 ms | 8 (RichEdit 3) |
| Mixed-emoji scroll paints/s | 156.9 | 155.8 | 30.3 | 8 (RichEdit 3) |

- Both Blood builds started slower than in the 26 December runs, including the unchanged Phase 12 build. Compare values within this table only.
- A first three-round run showed mixed-emoji scrolling at 141.9 paints/s against 161.5 for Phase 12. Eight longer rounds did not repeat the difference.

### Search

`blood bench engine -k find_` finds all matches in a 1.3 MB file with 20,000 lines.

| Search | Median |
| --- | ---: |
| Literal `value` | 1.9 ms |
| Regex `value` | 62.2 ms |
| Regex `\d+` | 71.4 ms |
| Regex `value\|val`, whole word | 91.1 ms |
| Regex `(\w+)\((\w+), (\w+)` | 156.4 ms |

### Known weak spots

- **Regex search** is at least 30 times slower than literal search and runs on the UI thread, so it can be noticeable in files of several megabytes.
- **Blank working set** is about 8 MiB above RichEdit.
- **Opening 100 MiB** peaks at 311 MiB before settling at 140 MiB.

[Startup](../logs/benchmark-engine-20261227-085706-v041-startup.csv) · [Typing and scrolling](../logs/benchmark-engine-20261227-085822-v041-typing.csv) · [Large files](../logs/benchmark-engine-20261227-090456-v041-large.csv) · [Mixed-emoji repeat](../logs/benchmark-engine-20261227-090601-v041-emoji.csv) · [Build hashes](../logs/benchmark-engine-20261227-v041-builds.json)

## Phase 12 — Code editing (v0.4.0 vs Phase 11 v0.3.1)

Phase 12 added line move/duplicate, auto-close brackets/quotes, Command Palette, Quick File Switcher, indentation guides & code folding, a pure-Blood bounded regex engine, and document word completion with **zero new external dependencies** (`0` bundled DLLs).

- **Executable size**: 1,168,896 B (**1,141.50 KiB**, +132.50 KiB vs v0.3.1's 1,009.00 KiB; portable ZIP 638,131 B — well under the 2 MiB budget).

### Comparison against Phase 11 (medians across 8 startup pairs & 3 probe pairs after warm-up)

| Metric | Phase 11 (`v0.3.1`) | Phase 12 (`v0.4.0`) | RichEdit (`v0.4.0`) |
| --- | ---: | ---: | ---: |
| Blank first completed paint | 126.72 ms | **112.13 ms** | 113.15 ms |
| 64 KiB first completed paint | 152.57 ms | **139.97 ms** | 151.06 ms |
| 1 MiB first completed paint | 155.84 ms | **139.12 ms** | 413.83 ms |
| Blank working set | 29.21 MiB | 29.23 MiB | 21.48 MiB |
| 1 MiB working set | 38.31 MiB | **38.18 MiB** | 26.42 MiB |
| Mixed-emoji input through paint p95 | 6.13 ms | 6.85 ms | 20.00 ms |
| Mixed-emoji scroll paints/s | 162.7 fps | **164.3 fps** | 30.1 fps |
| TypeScript input through paint p95 | 4.11 ms | 4.51 ms | 27.71 ms |
| TypeScript scroll paints/s | 377.2 fps | **403.7 fps** | 29.9 fps |

Note: `v0.4.0` blank window readiness (`111.94 ms`) matches `first_paint_ms` (`112.13 ms`) because immediate `UpdateWindow` presentation now completes the first paint during initial frame sync.

[v0.4.0 8-round startup](../logs/benchmark-engine-20261226-210645-v040.csv) · [v0.4.0 mixed-emoji 3-round](../logs/benchmark-engine-20261226-210752-v040-emoji.csv) · [v0.4.0 TypeScript 3-round](../logs/benchmark-engine-20261226-211008-v040-ts.csv)

## Phase 11 — Stability and performance (v0.3.1 repeated results)

Measured on the same Windows x64 machine (AMD Ryzen 7 4800H, 16 logical CPUs, Windows build 26100) comparing the Phase 11 starting baseline (`v0.3.0`) against `v0.3.1` (1,033,216 B / 1,009.00 KiB executable, 0 bundled DLLs) using paired alternating rounds after warm-up.

### Startup, phase breakdown, and memory (8 measured pairs)

| Workload | RichEdit ready | v0.3.0 Engine ready | v0.3.1 Engine ready | v0.3.0 → v0.3.1 first paint | RichEdit WS | v0.3.0 → v0.3.1 Engine WS |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Blank | 97.05 ms | 96.16 ms | **83.68 ms** | 192.70 → **126.72 ms** | 21.52 MiB | 32.74 → **29.21 MiB** |
| 64 KiB | 124.16 ms | 98.78 ms | **86.15 ms** | 231.64 → **152.57 ms** | 22.53 MiB | 36.05 → 37.30 MiB |
| 1 MiB | 396.08 ms | 99.38 ms | **84.09 ms** | 225.28 → **155.84 ms** | 26.82 MiB | 37.06 → 38.31 MiB |

In-process `QueryPerformanceCounter` breakdown of `v0.3.1` Blood startup (medians across 8 measured rounds):
- **Blank**: window creation **15.52 ms**, DirectWrite/Direct2D init **31.86 ms**, first text paint draw **4.75 ms**.
- **1 MiB**: window creation **16.16 ms**, DirectWrite/Direct2D init **32.47 ms**, first text paint draw **26.08 ms**.

### Mixed-script typing and scrolling (3 measured pairs after warm-up)

Each fixture ran 3 measured pairs after a warm-up round (160 typed characters + 60 acknowledged scroll steps per sample). Per-band `BindDC` dirty-line redraws, pixel-snapped layout/scroll positions, DIB `memmove` scroll-blits, and immediate `UpdateWindow` presentation cut mixed-emoji paint latency by **67.7%** and more than doubled mixed-emoji scroll throughput:

| Metric | TypeScript RichEdit | TypeScript Engine v0.3.1 | Mixed-emoji RichEdit | Mixed-emoji Engine v0.3.1 |
| --- | ---: | ---: | ---: | ---: |
| First completed paint | 224.15 ms | **117.72 ms** | 431.60 ms | **141.81 ms** |
| First edit through paint | 26.87 ms | **3.64 ms** | 16.92 ms | **9.23 ms** |
| Character handling p95 | 4.65 ms | **3.18 ms** | 5.00 ms | 5.04 ms |
| Input through paint p95 | 28.73 ms | **4.11 ms** | 19.74 ms | **6.13 ms** |
| Longest recovery pause | 1.52 ms | 1.71 ms | 1.64 ms | 1.74 ms |
| Changed scroll paints/s | 29.8 | **377.2** | 30.0 | **162.7** |

[Phase 11 baseline startup](../logs/benchmark-engine-20261226-201642-p11-base.csv) · [v0.3.1 8-round startup](../logs/benchmark-engine-20261226-203715-v031.csv) · [v0.3.1 mixed-emoji 3-round](../logs/benchmark-engine-20261226-204455-v031-emoji-final.csv) · [v0.3.1 TypeScript 3-round](../logs/benchmark-engine-20261226-204710-v031-ts-final.csv)

## Blood editor engine vs RichEdit (Phase 9 paired results)

The original startup and memory trials used a single 1,003,008-byte executable (979.50 KiB) with both backends. The revised typing and scrolling probes below used the 997.50 KiB beta. We ran paired trials comparing RichEdit against Blood (Blood piece-tree buffer + DirectWrite/Direct2D viewport) on the same Windows machine, alternating which backend launched first in each round.

### Startup and memory

The first three rows are medians of eight alternating pairs after warm-up (`benchmark-engine-20261226-173723-v03.csv`). The 10, 50 and 100 MiB rows are paired diagnostic runs (`benchmark-engine-20261226-173830-v03.csv`). All fixtures use the standard mixed-language CRLF format (128 bytes/line with Vietnamese text and emoji).

| Workload | RichEdit ready | Engine ready | Speedup | RichEdit WS | Engine WS | Engine peak WS |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Blank | 92.60 ms | 67.95 ms | 1.36× | 19.07 MiB | 30.43 MiB | 30.43 MiB |
| 64 KiB | 115.35 ms | 77.22 ms | 1.49× | 20.06 MiB | 33.81 MiB | 34.36 MiB |
| 1 MiB | 380.01 ms | 78.62 ms | 4.83× | 24.23 MiB | 34.81 MiB | 35.37 MiB |
| 10 MiB | 2.85 s | 88.9 ms | 32.1× | 53.5 MiB | 44.4 MiB | 45.0 MiB |
| 50 MiB | 15.26 s | 145.4 ms | 104.9× | 179.9 MiB | 86.6 MiB | 162.8 MiB |
| 100 MiB | 30.91 s | 267.1 ms | 115.7× | 338.2 MiB | 139.4 MiB | 312.0 MiB |

### Typing and scrolling on 0.3.0-beta

We retired the original Phase 9 timing estimates for painting, character handling and scrolling. A responsive window could acknowledge a probe while an edit was still queued. The [revised method](benchmark-method.md) waits for each edit and its paint, and for a changed viewport after each wheel step. These rates measure completed application paints per second. Actual display refresh depends on the compositor and monitor.

Each 1 MiB fixture ran once per backend, RichEdit first. Each sample includes 160 typed characters and 60 acknowledged scroll steps. Polling and scheduling affect these timings, especially at the millisecond scale.

| Metric | TypeScript RichEdit | TypeScript engine | Mixed emoji RichEdit | Mixed emoji engine |
| --- | ---: | ---: | ---: | ---: |
| First completed paint | 229.21 ms | 194.40 ms | 413.58 ms | 210.98 ms |
| First edit through paint | 29.28 ms | 3.59 ms | 19.17 ms | 19.87 ms |
| Character handling median | 4.61 ms | 0.66 ms | 5.15 ms | 0.63 ms |
| Character handling p95 | 5.92 ms | 1.42 ms | 6.60 ms | 1.51 ms |
| Input through paint p95 | 30.85 ms | 4.68 ms | 24.54 ms | 17.30 ms |
| Longest response during recovery probe | 10.02 ms | 5.00 ms | 5.96 ms | 3.55 ms |
| Idle CPU over 4 s | 15.63 ms | 0 ms | 15.63 ms | 0 ms |
| Changed scroll paints/s | 28.4 | 419.3 | 30.2 | 70.2 |

The engine met the 2 ms character handling and 60 scroll paints/s targets in both diagnostic pairs. The mixed-emoji fixture took longer to paint in the engine than the TypeScript fixture. Repeated runs would be needed to estimate sustained throughput.

[TypeScript measurements](../logs/benchmark-engine-20261226-192743-beta.csv) · [Build and fixture hashes](../logs/benchmark-engine-20261226-192743-beta.json) · [Mixed-emoji measurements](../logs/benchmark-engine-20261226-192817-beta.csv) · [Build and fixture hashes](../logs/benchmark-engine-20261226-192817-beta.json)

### Extended stress workloads and microbenchmarks

Stress fixtures were generated outside Blood source discovery (`scripts/stress-engine.ps1`, `stress-engine-20261226-175533.csv`):

| Workload | Ready | Working set | Peak WS |
| --- | ---: | ---: | ---: |
| 500 MiB (4,096,000 lines, Vietnamese + emoji) | 1,494.1 ms | 561.2 MiB | 1,517.8 MiB |
| 10 MiB minified single-line TypeScript | 83.1 ms | 41.1 MiB | 101.8 MiB |
| 20 simultaneous mixed-script tabs | 122.6 ms | 44.0 MiB | 45.3 MiB |

Selected `blood bench engine` (`-O3`) buffer/indexing medians:
- Load + full line-index build: 1 MiB in **0.355 ms**, 10 MiB in **3.75 ms** (complete line indexing is O(N) SIMD `find_byte`).
- Local edit in 100 MiB buffer (middle): **304.7 ns** (peak RSS 113.0 MiB).
- Line lookup in 100 MiB buffer: **301.7 ns**; visible viewport slice in 10 MiB buffer: **272.3 ns**.
- Multi-cursor transaction + undo/redo in 10 MiB buffer: **1.69 µs**.

### Target assessment and regressions explained

- The original build met the size and file opening targets at 1, 10 and 100 MiB.
- **Missed / nuanced targets**:
  - **Blank startup (67.95 ms median vs ≤ 60 ms goal)**: 7.95 ms over the aspirational 60 ms target, though **26.6% faster** than RichEdit (92.60 ms, 8/8 paired wins) in the same build. Process creation, Direct2D/DirectWrite factory initialization, and frame window creation account for the fixed ~65 ms floor.
  - **Blank working set (30.43 MiB vs ≤ 20 MiB goal)**: +11.36 MiB above RichEdit (19.07 MiB) on an empty tab because Direct2D (`d2d1.dll`), DirectWrite (`dwrite.dll`), and the D3D11/DXGI GPU swapchain add fixed driver/surface working set. Above ~5 MiB of open text the Blood engine uses dramatically less RAM than RichEdit (44.4 vs 53.5 MiB at 10 MiB; 139.4 vs 338.2 MiB at 100 MiB).
- **Optimizations made during Phase 9**:
  - Single-pass SIMD-guided `normalize_bytes_and_eol` in `app/document.blood` cut 100 MiB peak working set from 412.0 MiB to 312.0 MiB and eliminated intermediate full-file copies.
  - The renderer reuses DirectWrite layouts and per-target syntax brushes. Long lines use a moving 8 KiB rendering window with a 16 KiB tokenizer prefix and at most 256 style spans per window.

- [Method](benchmark-method.md) · [8-round paired startup](../logs/benchmark-engine-20261226-173723-v03.csv) · [10/50/100 MiB paired stress](../logs/benchmark-engine-20261226-173830-v03.csv) · [500 MiB / minified / 20-tab stress](../logs/stress-engine-20261226-175533.csv)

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
