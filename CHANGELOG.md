# Release notes

## 0.4.2-beta

This release is built with Blood 0.0.25 instead of 0.0.23. Features, shortcuts and the session format are the same as in 0.4.1.

- **Regex search** takes about 9–21% less time in the engine benchmarks. It is still much slower than plain text search and can pause the window in files of several megabytes.
- **Editing in the middle of a file** takes about 24–34% less time in the engine benchmarks. These edits already took less than a microsecond, so you are unlikely to notice a difference while typing.
- **Building from source** is tested with Blood 0.0.25. See the [build guide](docs/build.md).

## 0.4.1-beta

This release fixes problems found in a review of 0.3.1 and 0.4.0. Startup, typing, scrolling and memory are unchanged. See the [benchmark results](docs/benchmark.md#v041--phase-11-and-12-fixes).

- **Regex Replace All** now replaces every match or nothing. It used to stop at an internal step limit and report the partial count as success. Find Next, counts and Replace All also match correctly across 64 KiB boundaries, on lines longer than 4,095 characters, and after a line that is too slow to match. Repeated groups that can match nothing, such as `(a*)+b`, no longer loop until the limit.
- **Regex Replace and Find** see the text around the caret, so `^`, `$` and `\b` no longer match in the middle of a line or word. **Whole word** tries every branch, so `foo|foobar` finds `foobar`. Unsupported escapes such as `\1` and `\x41` show an error instead of matching a plain character. `F3` on selected text always searches for that exact text.
- **Command palette and tab switcher**: Delete, Paste, Cut and Undo act on the filter field instead of the document behind it. Other shortcuts wait until the overlay closes.
- **Word completion**: the suggestion list closes on Undo, Paste, Replace and other commands, so accepting a stale suggestion can no longer overwrite the wrong text. Accepting in the middle of a word replaces the whole word, and works at every cursor that has the same prefix.
- **Folding**: the mouse wheel scrolls past folds with word wrap on, a fold around the caret stays closed, clicking a chevron keeps the scroll position, and deleting or replacing text near a fold no longer hides unrelated lines.
- **Line commands**: full-line selections (`Ctrl+L`) stay on their lines, so moving or duplicating again acts on the same lines.
- **Auto-close quotes**: an apostrophe after an accented letter is no longer doubled, and typing `\"` keeps the closing quote.
- **Tab width**: tabs are as wide as four spaces and line up with the indentation guides.
- **Scrolling**: slow touchpad movement is no longer lost.
- **Screen readers**: caret moves are reported in files above 256 KiB, and closing a tab or copying an old text range no longer exposes another tab's text.

## 0.4.0-beta (Phase 12 — Code editing)

- **Line commands**: Move lines (`Alt+Up` / `Alt+Down`) and duplicate lines (`Shift+Alt+Up` / `Shift+Alt+Down`) apply once per selected line even with overlapping cursors, preserve the final newline, restore text and selections in one undo, and keep `Ctrl+D` for selecting the next occurrence.
- **Auto-close brackets and quotes**: Wraps selected text, skips existing paired closers, deletes empty pairs together on Backspace, and leaves active IME composition untouched.
- **Command Palette (`Ctrl+Shift+P`) & Quick File Switcher (`Ctrl+P`)**: Filterable top-anchored overlay for menu commands (displaying shortcuts and enforcing disabled commands) and open tabs (searching by name or path, including untitled drafts, disambiguating duplicate filenames, and cancelling cleanly on Escape).
- **Indentation guides & code folding**: Tab-stop guides, clickable gutter fold chevrons (`Ctrl+Shift+[` toggle, `Ctrl+Alt+[` fold all, `Ctrl+Shift+]` unfold all), automatic reveal on Find and Go to Line, boundary-safe edit handling, and view-only folding that leaves saved text and crash-recovered drafts unchanged.
- **Bounded regex find & replace (`Alt+R` / `.*`)**: Pure-Blood zero-dependency NFA regex engine (literal search remains the default) with capture substitutions (`$0`, `$&`, `$1`–`$9`, `$$`), invalid-expression feedback, zero-length match safety, Unicode support, ReDoS step budgeting, and single-step undo of Replace All.
- **Document word completion (`Ctrl+Space`)**: Caret-anchored Direct2D suggestion popup ranked by exact case and proximity, suppressed during IME composition, accepting in one undoable edit (`Enter`/`Tab`) or dismissing (`Esc`) without changing text.
- **Zero new dependencies**: Executable is **1,141.50 KiB** (+132.50 KiB vs v0.3.1, 0 bundled DLLs); Blood-only Phase 12 commands remain disabled in `--richedit`.

## 0.3.1-beta (Phase 11 — Stability and performance)

- **Sustained crash-recovery & file-integrity verification**: Added `scripts/verify-recovery.ps1` (seed `20261226`) testing forced kills before, during, and after 3-second checkpoints with reopen verification in both Blood and `--richedit`, plus expanded file-integrity tests covering Vietnamese/emoji/21 KiB mixed line lengths across encodings and EOLs, failed-save preservation, and external-change conflict detection.
- **Startup, memory, and mixed-script rendering**: Replaced hardware D3D11/DXGI `ID2D1HwndRenderTarget` with a retained 32-bit offscreen DIB + software `ID2D1DCRenderTarget`, per-band `BindDC` dirty-line updates, pixel-snapped DIB `memmove` scroll-blits, deferred DWrite/D2D init, and immediate `UpdateWindow` presentation. Blank first paint dropped from **192.7 ms to 126.7 ms**, blank working set dropped from **32.7 MiB to 29.2 MiB**, mixed-emoji input-through-paint p95 dropped **67.7%** (**19.00 → 6.13 ms**, 3-round median), and mixed-emoji scroll throughput more than doubled (**70 → 162.7 fps**).
- **Bounded UI Automation screen-reader access**: Documents above 256 KiB now expose a bounded 64 KiB read-only window centered on the active caret/selection instead of an empty string, and tab switches immediately invalidate stale `ITextRangeProvider` instances across all tabs (including Untitled tabs).

## 0.3.0-beta

Blood is now the default editor, with a DirectWrite/Direct2D viewport. Launch `NotepadBlood.exe --richedit` to use the fallback.

- **Single portable executable under 1 MiB** (`0` bundled DLLs): ZIP layout remains `NotepadBlood.exe` + `LICENSE` with matching `SHA256SUMS`.
- **Piece-tree buffer & editing engine (`engine/`, zero platform dependencies)**: AVL piece tree with SIMD line-break indexing, O(1) dead-chunk reclamation, UAX #29 grapheme navigation, atomic multi-cursor transactions, memory-bounded undo/redo, streaming 64 KiB-window literal search/replace, and incremental line-state highlighting for Blood, TypeScript, JavaScript, Python, Go, Rust, JSON and SQL.
- **DirectWrite / Direct2D viewport (`native/viewport.cpp`)**: pre-draw syntax brushes with crisp ClearType text in Light and Dark themes across 96–192 DPI, line-number gutter, current-line highlight, bracket boxes, match highlights, IMM32 IME composition, and Windows UI Automation (`IRawElementProviderSimple`, `IValueProvider`, `ITextProvider`, `ITextRangeProvider`).
- **Measured performance vs RichEdit** (see [Phase 9 paired benchmarks](docs/benchmark.md#blood-editor-engine-vs-richedit-phase-9-paired-results)):
  - 1 MiB startup: **78.6 ms** (vs 380.0 ms, 4.8× faster); 10 MiB: **88.9 ms** (vs 2.85 s, 32×); 100 MiB: **267.1 ms** (vs 30.91 s, 116×, 139.4 vs 338.2 MiB working set); 500 MiB: **1.49 s**.
  - Typing and scrolling probes now wait for a changed document revision or scroll position and a completed paint. See the updated measurements in the benchmark report.
  - Known trade-off: blank working set is **30.4 MiB** (vs 19.1 MiB for RichEdit) due to Direct2D/DirectWrite/DXGI initialization.

### Editor fixes

- Saving and recovery preserve selected text during IME composition. Failed clipboard operations leave the selection intact. Undo restores the saved state while keeping recovered drafts and pending file format changes dirty.
- Navigation reveals the caret across wrapped rows and long lines. Alt+Shift+drag selects grapheme columns. Whole-word replacement respects combining marks. Find Next and Previous use bounded memory.
- Syntax highlighting discards shifted line states after newline edits and reapplies colors after layout eviction.
- UI Automation handles long and empty replacements and clears the shared snapshot when switching to a large file. Release and smoke tests isolate custom profiles.

### Switching backends

Close the running window before switching. Both backends share the standard `%LOCALAPPDATA%\NotepadBlood\session.json` and preserve drafts when switching. Earlier preview profiles remain separate. See [engine and profile settings](docs/guide.md#blood-editor-engine).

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
