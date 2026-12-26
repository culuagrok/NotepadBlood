# Release notes

## Unreleased (0.3.0-beta — `engine/blood-core`)

Adds the portable Blood editor engine and DirectWrite/Direct2D Windows viewport behind an opt-in `--engine` flag (`NOTEPAD_BLOOD_ENGINE=blood`). RichEdit remains the default backend while the new engine completes field testing.

- **Single portable executable under 1 MiB** (`979.5 KiB`, `0` bundled DLLs): ZIP layout remains `NotepadBlood.exe` + `LICENSE` with matching `SHA256SUMS`.
- **Piece-tree buffer & editing engine (`engine/`, zero platform dependencies)**: AVL piece tree with SIMD line-break indexing, O(1) dead-chunk reclamation, UAX #29 grapheme navigation, atomic multi-cursor transactions, memory-bounded undo/redo, streaming 64 KiB-window literal search/replace, and incremental line-state highlighting for Blood, TypeScript, JavaScript, Python, Go, Rust, JSON and SQL.
- **DirectWrite / Direct2D viewport (`native/viewport.cpp`)**: pre-draw syntax brushes with crisp ClearType text in Light and Dark themes across 96–192 DPI, line-number gutter, current-line highlight, bracket boxes, match highlights, IMM32 IME composition, and Windows UI Automation (`IRawElementProviderSimple`, `IValueProvider`, `ITextProvider`, `ITextRangeProvider`).
- **Measured performance vs RichEdit** (see [Phase 9 paired benchmarks](docs/benchmark.md#blood-editor-engine-vs-richedit-phase-9-paired-results)):
  - 1 MiB startup: **78.6 ms** (vs 380.0 ms, 4.8× faster); 10 MiB: **88.9 ms** (vs 2.85 s, 32×); 100 MiB: **267.1 ms** (vs 30.91 s, 116×, 139.4 vs 338.2 MiB working set); 500 MiB: **1.49 s**.
  - 1 MiB TypeScript editing: character handling p95 **0.96 ms** (vs 4.93 ms), input-to-paint p95 **4.66 ms** (vs 31.27 ms), recovery pause **4.00 ms** (vs 12.17 ms), idle CPU **0 ms**, scrolling **363 FPS**.
  - Known trade-off: blank working set is **30.4 MiB** (vs 19.1 MiB for RichEdit) due to Direct2D/DirectWrite/DXGI initialization; RichEdit stays default until promoted.

### Trying `--engine` and rolling back

Run `NotepadBlood.exe --engine` (or set `NOTEPAD_BLOOD_ENGINE=blood`). Drafts save to an isolated profile at `%LOCALAPPDATA%\NotepadBlood-Engine\session.json` using the exact same schema as `%LOCALAPPDATA%\NotepadBlood\session.json`. To roll back to RichEdit, launch `NotepadBlood.exe` normally (or with `--richedit`); copy `session.json` between the two profile folders if you want to carry unsaved drafts across.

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
