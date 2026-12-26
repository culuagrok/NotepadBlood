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
| New window or new pinned note | Ctrl+Shift+N, Ctrl+Alt+Shift+N |
| Move tab to new window | Ctrl+Shift+M |
| Editor preferences | Ctrl+, |
| Add the next occurrence or select all occurrences | Ctrl+D, Alt+F3 |
| Add caret above or below | Ctrl+Alt+Up, Ctrl+Alt+Down |
| Select line or split selection into lines | Ctrl+L, Ctrl+Shift+L |
| Find by regular expression | Ctrl+Alt+F |
| Find or replace | Ctrl+F, Ctrl+H |
| Next or previous match | F3, Shift+F3 |
| Go to line | Ctrl+G |
| Search open tabs | Ctrl+Shift+F |
| Quick Open or command palette | Ctrl+P, Ctrl+Shift+P |
| Toggle Markdown preview or open heading list | Ctrl+Shift+V, Ctrl+Shift+O |
| Toggle sticky view or pin the window | Ctrl+Alt+N, Ctrl+Alt+T |
| Toggle Paper Mode or word wrap | Ctrl+Alt+P, Alt+Z |
| Toggle light and dark | Ctrl+Shift+D |
| Zoom in, out or reset | Ctrl+=, Ctrl+-, Ctrl+0 |

Use **Format** for selected text or the entire document when nothing is selected. Choose a save encoding separately from **Reload with legacy encoding**, which rereads a saved file from disk. Files open as marked Unicode or UTF-8 when valid, otherwise Windows-1252. The 20 legacy encodings include UTF-7 and ISO-2022-JP. Choose these explicitly for 7-bit files that otherwise look like ordinary ASCII. Saving refuses conversions that cannot round-trip the text.

**Insert** adds Markdown task, Kanban, account and subscription tables. The read-only preview supports headings, simple emphasis, lists, checkboxes, quotes, fenced code, rules and basic pipe tables. It does not fetch web content. Sticky mode compacts the current window. Click **Expand** to restore it.

## The window

One strip holds the title bar, the menus and the tabs. **Menu** opens every command, and so does Alt or F10. Alt with a letter goes straight to one menu, such as Alt+F for File. **View → Menu bar** adds a slim row with the menu names, and the choice is remembered. Drag the empty part of the strip to move the window and double-click it to maximize. Tabs shrink as you add more, then scroll with arrows.

Click **Wrap**, the encoding, the line ending or the zoom in the status bar to change it. Below 640 pixels the Menu and Find labels shorten to icons.

## Recovery and merging

The app keeps a separate plain-text session at `%LOCALAPPDATA%\NotepadBlood\session.json`. Every three seconds when changes are pending, and again on exit, it saves tab state and unsaved text. Dirty file tabs also keep the last saved text for merging. Protect this file as you would your notes. Clean tabs reopen from disk. The last 20 closed documents are recoverable until exit, without the native undo stack.

When a file has changed on disk, saving offers a merge for review, overwrite or cancel. The merge leaves the result unsaved. Review any sections marked `<<<<<<< yours` and `>>>>>>> on disk`, then save again.

## Search and multiple cursors

Ctrl+F or **Find** in the top strip opens one row above the status bar with both the Find and Replace fields. Narrow windows and sticky notes use two rows. Ctrl+H starts in the Replace field when a selection has filled in the search. Matches are highlighted and counted as you type. Enter goes to the next match, Shift+Enter to the previous one and Esc closes the panel.

- **.\*** (Alt+R) uses Windows ICU regular expressions. For example, find `ID-(\d+)` and replace with `item-$1`. Both `$1` and `\1` refer to the first capture.
- **Aa** (Alt+C) matches case and **" "** (Alt+W) matches whole words.
- **[ ]** limits the search to the selected text. Editing the text by hand turns the limit off.
- **↑↓** continues from the other end of the text. Turn it off to stop at the last match.
- **Find All** (Alt+Enter) makes the matches editable together. The button needs a window at least 900 pixels wide.

Counts stop at 100,000 matches and then show a plus sign.

The command palette (Ctrl+Shift+P) lists your last three commands first.

Alt+click adds or removes carets. Alt+Shift+drag makes a column. Type, delete, cut, copy or paste across the selections. A paste with one line per selection distributes the lines. Press Esc to return to one caret. Undo reverts a combined edit in one step.

**Search → Search folder** starts in the document folder. Change the path to search another tree. It uses current text for matching open tabs in this window. It skips hidden and system files, links, offline entries, dependency directories and files over 4 MiB. Disk search supports UTF-8 and BOM-marked UTF-16. Navigation lists show up to 500 results. Search open tabs and Quick Open operate within the current window.

## Windows and sticky notes

Use **File → Move tab to sticky note** to keep just one draft on top while continuing to edit other tabs. Drag a tab outside the frame or use **Move tab to new window** to detach it. Ctrl+Alt+N still compacts or expands the whole window. Ctrl+N inside a sticky note creates another note.

Each additional window has a `window-<number>.json` checkpoint alongside the main session. Opening the main window restores these too. Close all tabs in an extra window and exit with only the empty placeholder to retire that window. A second launch with file arguments opens those files separately.

## Appearance and Markdown

**View → Theme → System** follows the light or dark setting in Windows and is the default for new sessions. The window strip, menus, dialogs and scroll bars follow the theme. Dialog title bar colors need Windows 11; Windows 10 shows a light or dark title bar. Windows' own file, font and color pickers keep their stock look.

Open **File → Preferences** to set the font, size, page color and syntax highlighting. Highlighting follows the file extension. It reads the visible region with a short lookback, so long multiline constructs can lose context. Paper mode uses its own style. **File → Keyboard shortcuts** accepts a single chord per command. A blank entry removes the app binding. Built-in Windows text editing keys can still work. Settings are saved in `%LOCALAPPDATA%\NotepadBlood\preferences.ini` and other windows pick them up on their next launch.

**View → Background image** accepts local PNG, JPEG and GIF files up to 32 megapixels. A GIF uses its first frame. Choose placement, scale, repeat and opacity. Right-click the sticky title strip for the same controls. Normal, sticky and paper modes each remember a path. Paper settings take priority.

Use Ctrl+Shift+V for split preview. Put a diagram inside a fenced `mermaid` block. Use `$…$` or `\(…\)` for inline formulas and `$$…$$` or `\[…\]` on separate lines for display math. Pele supports a subset of Mermaid. MathJax and Pele are bundled locally. Keep WebView2Loader.dll beside the executable and install the Microsoft Edge WebView2 Runtime for image rendering. The native text preview remains available without it.

## Trackers

Insert a template, then use **Trackers → Manage trackers**. Select a row to complete or reopen a task, change a Kanban lane, mark account access, record payment or go to its source. Actions change the Markdown and support Undo. Edit the Markdown table to add or remove rows. Use dates such as `2026-12-28 09:30`. **Due calendar** filters the current note by date. **Insert → Peak hours** adds a schedule whose current rate appears in Manage trackers. Its CN holiday table covers 2026 and 2027.

Reminders start off. Choose a lead time under **Trackers → Reminders**. While the window runs, it checks its open tabs once a minute. Tasks and cards alert when due. Accounts and subscriptions can alert one, three or seven days early. Windows notification settings control visibility. Restarting clears the duplicate-alert history.

See [signed local updates](updates.md) and [remaining migration work](tasks.md).
