# Building the editor engine in Blood

**Status — Phases 0–12 complete.** The [editor](guide.md) uses Blood by default and includes a RichEdit fallback via `--richedit`. v0.4.1 fixes problems found in a review of Phases 11 and 12. See the [v0.4.1 benchmarks](benchmark.md#v041--phase-11-and-12-fixes).

## Roadmap phases

| Plan | Target | Status | Goal |
| --- | --- | --- | --- |
| [Phase 11 — Stability and performance](phase-11-stability-and-performance.md) | v0.3.1 | Complete | Verified sustained crash recovery and file integrity; profiled startup/memory and optimized mixed-script rendering and bounded UIA access. |
| [Phase 12 — Code editing](phase-12-code-editing.md) | v0.4.0 | Complete | Added line move/duplicate, auto-close brackets/quotes, Command Palette, Quick File Switcher, indentation guides & folding, bounded regex search/replace, and word completion. |
| Regex search speed | Next | Proposed | Skip quickly to places where a match can start. Start from the [v0.4.1 search timings](benchmark.md#search) and keep every result identical. |

## Why build an engine?

Two problems in v0.2.0 guide the design.

- **Syntax colors are hard to see.** The renderer tries to recolor pixels after RichEdit draws text. In the README TypeScript example, ClearType left much of each glyph unchanged. Apply colors to text ranges before drawing, then test the rendered result as well as token recognition.
- **Large files take too long to open.** The [100 MiB mixed-language trial](benchmark.md#single-window-code-editor) took 31.71 seconds. Today the app holds UTF-8 text, loads a UTF-16 copy into RichEdit and reads the editor back for recovery. Give each document one authoritative buffer and measure how soon the user can edit it.

Keep the compact window, tabs, plain-text files and automatic draft recovery. Markdown rendering, trackers, reminders, embedded browsers and background services stay outside the engine.

## Repository decision

Use a development branch named `engine/blood-core`. Keep `main` available for v0.2.x fixes. A single repository lets one change update the engine, its Windows adapter and the tests that exercise both. A Blood workspace gives the library its own package and tests.

### Proposed workspace

```text
NotepadBlood/
├── workspace.blood
├── engine/                  Portable Blood library
│   ├── package.blood
│   ├── buffer.blood         Piece tree and range operations
│   ├── lines.blood          Line index and position conversions
│   ├── cursor.blood
│   ├── selection.blood
│   ├── history.blood
│   ├── search.blood
│   ├── syntax.blood
│   ├── languages/           Tokenizers and language tests
│   ├── viewport.blood
│   └── layout.blood
├── app/                     Blood application and document lifecycle
│   ├── package.blood
│   ├── main.blood
│   ├── events.blood
│   ├── document.blood
│   └── session.blood
├── native/                  Win32 host, input and drawing
├── benchmarks/              Workloads and fixture generators
├── scripts/
├── assets/
└── docs/
```

Consider a separate repository when a second application needs the engine, its API has stabilized and independent releases would benefit both consumers. Keep the library free of application and Windows dependencies from day one.

## Ownership and interfaces

| Layer | Owns | Interface |
| --- | --- | --- |
| Blood engine | Text, line index, selections, transactions, undo, search, syntax state and visible ranges | Accept editing commands and return changed ranges, text slices and style spans. Run tests without Win32 or a filesystem. |
| Blood application | Tabs, paths, encodings, line endings, conflict checks, atomic saves and sessions | Create a buffer from decoded text. Read a consistent document revision for saving or recovery. |
| Windows adapter | Window chrome, keyboard and mouse events, clipboard, input method composition, accessibility, font shaping and drawing | Translate input to commands. Return measured positions and draw visible text using DirectWrite and Direct2D. |

During migration, put RichEdit and the new engine behind the same application commands. Choose the backend at startup and use a separate test profile for the experimental build. Each tab has one editable buffer. Avoid synchronizing two live copies of a document.

## Engine design

### Text buffer and positions

Start with a **piece tree**. Keep the original UTF-8 text immutable and append edits to separate chunks. Each piece refers to a byte range in one chunk. A balanced tree stores the byte length and line-break count of each subtree.

For example, inserting `Blood ` into `Hello World` creates three pieces.

| Source | Byte range, end excluded | Text |
| --- | --- | --- |
| Original | 0–6 | `Hello ` |
| Added | 0–6 | `Blood ` |
| Original | 6–11 | `World` |

Use LF internally. Preserve the file encoding and preferred line ending in the application. Index line starts inside chunks so locating a line in a large original piece does not require scanning from byte zero. Merge adjacent pieces that reference contiguous text in the same chunk.

Use UTF-8 byte offsets and half-open ranges for edits. Reject invalid ranges before changing the tree. Keep byte offsets, logical lines, visual rows and UTF-16 positions distinct. Convert visible text to UTF-16 at the Windows boundary and test round trips. Cursor movement and deletion must respect user-perceived characters, including combining marks and joined emoji.

### Editing and history

Resolve all selections against the same document revision. Merge overlapping ranges, define the order of coincident insertions and apply edits from the end of the document. Record text changes and selections together so one Undo restores the full multi-cursor edit. Bound retained history by memory use and measure fragmentation after long editing sessions.

### Highlighting and drawing

Cache tokenizer state at line boundaries. After an edit, restart at the nearest valid state and continue until unchanged text has the same incoming state as before. Prioritize visible lines, bound work on long lines and resume unfinished work without blocking input. Test multiline strings and comments that start above the viewport.

Pass style spans to [DirectWrite text layouts](https://learn.microsoft.com/en-us/windows/win32/api/dwrite/nn-dwrite-idwritetextlayout) and draw with Direct2D. Cache visible layouts by text revision, width, font, zoom and DPI. Use the same measurements for hit testing, caret placement and selection rectangles. Check font fallback, scrolling, resizing and software rendering.

## Delivery plan

Use a separate, reviewable commit for each phase. Record the tests and measurements with the change.

| Phase | Work | Evidence required to move on |
| --- | --- | --- |
| 0. Foundation | Record the v0.2.0 baseline. Create the workspace, move the app and update build paths, native linking and version stamping. | The RichEdit app still builds, passes the Blood, native and smoke suites, and produces the same release layout. |
| 1. Buffer | Implement UTF-8 range reads, insertion, deletion, replacement, line lookup and tree validation. | Randomized edits agree with a reference string. Local edits avoid copying the full document. Record time, memory and allocations. |
| 2. Editing | Add cursor movement, selections, transactions, undo and redo. | Replay edit sequences forward and backward with identical text and selections. |
| 3. Rendering | Build a read-only Windows viewport with wrapping, zoom, scrolling and styled text. | Verify glyphs, colors and hit testing in both themes at multiple DPI settings. |
| 4. Input | Add keyboard, mouse, clipboard, IME composition and accessibility. | Verify Vietnamese input, composition cancellation, emoji deletion, keyboard navigation and screen-reader access. |
| 5. Integration | Connect tabs, file operations, conflict prompts and recovery. | Round-trip supported encodings and line endings. Recover drafts after forced exit and reopen them with the fallback build. |
| 6. Syntax | Add incremental highlighting for Blood, TypeScript, JavaScript, Python, Go, Rust, JSON and SQL. | Compare incremental output with a full scan. Check visible colors with highlighting on and off, including the README example. |
| 7. Code editing | Restore multiple cursors and column selections. Add line numbers, current-line highlighting, indentation and bracket matching. | Verify distributed paste, overlapping selections, grouped undo and wrapped lines. |
| 8. Search | Connect literal Find, Replace, Replace All, match highlighting and Go to Line. | Test matches across piece boundaries, Unicode text, whole words and single-step undo of Replace All. |
| 9. Performance | Profile loading, indexing, drawing, typing and recovery under sustained edits. | Publish paired results against RichEdit and explain regressions or missed targets. |
| 10. Release | Update the guide, screenshots, migration notes and release checks. | Verify the portable ZIP in a clean profile and rehearse rollback before switching the default. |

**First decision point after phase 1.** Review correctness, memory use and the cost of edits at the beginning, middle and end of large buffers. Adjust storage here if local edits still require full-document copies. Keep production editing behavior unchanged during these first two phases.

## Performance targets

These are proposed goals. The starting values come from the [v0.2.0 benchmark runs](benchmark.md#single-window-code-editor). The larger sizes and typing figures are single diagnostic runs.

| Metric | RichEdit baseline | Engine goal |
| --- | ---: | ---: |
| Executable size | 681 KiB | ≤ 2 MiB |
| Blank startup | 72.04 ms | ≤ 60 ms |
| Blank working set | 18.49 MiB | ≤ 20 MiB |
| Open 1 MiB | 367.77 ms | ≤ 80 ms |
| Open 10 MiB | 2.99 s | ≤ 250 ms |
| Open 100 MiB | 31.71 s | ≤ 2 s |
| Character handling, 95th percentile | 2.55 ms | ≤ 2 ms |
| Scrolling | Unmeasured | ≥ 60 FPS on the test machine |
| Bundled DLLs | 0 | 0 |

Keep the [existing benchmark method](benchmark-method.md) for direct comparisons. Its readiness probe checks window responsiveness. Add separate measurements for first painted text, first successful edit, complete indexing and input-to-paint latency. Report peak memory, idle CPU and the longest pause during recovery alongside medians.

## Verification and rollout

- Run `blood check` and `blood test` after edits. Use `blood bench` for buffer operations and `blood profile` to locate allocations and copies. Follow the [Windows build guide](build.md) for native tests and smoke checks.
- Exercise 1, 10, 100 and 500 MiB inputs, minified single-line files, mixed scripts, many tabs and repeated edits. Keep generated fixtures outside Blood source discovery.
- The v0.3.0 beta starts with Blood. Verify the default viewport, the RichEdit fallback and draft recovery in both directions on the packaged build.
- Consider folding, indentation guides, a minimap, symbol navigation, completion and optional language-server integration for v0.4.x and later. Reserve v1.0 for a stable editor with documented performance and recovery behavior.
