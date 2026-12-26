# Notepad Blood

A portable text and code editor for **Windows x64**. Edit code with syntax highlighting and multiple cursors, keep files in tabs, and pick up unsaved drafts after a restart. The editor runs from a single executable under 1 MiB.

**[Download for Windows](https://github.com/culuagrok/NotepadBlood/releases)** · [Editor guide](docs/guide.md) · [Release notes](CHANGELOG.md) · [Benchmarks](docs/benchmark.md)

> **Need live Markdown preview, task lists with reminders, Kanban boards or sticky notes?** Use [NotepadGo](https://github.com/culuagrok/NotepadGo). It also runs on macOS and Linux. Notepad Blood opens Markdown files as plain text.

![Four cursors select the export keyword in a TypeScript file in Notepad Blood](docs/editor.png)

## Get started

1. Download `NotepadBlood-win-x64.zip` from [Releases](https://github.com/culuagrok/NotepadBlood/releases).
2. Extract the ZIP and run `NotepadBlood.exe`. No installer or WebView2 runtime is required.

The executable is unsigned, so Windows SmartScreen may show a warning. To verify the download, run `Get-FileHash .\NotepadBlood-win-x64.zip -Algorithm SHA256` in PowerShell and compare the result with `SHA256SUMS` from the same release.

## Editing shortcuts

| Action | Shortcut |
| --- | --- |
| Select the next occurrence | Ctrl+D |
| Select all occurrences | Alt+F3 |
| Add a cursor above or below | Ctrl+Alt+↑ or Ctrl+Alt+↓ |
| Find or replace literal text | Ctrl+F or Ctrl+H |
| Go to a line | Ctrl+G |
| Reopen a closed tab | Ctrl+Shift+T |

Syntax highlighting follows the file extension. Use **File → Preferences** to change the font or turn highlighting off.

## Blood editor engine (opt-in)

An experimental, portable Blood editor engine (piece-tree buffer, DirectWrite/Direct2D viewport, pre-draw syntax colors, line numbers, bracket matching, and incremental highlighting for Blood, TypeScript, JavaScript, Python, Go, Rust, JSON and SQL) is built into the same executable under 1 MiB.

- Launch with `NotepadBlood.exe --engine` (or set `NOTEPAD_BLOOD_ENGINE=blood`).
- Uses an isolated profile at `%LOCALAPPDATA%\NotepadBlood-Engine` by default so your RichEdit session stays untouched.
- Switch back at any time with `NotepadBlood.exe --richedit` (the default). See the [migration and rollback guide](docs/guide.md#blood-editor-engine-opt-in) and [paired benchmarks](docs/benchmark.md#blood-editor-engine-vs-richedit-phase-9-paired-results).

![Blood editor engine rendering TypeScript with DirectWrite syntax colors and line numbers](docs/editor-engine.png)

## Sessions and upgrades

Before upgrading, close the old version and back up `%LOCALAPPDATA%\NotepadBlood`. Blood restores drafts from older windows and sticky notes as tabs. The recovery file `session.json` contains your drafts in plain text.

To bring over notes from NotepadGo, choose **File → Import NotepadGo session**. See the [import guide](docs/guide.md#bring-over-existing-notes) for details.

Built with Blood, Win32, DirectWrite/Direct2D and RichEdit. [Build from source](docs/build.md) · [Editor engine roadmap](docs/engine-plan.md) · [MIT License](LICENSE)
