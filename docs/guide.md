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

Use **Format** for selected text or the entire document when nothing is selected. Choose a save encoding separately from **Reload with legacy encoding**, which rereads a saved file from disk. Files open as marked Unicode or UTF-8 when valid, otherwise Windows-1252. The 18 legacy options use installed Windows code pages. Saving refuses conversions that cannot round-trip the text.

**Insert** adds Markdown task, Kanban, account and subscription tables. The read-only preview supports headings, simple emphasis, lists, checkboxes, quotes, fenced code, rules and basic pipe tables. It does not fetch web content. Sticky mode compacts the current window. Click **Expand** to restore it.

## Recovery and merging

The app keeps a separate plain-text session at `%LOCALAPPDATA%\NotepadBlood\session.json`. Every three seconds when changes are pending, and again on exit, it saves tab state and unsaved text. Dirty file tabs also keep the last saved text for merging. Protect this file as you would your notes. Clean tabs reopen from disk. The last 20 closed documents are recoverable until exit, without the native undo stack.

When a file has changed on disk, saving offers a merge for review, overwrite or cancel. The merge leaves the result unsaved. Review any sections marked `<<<<<<< yours` and `>>>>>>> on disk`, then save again.

## Scope

This Windows port uses one window. Opening another instance brings the existing one forward. Use drag and drop or Ctrl+O to add files to that instance. Search is literal, with case and whole-word options. Quick Open covers open tabs, and navigation lists show up to 500 results. See [remaining migration work](tasks.md) for feature gaps.
