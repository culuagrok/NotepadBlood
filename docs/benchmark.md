# Windows editor benchmark · 26 December 2026

**Blood used less memory and started faster on small notes. Go was faster for larger files.** With a 1 MiB text file, Blood took 5.36 times as long to reach a responsive window, while using 62.6% less resident memory at the sample point.

![Median time to a responsive window and working set for each app across three workloads](benchmark.svg)

## Startup and memory

Each value is the median of eight launches with a fresh profile and warm filesystem caches. The start order alternated. The faster build in each row was faster in all eight pairs. Blood had the smaller working set in all 24 pairs.

| Startup document | Blood time | Go time | Blood working set | Go working set |
| --- | ---: | ---: | ---: | ---: |
| Blank | 116.5 ms | 146.8 ms | 20.4 MiB | 57.9 MiB |
| 64 KiB | 143.2 ms | 175.0 ms | 21.4 MiB | 65.8 MiB |
| 1 MiB | 945.1 ms | 176.3 ms | 25.4 MiB | 68.0 MiB |

Blood saved about 30 ms on a blank launch and 32 ms on the 64 KiB file. The 1 MiB result reversed that advantage by 769 ms. Even Blood’s fastest measured 1 MiB launch (927 ms) took considerably longer than Go’s slowest (187 ms).

**Executable size** was 616,960 bytes (0.59 MiB) for Blood and 35,957,760 bytes (34.29 MiB) for Go. Blood’s executable was 98.3% smaller. The Go app includes additional features, bundled fonts, and offline rendering resources. Blood uses Windows RichEdit. These numbers cover the executables alone.

## Other measurements

Each cell lists **Blood / Go**. Memory and cumulative process CPU time were sampled one second after the window responded. Closing included session persistence and process exit.

| Metric | Blank | 64 KiB | 1 MiB |
| --- | ---: | ---: | ---: |
| Private committed memory (MiB) | 7.47 / 73.71 | 7.98 / 81.10 | 12.18 / 83.27 |
| Peak working set (MiB) | 20.36 / 59.65 | 21.38 / 67.38 | 26.47 / 69.82 |
| CPU time (ms) | 93.8 / 234.4 | 164.1 / 289.1 | 1,125.0 / 281.3 |
| Close time (ms) | 47.1 / 70.6 | 44.2 / 75.1 | 125.9 / 73.8 |

## Large-file diagnostic

In a separate **single 10 MiB trial**, Blood took **62.29 seconds** to reach a responsive window and Go took **218 ms**. Blood used 62.09 seconds of CPU time and Go used 344 ms. Their working sets one second after readiness were 62.0 MiB and 97.9 MiB respectively. Peak working sets were similar at 97.9 and 98.1 MiB. An earlier pilot stopped Blood after 20 seconds without a responsive window. This follow-up used a 120-second limit. It ran Go first and Blood second, so treat these as diagnostic observations, separate from the eight-round medians. [Probe data](../logs/benchmark-20261226-101611.csv) · [File hashes](../logs/benchmark-20261226-101611.json)

## What to investigate

Profile Blood's large-file opening path first. At 1 MiB it used four times the Go app's CPU time. Measure file reading, decoding, line normalization, UTF-16 conversion, RichEdit insertion and word-wrap layout separately before choosing an optimization. These end-to-end measurements do not identify the slow stage.

## Test environment and data

- Windows x64 build 26100, AMD Ryzen 7 4800H, 16 logical CPUs.
- Fresh release builds of Notepad Blood with Blood 0.0.23 and Clang 20.1.8, and NotepadGo 1.7.0 at commit `a4644e3` with Go 1.27.5 and MyGo 1.0.0-beta.13.
- Same numbered UTF-8 files with CRLF, emoji, Vietnamese text and 128 bytes per line. Default editor settings and window sizes. Both editors ran sequentially. This is an application comparison on one machine. Neither language speed nor complete feature parity can be inferred.
- [Method and rerun commands](benchmark-method.md) · [Raw measurements](../logs/benchmark-20261226-101442.csv) · [Medians, ranges and paired wins](../logs/benchmark-20261226-101442-summary.csv) · [Environment and SHA-256 hashes](../logs/benchmark-20261226-101442.json)


