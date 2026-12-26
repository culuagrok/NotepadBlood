# Reproducing the Windows editor benchmark

Use PowerShell 7.4 or later. For a Blood-only comparison, skip to [Compare two Blood builds](#compare-two-blood-builds).

## Compare Blood with Go

Follow [the Windows build guide](build.md) and install Go with the toolchain specified in the sibling NotepadGo checkout. Close both editors before starting. The benchmark opens real windows. Avoid typing into the test windows or running other workloads during the comparison.

~~~powershell
.\scripts\build-benchmark.ps1
.\scripts\benchmark.ps1 -Rounds 8
.\scripts\benchmark.ps1 -LargeProbe
~~~

The build script copies the Go source, resources, module files and assets from `..\mygo-notepad` into a new directory under `build\benchmark`. Pass `-GoSource` to use a different checkout. It runs the MyGo release build without generating the installer, then builds Blood in release mode. The two binaries used are `build\benchmark\NotepadGo.exe` and `build\NotepadBlood.exe`. Neither app needs the other to run.

Each invocation prints a timestamp. Use the timestamp from the **repeated run** to calculate medians. The large probe has a separate timestamp and a single trial per app.

~~~powershell
$stamp = '20261226-102715' # replace with the repeated run's timestamp
.\scripts\summarize-benchmark.ps1 -Csv ".\logs\benchmark-$stamp.csv" | Format-Table
~~~

## Compare RichEdit and the Blood engine

Build `build\NotepadBlood.exe` in release mode and run the paired engine benchmark harness (`scripts\benchmark-engine.ps1`), which alternates the default RichEdit backend and `--engine` (using an isolated `NotepadBlood-Engine` profile) under the same external observation:

~~~powershell
.\scripts\build.ps1
.\scripts\benchmark-engine.ps1 -Rounds 8 -Tag v03
.\scripts\benchmark-engine.ps1 -Stress -Tag v03
.\scripts\benchmark-engine.ps1 -EditProbe -Tag v03
.\scripts\benchmark-engine.ps1 -CodeProbe -Tag v03
.\scripts\stress-engine.ps1
~~~

`EngineBenchmarkWindow.cs` preserves the exact `WM_NULL` readiness, 1-second memory, CPU, and `WM_CLOSE` probes from `BenchmarkWindow.cs`, and adds external measurements for first painted text (`PrintWindow` / `WM_PRINTCLIENT` non-background check), first successful edit, synchronous character handling + input-to-paint latency (`UpdateWindow`), longest UI-thread pause during the 3-second recovery checkpoint, and 60-frame wheel scrolling throughput. `scripts\stress-engine.ps1` generates 500 MiB, 10 MiB minified single-line, and 20-tab mixed-script fixtures under `build\benchmark\` (outside Blood source discovery) and removes them after measuring.

## Compare two Blood builds

Build the earlier revision in a separate checkout and copy its release executable to `build/Baseline.exe`. Build the current version with the same toolchain. Run the commands separately with the editors closed.

~~~powershell
.\scripts\benchmark.ps1 -Baseline build\Baseline.exe -Rounds 8
.\scripts\benchmark.ps1 -Baseline build\Baseline.exe -Stress
.\scripts\benchmark.ps1 -Baseline build\Baseline.exe -EditProbe
~~~

The repeated run supports the same summary script. Stress runs one pair each for 10, 50 and 100 MiB, with the baseline first. The edit probe opens a 1 MiB file with a TypeScript extension to enable highlighting, samples process CPU time over four idle seconds, then sends 160 individual WM_CHAR messages with a 25 ms pause after each. It measures how long the UI thread takes to accept each character, including stalls during checkpoints. It excludes the time until the change appears on screen. The script checks that the draft contains all typed characters after shutdown and that the original file hash is unchanged.

## How to interpret the results

- **Readiness** starts immediately before Windows process creation. The harness enumerates windows with a requested 2 ms pause between checks. It stops when a visible window owned by that process has the expected file name or Untitled in its title and responds to WM_NULL. This includes launch and file loading. It does not certify that the last pixel has painted, measure typing latency or time a file opened inside an already-running app.
- **Memory** is sampled one second after readiness. Working set counts resident pages including shared libraries. Private bytes measure private committed virtual memory, which can include nonresident pages. Peak working set covers the process lifetime through that sample. Child processes and GPU memory are excluded.
- **CPU time** is process user plus kernel time from launch through the memory sample, summed across threads. It can exceed elapsed time. Windows quantizes short measurements.
- **Close time** starts just before posting WM_CLOSE to the identified window and ends at process exit. Files are unedited. Each isolated session is checked after exit. Go omits an empty untitled tab from its saved session.
- **Changes** use 100 × (Blood median / Go median − 1). Negative means less time or memory. A paired win counts a strictly lower value for Blood within the same round and scenario.

## Controls and limitations

Each launch has empty APPDATA and LOCALAPPDATA directories under `build\benchmark` and uses default settings. No real session is loaded. The script checks the launch title and saved tab path, then verifies input file hashes after the run. It stops on a failed launch, failed close or unexpected session. An incomplete run must not be included in the summary.

The fixtures are UTF-8 without a BOM, using CRLF and 128 bytes per numbered line, including Vietnamese text and an emoji. The 64 KiB, 1 MiB and 10 MiB files have 512, 8,192 and 81,920 lines respectively. Both programs get the same path for each case. The workloads run sequentially. Round zero warms the OS caches and is excluded. Measured rounds alternate which app runs first. There is no cache flush between runs.

The two builds differ in features, native controls, bundled resources, and default window sizes. Measurements apply to these applications on this Windows machine. They cannot isolate language performance, and the results may change with different line lengths, scripts, hardware, or OS settings. The harness runs no edits, search, preview or save benchmarks.
