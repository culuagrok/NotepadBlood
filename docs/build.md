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

PowerShell 7.4 or later can run the native control tests and isolated tests for Unicode saving, timed recovery after a forced exit, relaunch and forwarding files to the running editor.

~~~powershell
.\scripts\test-native.ps1
.\scripts\smoke.ps1
~~~

The smoke test creates a disposable profile inside `build`. Add `-Capture` to save the editor window to `build/smoke.png`. Keep live session files out of logs.

## Code map

- `workspace.blood` groups the portable `engine/` library and the `app/` package.
- `engine/` holds the platform-independent Blood editor engine library (no Win32 or filesystem dependencies).
- `app/main.blood` and `app/events.blood` handle application startup, saving and command dispatch.
- `app/document.blood` and `app/legacy.blood` preserve encoding and line endings.
- `app/session.blood` handles recovery. `app/import.blood` reads NotepadGo backups.
- `native/windows.c` hosts Win32 and RichEdit. The headers in `native` implement the window, preferences, search, syntax highlighting and multi-cursor editing.
- Tests live beside the Blood code, in `app/integration.blood` and under `native/tests`.
