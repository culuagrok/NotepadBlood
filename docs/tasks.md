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
- [x] Support 18 Windows legacy code pages and check for lossy saves.

## Follow-up parity work

- [ ] Multi-cursor editing, regex search, directory search and keybinding preferences.
- [ ] Syntax coloring and inline Markdown, diagram and math rendering.
- [ ] Interactive trackers, reminders and calendars.
- [ ] Multiple windows, independent sticky notes, backgrounds and full appearance preferences.
- [ ] UTF-7 and ISO-2022-JP conversions, platform ports, packaging and updates.


## Performance

- [x] Compare startup time, working set, CPU time, shutdown and executable size against a freshly built NotepadGo release. See the [benchmark](benchmark.md).
- [ ] Profile the large-file startup regression, isolating decoding, normalization, UTF-16 conversion, insertion and wrap layout.
