# Building on Windows

Use Windows x64 and PowerShell 7. Install the Visual Studio C++ desktop build tools with the Windows SDK. The tested toolchain uses [Blood 0.0.23](https://github.com/anomalyco/blood/releases/tag/v0.0.23) and [LLVM Clang 20.1.8](https://github.com/llvm/llvm-project/releases/tag/llvmorg-20.1.8).

The build script looks for `blood.exe` in `.tools\bin` and `clang.exe` in `.tools\llvm\bin`, then searches PATH. This workspace already has those local tools. For a fresh checkout, extract the full Blood Windows archive into `.tools` so the compiler can find its sibling `share` directory. Install LLVM or extract its full toolchain into `.tools\llvm`. These tools are excluded from version control.

From the project root, run

~~~powershell
.\scripts\build.ps1 -Test
.\build\NotepadBlood.exe
~~~

The script checks the package, runs Blood tests with `-Test`, builds the executable, and embeds the icon, version details from `package.blood`, timestamp and offline renderer. Release builds create `build\NotepadBlood-win-x64.zip` with the x64 loader and license notices. Extract it to a writable directory. Use `-Dev` for an unoptimized executable. Close running copies before rebuilding. A direct `blood build` skips resource embedding and packaging.

The x64 loader, SDK header and license in `native/vendor` come from Microsoft.Web.WebView2 1.0.2903.40. The NuGet archive SHA-256 is `EF128016DD1E51C59178C827ED5B8AA3322C57AFA8675D930F8109505542AD74`. The source project's MathJax and Pele bundles and notices are in `assets/render`.

## Verifying the app

Close any running Notepad Blood instance. PowerShell 7.4 or newer supports the smoke test's per-process environment.

~~~powershell
.\scripts\test-native.ps1
.\scripts\smoke.ps1
.\scripts\smoke.ps1 -Features -Capture
~~~

The native suite tests RichEdit, keyboard dispatch, trackers, WIC image placement, the WebView2 image output and a disposable update. It needs Windows ICU and the Microsoft Edge WebView2 Runtime. The update test creates a temporary key and verifies a copy of its test executable in an isolated folder.

The smoke test uses a new directory under `build\smoke-*` for its test file and session. It opens a Unicode Markdown file, uppercases and saves it, creates an unsaved tab, switches preview, sticky mode and theme, then exits and checks the session after a second launch. The features run opens a diagram and formulas, moves a draft to a pinned note and verifies independent recovery after restart. The optional capture saves only the test window to `build\smoke.png`.

Build and smoke output go in `logs\*.log`. The dated Markdown work log records decisions and test outcomes. Keep user documents and live session JSON out of logs.

## Code map

- `package.blood` declares the entry point, native sources and Windows libraries.
- `main.blood` and `events.blood` connect editor commands to documents and the native window.
- `session.blood` and `import.blood` handle recovery and read-only import.
- `document.blood`, `legacy.blood` and `merge.blood` handle file conversion, atomic saving and changes on disk.
- `commands.blood` and `markdown.blood` implement text transformations, templates and preview parsing.
- `native\look.h` holds the themes and colors every window, menu and dialog. `native\chrome.h` draws the top strip, menu bar and status bar. `native\find.h` is the search row.
- `native\` contains the Win32 bridge, search and preview controls, and code-page conversion functions.
- `windows.blood` and `trackers.blood` handle secondary sessions, table actions, reminders and calendar dates.
- Tests live alongside the Blood implementation, in `integration.blood` and under `native/tests`.
