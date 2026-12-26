# Notepad Blood guide

## Bring over existing notes

Choose **File → Import NotepadGo session** and select the old `Session\session.json`. Keep its neighboring `backup` folder in place. The importer reads v1 and v2 sessions, combines windows into tabs and leaves the source session alone. It can reopen local files named by the session, so select a trusted session.

Edited notes come from the old backups. If the original file is missing, has changed, or cannot be matched safely, the backup opens as an unsaved document. Save it to a new path. Unreadable clean files and missing backups are skipped. Check your imported tabs before retiring the old application. Custom untitled names, window layout, history, reminders and preferences are not imported.

## Editing

| Action | Shortcut |
| --- | --- |
| New, open, save or close a tab | Ctrl+N, Ctrl+O, Ctrl+S, Ctrl+W |
| Save As or Save All | Ctrl+Shift+S, Ctrl+Alt+S |
| Next or previous tab | Ctrl+Tab, Ctrl+Shift+Tab |
| Reopen a closed tab | Ctrl+Shift+T |
| Editor preferences | Ctrl+, |
| Add the next occurrence or select all occurrences | Ctrl+D, Alt+F3 |
| Add caret above or below | Ctrl+Alt+Up, Ctrl+Alt+Down |
| Select line or split selection into lines | Ctrl+L, Ctrl+Shift+L |
| Find or replace | Ctrl+F, Ctrl+H |
| Next or previous match | F3, Shift+F3 |
| Go to line | Ctrl+G |
| Always on top or word wrap | Ctrl+Alt+T, Alt+Z |
| Toggle light and dark | Ctrl+Shift+D |
| Zoom in, out or reset | Ctrl+=, Ctrl+-, Ctrl+0 |

Open **View → File format** for line endings and encoding. Choose a save encoding separately from **Reload with legacy encoding**, which rereads a saved file from disk. Files open as marked Unicode or UTF-8 when valid, otherwise Windows-1252. The 20 legacy encodings include UTF-7 and ISO-2022-JP. Choose these explicitly for 7-bit files that otherwise look like ordinary ASCII. Saving refuses conversions that cannot round-trip the text.

## The window

One strip holds the title bar, the menus and the tabs. **Menu** opens every command, and so does Alt or F10. Alt with a letter goes straight to one menu, such as Alt+F for File. **View → Menu bar** adds a slim row with the menu names, and the choice is remembered. Drag the empty part of the strip to move the window and double-click it to maximize. Tabs shrink as you add more, then scroll with arrows.

Click **Wrap**, the encoding, the line ending or the zoom in the status bar to change it. Below 640 pixels the Menu and Find labels shorten to icons.

## Draft recovery

The app keeps a separate plain-text session at `%LOCALAPPDATA%\NotepadBlood\session.json`. Every three seconds when changes are pending, and again on exit, it saves tab state and unsaved text. Protect this file as you would your notes. Clean tabs reopen from disk. Reopen Closed Tab keeps up to 20 documents and 16 MiB of text until exit. The most recently closed tab is kept even if it alone exceeds the size limit. Reopening starts with a fresh undo stack.

If a file changes on disk, saving asks before overwriting it. Choose **No**, then **Save As** to keep both versions.

One window holds all tabs. Launching the app with more file paths opens those files in the existing window. On upgrade, old window checkpoints are recovered as tabs. Conflicting drafts become untitled. The old files remain untouched and their IDs are recorded in the main checkpoint to avoid importing twice. Close the previous version before upgrading.

## Syntax highlighting

**File → Preferences** sets the font, size and syntax highlighting. Highlighting follows the file extension, including Blood, C, Python, Go, JavaScript, TypeScript, JSON and SQL. It reads the visible area with a short lookback, so long multiline constructs can lose context. Colors do not change the file or undo history. **View → Theme** follows Windows by default and also offers Light and Dark.

## Search and multiple cursors

Ctrl+F or **Find** in the top strip opens one row above the status bar with both the Find and Replace fields. Narrow windows use two rows. Ctrl+H starts in the Replace field when a selection has filled in the search. Literal matches are highlighted and counted as you type. Enter goes to the next match, Shift+Enter to the previous one and Esc closes the panel.

- **Aa** (Alt+C) matches case and **" "** (Alt+W) matches whole words.
- **↑↓** continues from the other end of the text. Turn it off to stop at the last match.
- **Find All** (Alt+Enter) makes the matches editable together. The button needs a window at least 900 pixels wide.

Counts stop at 100,000 matches and then show a plus sign.

Alt+click adds or removes carets. Alt+Shift+drag makes a column. Type, delete, cut, copy or paste across the selections. A paste with one line per selection distributes the lines. Press Esc to return to one caret. Undo reverts a combined edit in one step.

## Blood editor engine (opt-in)

The single `NotepadBlood.exe` binary includes both the default RichEdit backend and the new Blood editor engine (`engine/` + DirectWrite/Direct2D viewport).

- **Enable**: start with `NotepadBlood.exe --engine` or set `NOTEPAD_BLOOD_ENGINE=blood`.
- **Fallback / rollback**: omit `--engine`, pass `--richedit`, or clear `NOTEPAD_BLOOD_ENGINE`.
- **Profile isolation**: the Blood engine stores its checkpoint in `%LOCALAPPDATA%\NotepadBlood-Engine\session.json` (override with `NOTEPAD_BLOOD_PROFILE`). Both backends read and write the exact same `session.json` schema, so copying `session.json` between `%LOCALAPPDATA%\NotepadBlood` and `%LOCALAPPDATA%\NotepadBlood-Engine` migrates or rolls back open tabs and unsaved drafts losslessly.
- **What is new in `--engine`**:
  - Piece-tree text buffer (opens 100 MiB files in ~267 ms and 500 MiB files in ~1.5 s with local edits under 1 µs).
  - Pre-draw DirectWrite syntax brushes (crisp ClearType colors without post-paint recoloring) with incremental line-state caching across multiline comments and strings for Blood, TypeScript, JavaScript, Python, Go, Rust, JSON and SQL.
  - Line-number gutter, current-line highlight, matching bracket boxes, auto-indent, block indent/outdent (`Tab` / `Shift+Tab`), multi-cursor editing, and streaming literal search/replace with single-step undo of Replace All.
  - Full IMM32 input method composition (Vietnamese, CJK), grapheme-aware emoji deletion, and Windows UI Automation screen-reader support.
