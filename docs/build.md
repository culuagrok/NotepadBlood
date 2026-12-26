# Building on Windows

Use Windows x64 and PowerShell 7. Install the Visual Studio C++ desktop build tools with the Windows SDK. The tested toolchain uses [Blood 0.0.23](https://github.com/anomalyco/blood/releases/tag/v0.0.23) and [LLVM Clang 20.1.8](https://github.com/llvm/llvm-project/releases/tag/llvmorg-20.1.8).

The build script looks for `blood.exe` in `.tools\bin` and `clang.exe` in `.tools\llvm\bin`, then searches PATH. This workspace already has those local tools. For a fresh checkout, extract the full Blood Windows archive into `.tools` so the compiler can find its sibling `share` directory. Install LLVM or extract its full toolchain into `.tools\llvm`. These tools are excluded from version control.

From the project root, run

~~~powershell
.\scripts\build.ps1 -Test
.\build\NotepadBlood.exe
~~~

The script checks the package, runs the native tests when requested, builds the executable and embeds the original app icon. Use `-Dev` for an unoptimized build. Close the executable before replacing it. A direct `blood build` skips the icon step.

## Verifying the app

Close any running Notepad Blood instance. PowerShell 7.4 or newer supports the smoke test's per-process environment.

~~~powershell
.\scripts\smoke.ps1 -Capture
~~~

The script uses a new directory under `build\smoke-*` for its test file and session. It opens a Unicode Markdown file, uppercases and saves it, creates an unsaved tab, switches preview, sticky mode and theme, then exits and checks the session after a second launch. The optional capture saves only the test window to `build\smoke.png`.

Build and smoke output go in `logs\*.log`. The dated Markdown work log records decisions and test outcomes. Keep user documents and live session JSON out of logs.

## Code map

- `package.blood` declares the entry point, native sources and Windows libraries.
- `main.blood` and `events.blood` connect editor commands to documents and the native window.
- `session.blood` and `import.blood` handle recovery and read-only import.
- `document.blood`, `legacy.blood` and `merge.blood` handle file conversion, atomic saving and changes on disk.
- `commands.blood` and `markdown.blood` implement text transformations, templates and preview parsing.
- `native\` contains the Win32 bridge, search and preview controls, and code-page conversion functions.
- Tests live alongside the Blood implementation and in `integration.blood`.
