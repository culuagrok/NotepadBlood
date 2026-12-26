# NotepadGo to Blood

The source is the sibling `mygo-notepad` checkout. Keep its files and its session untouched.

## Windows port

- [x] Create a Blood 0.0.23 package and verify native linking with LLVM.
- [x] Port document encoding, newline detection, line edits, and Base64 text conversion.
- [x] Implement tab state, recently closed notes, and atomic session checkpoints.
- [x] Port the bounded three-way text merge and test conflicts.
- [x] Connect the native editor, tabs, dialogs, keyboard shortcuts and view controls.
- [x] Connect find, replace, quick open, navigation and the command palette.
- [x] Import NotepadGo sessions and unsaved backup text without changing the source.
- [x] Build, run tests, smoke-test the Windows editor and document limitations.
- [x] Add live split Markdown preview, seven themes, paper and compact sticky modes.
- [x] Support 20 legacy encodings and check for lossy saves.

## Added Windows features

- [x] Regular expression search and replace, selection limits, Find All, recursive folder search and multi-cursor editing.
- [x] Syntax coloring, fonts, custom colors, editable keyboard shortcuts and background images.
- [x] Separate windows and sticky notes with independent draft recovery. Move tabs by menu or drag.
- [x] Render supported Mermaid diagrams and LaTeX formulas offline in split preview.
- [x] Tracker actions, dates, calendar, opt-in reminders and peak-hours display.
- [x] UTF-7 and ISO-2022-JP save, reload and session import.
- [x] Docked Find and Replace panel with live counts and highlights, themed window chrome, menus and dialogs, a System theme and a command palette with recent commands.
- [x] Compact window from the 1-row mockup: title, menus and tabs in one 36-pixel strip, a one-row Find and Replace dock, a clickable 24-pixel status bar and an optional menu bar.
- [x] Portable Windows ZIP and optional checks for signed builds in a local folder.

## Remaining differences from NotepadGo

- [ ] Line numbers, current-line highlight, outline sidebar and colored sticky notes with icons.
- [ ] Cross-window search and Quick Open including recent and nearby files.
- [ ] Live Markdown editing, step 1: style the text in the editor as NotepadGo does. Show large headings, bold, italic and code, hide the marks except on lines with a caret, and make checkboxes clickable. Put this on Ctrl+Shift+V and keep the split view as its own command.
  - RichEdit runs in plain-text mode (`TM_PLAINTEXT` in `np_add`), which allows one format per document, so this needs rich-text mode.
  - Keep styling out of undo and the unsaved marker, paste as plain text, save the same text, and stay fast on large files.
  - Reference: `internal/app/livepreview.go` in the `mygo-notepad` checkout.
- [ ] Live Markdown editing, step 2: draw tables, pictures, math, diagrams and tracker cards in place of their source, and click to edit. RichEdit cannot replace text with drawn content, so decide first between overlays and a custom editor control.
- [ ] Draggable tracker cards, inline row management and reminder snooze.
- [ ] Per-note backgrounds, SVG background input, drag placement, paper ruling styles and bundled handwriting fonts.
- [ ] Restore window positions and closed-tab undo stacks. Import Go preferences, layout and alert history.
- [ ] Sign the released executable and let the app check GitHub for updates. Releases are published by hand for now.
- [ ] macOS and Linux ports.

## Performance

- [x] Compare startup time, working set, CPU time, shutdown and executable size against a freshly built NotepadGo release. See the [benchmark](benchmark.md).
- [x] Isolate the large-file startup bottleneck, stream Unicode into RichEdit and rerun the release benchmarks.
