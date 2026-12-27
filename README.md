# Notepad Blood

A portable text and code editor for **Windows x64**. Edit code with syntax highlighting and multiple cursors, keep files in tabs, and pick up unsaved drafts after a restart. The editor runs from a single executable.

**[Download for Windows](https://github.com/culuagrok/NotepadBlood/releases)** · [Editor guide](docs/guide.md) · [Release notes](CHANGELOG.md) · [Benchmarks](docs/benchmark.md)

> **Need live Markdown preview, task lists with reminders, Kanban boards or sticky notes?** Use [NotepadGo](https://github.com/culuagrok/NotepadGo). It also runs on macOS and Linux. Notepad Blood opens Markdown files as plain text.

![Blood rendering TypeScript with DirectWrite syntax colors and line numbers](docs/editor-engine.png)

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
| Find or replace text (Alt+R for regular expressions) | Ctrl+F or Ctrl+H |
| Move or duplicate lines | Alt+↑↓ or Shift+Alt+↑↓ |
| Complete a word | Ctrl+Space |
| Command palette or tab switcher | Ctrl+Shift+P or Ctrl+P |
| Go to a line | Ctrl+G |
| Reopen a closed tab | Ctrl+Shift+T |

Syntax highlighting follows the file extension. Use **File → Preferences** to change the font or turn highlighting off.

## Blood editor engine

`NotepadBlood.exe` starts with Blood by default. It uses a piece-tree buffer and DirectWrite/Direct2D for text, syntax colors, line numbers and bracket matching.

To use RichEdit, close the running window and launch `NotepadBlood.exe --richedit`. Both backends share the same tabs and drafts. See the [engine and profile guide](docs/guide.md#blood-editor-engine) and [paired benchmarks](docs/benchmark.md#blood-editor-engine-vs-richedit-phase-9-paired-results).

## Sessions and upgrades

Before upgrading, close the old version and back up `%LOCALAPPDATA%\NotepadBlood`. Blood restores drafts from older windows and sticky notes as tabs. The recovery file `session.json` contains your drafts in plain text.

To bring over notes from NotepadGo, choose **File → Import NotepadGo session**. See the [import guide](docs/guide.md#bring-over-existing-notes) for details.

Built with Blood, Win32, DirectWrite/Direct2D and RichEdit. [Build from source](docs/build.md) · [Editor engine roadmap](docs/engine-plan.md) · [MIT License](LICENSE)
