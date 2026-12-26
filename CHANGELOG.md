# Release notes

## 0.2.0

Notepad Blood now focuses on text and code editing in one tabbed window. Syntax highlighting, multi-cursor editing, Unicode and legacy encodings, and automatic draft recovery are built in.

- The executable is under 700 KiB. The portable ZIP contains the executable and the license. WebView2 is no longer required.
- Restored tabs create their editor when first selected. Multi-cursor edits copy only the affected span, and recovery skips copying the text of unchanged files.
- The menu now has **File**, **Edit** and **View**. Find and Replace uses literal text with case and whole-word options. Opening another file from Explorer adds a tab to the running editor.
- Large mixed-language files can still take seconds to open. See the [benchmark results](docs/benchmark.md#single-window-code-editor).

### Upgrading from 0.1.0

Close all old windows and back up `%LOCALAPPDATA%\NotepadBlood` before starting the new executable. Drafts from detached windows and sticky notes reopen as tabs. Conflicting drafts open as untitled documents. The original window checkpoints stay on disk.

If a file has changed on disk, Blood asks before overwriting it. Automatic merging has been removed. Choose **No**, then **Save As** to keep both versions.

Markdown and tracker tables remain editable as plain text. For live Markdown preview, diagrams, math, task reminders, Kanban boards, account and subscription tracking, or sticky notes, use [NotepadGo](https://github.com/culuagrok/NotepadGo).

This release also removes regular expression and folder search, Quick Open, the command palette, custom shortcuts, Paper Mode, background images, text transformations and the built-in updater. Download new versions from [Releases](https://github.com/culuagrok/NotepadBlood/releases).
