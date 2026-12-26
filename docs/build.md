# Building on Windows

Use Windows x64 and PowerShell 7. Install the Visual Studio C++ desktop build tools with the Windows SDK. The tested toolchain uses [Blood 0.0.23](https://github.com/anomalyco/blood/releases/tag/v0.0.23) and [LLVM Clang 20.1.8](https://github.com/llvm/llvm-project/releases/tag/llvmorg-20.1.8).

The build script looks for `blood.exe` in `.tools\bin` and `clang.exe` in `.tools\llvm\bin`, then searches PATH. This workspace already has those local tools. For a fresh checkout, extract the full Blood Windows archive into `.tools` so the compiler can find its sibling `share` directory. Install LLVM or extract its full toolchain into `.tools\llvm`. These tools are excluded from version control.

From the project root, run

~~~powershell
.\scripts\build.ps1 -Test
.\build\NotepadBlood.exe
~~~

The script checks the package, runs Blood tests with `-Test`, builds the executable and embeds the icon and version details. Use `-Dev` for an unoptimized build. Close running copies before rebuilding.

The two release assets are `build/NotepadBlood-win-x64.zip` and `build/SHA256SUMS`. The archive contains only the executable and LICENSE. The checksum covers the ZIP. Keep the pair from the same build because the executable includes a build timestamp.

## Verification

PowerShell 7.4 or later can run the native control tests, isolated smoke tests for both RichEdit and the Blood engine, paired benchmarks, and portable-ZIP release verification:

~~~powershell
.\scripts\test-native.ps1
.\scripts\smoke.ps1
.\scripts\smoke-engine.ps1
.\scripts\verify-release.ps1
~~~

The smoke tests create disposable profiles inside `build`. The clipboard adapter test uses Win32 global memory and a process-local clipboard fixture so it can simulate contention without changing the interactive clipboard. Set `NP_TEST_SYSTEM_CLIPBOARD=1` only when testing on a disposable desktop where the test may overwrite the system clipboard. Add `-Capture` to `smoke.ps1` to save the editor window to `build/smoke.png`. Run `blood bench engine` for piece-tree microbenchmarks, `.\scripts\benchmark-engine.ps1` for paired RichEdit vs Blood-engine runs, and `.\scripts\stress-engine.ps1` for 500 MiB / minified / 20-tab stress checks. Keep live session files out of logs.

## Code map

- `workspace.blood` groups the portable `engine/` library, the `native/` FFI host package, and the `app/` package.
- `engine/` holds the platform-independent Blood editor engine library (`caps: []`, no Win32 or filesystem dependencies): piece tree, line index, cursor/graphemes, selections, transactions/history, streaming search, incremental syntax highlighters, code editing, and viewport state.
- `app/main.blood`, `app/events.blood` and `app/engine_host.blood` handle startup, backend selection (Blood by default, `--richedit` for fallback), saving and command dispatch.
- `app/document.blood` and `app/legacy.blood` preserve encoding and line endings with SIMD-guided normalization.
- `app/session.blood` handles recovery. `app/import.blood` reads NotepadGo backups.
- `native/windows.c` hosts Win32 chrome, menus, dialogs and RichEdit. `native/viewport.cpp` implements the DirectWrite/Direct2D viewport, IMM32 IME, clipboard and UI Automation provider.
- Tests live beside the Blood code, in `app/integration.blood` and under `native/tests`.
