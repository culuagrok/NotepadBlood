# Phase 12 — Code editing

**Completed for v0.4.0** · [Engine roadmap](engine-plan.md) · [Previous phase](phase-11-stability-and-performance.md)

Built on the [Phase 11](phase-11-stability-and-performance.md) recovery tests, with zero external dependencies added (`0` bundled DLLs).

## Implementation order

| Step | Feature | Shipped shortcuts & status |
| --- | --- | --- |
| 1 | Duplicate and move lines | **Done** (`Alt+Up` / `Alt+Down` move lines; `Shift+Alt+Up` / `Shift+Alt+Down` duplicate lines; `Ctrl+D` preserved for select next occurrence). Deduplicates overlapping cursors, preserves final newline, restores text and selections in one undo. |
| 2 | Auto-close brackets and quotes | **Done** (`()`, `[]`, `{}`, `""`, `''`, `` `` ``). Wraps selected text, skips existing paired closers, deletes empty pairs together on Backspace, leaves active IME composition untouched. |
| 3 | Command palette (`Ctrl+Shift+P`) | **Done** (`native/palette.h`). Filters existing menu commands by name, displays shortcuts, respects disabled commands (including Blood-only commands disabled in RichEdit), and returns focus to the editor on Escape. |
| 4 | Quick file switcher (`Ctrl+P`) | **Done** (`native/palette.h`). Searches open tabs by name or path including untitled drafts, disambiguates duplicate filenames with full/parent paths, and cancels without changing active tab or caret. |
| 5 | Indentation guides and folding | **Done** (`engine/folding.blood` + Direct2D gutter chevrons/guides). Aligns guides with 4-column tab stops, handles nested blocks, wrapped lines, and boundary edits, reveals hidden matches on Find and Go to Line (`Ctrl+Shift+[` toggle fold, `Ctrl+Alt+[` fold all, `Ctrl+Shift+]` unfold all), and keeps saved text unchanged. |
| 6 | Regex find and replace | **Done** (`engine/regex.blood` + `Alt+R` `.*` toggle in Find bar, literal default). Supports `$0`/`$&`/`$1`–`$9`/`$$` substitutions, invalid expression reporting, zero-length matches, Unicode, bounded NFA step budget against catastrophic backtracking, and single-step undo of Replace All. |
| 7 | Word completion | **Done** (`engine/completion.blood` + `Ctrl+Space` + Direct2D caret-anchored overlay). Suggests document words ranked by exact case and proximity, suppresses during IME composition, accepts in one undoable edit (`Enter`/`Tab`), or dismisses (`Esc`) without changing text. |

## Verification

- [x] Add Blood tests for each text operation, including multiple selections, Unicode and undo/redo (`engine/phase12_tests.blood`, `app/integration.blood` — 93/93 passing).
- [x] Exercise keyboard focus, shortcut conflicts and rendering in native tests. Keep unsupported commands disabled in RichEdit (`native/tests/commands.c`, `native/tests/viewport.c`, `native/tests/input.c` — 6/6 passing).
- [x] Repeat forced-exit recovery with edited and folded documents. Reopen the drafts in both backends and compare the full text (`scripts/verify-recovery.ps1` Scenario 4, seed `20261226`, log `logs/recovery-verify-20261226-210550.json`).
- [x] Compare startup, typing latency, memory and executable size with Phase 11. Document any new dependency and its size impact (zero new dependencies; EXE grew +132.5 KiB from 1,009.00 KiB to 1,141.50 KiB; working set unchanged at 29.23 MiB blank / 38.18 MiB 1 MiB; first paint improved to 112.13 ms blank / 139.12 ms 1 MiB; mixed-emoji paint p95 6.85 ms at 164.3 scroll FPS; TypeScript paint p95 4.51 ms at 403.7 scroll FPS — see [benchmark.md](benchmark.md#phase-12-code-editing-v040-vs-phase-11-v031)).
- [x] Update the [editor guide](guide.md) with shipped shortcuts, settings and limitations. Run the [release checks](build.md) on the packaged build (`scripts/verify-release.ps1`: 638,131 B ZIP, 1,141.50 KiB EXE, v0.4.0, GUI, 0 DLLs).

Folder-wide search, project indexing and language-server integration remain separate follow-up proposals.
