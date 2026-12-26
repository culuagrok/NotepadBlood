# Windows editor benchmark · 26 December 2026

**The streaming loader cut 10 MiB startup from 62.29 seconds to a median of 2.87 seconds.** For 1 MiB, the median fell from 945 ms to 389 ms. Blood used less resident memory in every repeated pair. Go still reached a responsive window sooner for both larger files.

## Launch to responsive window

| Document | Blood before | Blood after | Go in the latest run | Blood time saved |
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

Each cell lists **Blood / Go** in the latest eight-round run. Working set and private bytes were sampled one second after readiness, along with cumulative process CPU time. Close time includes session persistence and process exit.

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
