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

## Sessions and upgrades

Before upgrading, close the old version and back up `%LOCALAPPDATA%\NotepadBlood`. Blood restores drafts from older windows and sticky notes as tabs. The recovery file `session.json` contains your drafts in plain text.

To bring over notes from NotepadGo, choose **File → Import NotepadGo session**. See the [import guide](docs/guide.md#bring-over-existing-notes) for details.

Built with Blood, Win32 and RichEdit. [Build from source](docs/build.md) · [Editor engine roadmap](docs/engine-plan.md) · [MIT License](LICENSE)
