# Phase 11 — Stability and performance

**Completed for v0.3.1** · [Engine roadmap](engine-plan.md) · [Next phase](phase-12-code-editing.md)

Start with draft recovery. The [editor guide](guide.md#draft-recovery) describes a three-second checkpoint interval. A crash can lose edits made since the last successful checkpoint. The test should distinguish those edits from text that was already saved.

## Work and acceptance criteria

- [x] **P0 — Verify recovery under sustained editing.** Added seeded live-process verification in `scripts/verify-recovery.ps1` (seed `20261226`) and deterministic multi-tab Blood integration tests in `app/integration.blood`. Forced exits before, during (3 trials at 2930/3010/3090 ms across the 3 s timer boundary), and after checkpoints all recovered complete checkpoints cleanly in both Blood and `--richedit`, with zero truncated drafts and zero uncommitted IME text.
- [x] **P0 — Verify file integrity.** Added round-trip tests in `app/integration.blood` for Vietnamese, ZWJ/flag emoji, empty lines, missing trailing newlines, and 21 KiB lines across UTF-8, UTF-8 BOM, UTF-16 LE, UTF-16 BE, GB18030, UTF-7, and Windows-1258 with CRLF/LF/CR. Verified failed saves (lossy encoding refusal and invalid parent path) preserve original disk bytes and unsaved edits, and external disk changes trigger fingerprint conflict detection while keeping Save As available.
- [x] **P1 — Profile startup and memory.** Instrumented `NP_OBSERVE_FRAME` with `QueryPerformanceCounter` phase timers (`window_ms`, `gfx_ms`, `first_paint_draw_ms`), deferred DirectWrite/Direct2D factory & text-format creation out of `np_vp_create`, eliminated redundant startup text-format rebuilds and INI syscalls on empty profiles, and replaced hardware D3D11/DXGI `ID2D1HwndRenderTarget` with a retained 32-bit DIB + software `ID2D1DCRenderTarget`. Rechecked first-edit latency (`3.64 ms` TS, `9.23 ms` mixed-emoji).
- [x] **P1 — Profile mixed-script rendering.** Implemented per-band `BindDC` dirty-line redraws, pixel-snapped vertical layout/scroll positions, and top-down DIB `memmove` scroll-blits with immediate `UpdateWindow` presentation. Added pixel-exact incremental-vs-full redraw verification and 50%–300% multi-zoom mixed-script caret/hit-test verification in `native/tests/viewport.c`.
- [x] **P2 — Improve screen-reader access.** Added `Editor.accessible_bounded_snapshot` exposing full read-write text up to 256 KiB and a bounded 64 KiB read-only window centered on the caret for larger documents, plus `acc_doc_epoch` range invalidation on tab switches (including between Untitled tabs) verified in `engine/input_tests.blood` and `native/tests/input.c`.

## Performance goals

Repeated paired benchmarks on `v0.3.1` (`NotepadBlood.exe` 1,009.00 KiB, SHA-256 `05b6c8eb...` / final build in [benchmark.md](benchmark.md#phase-11-stability-and-performance-v031-repeated-results)):

| Metric | Phase 11 baseline (`v0.3.0`) | Proposed goal | Phase 11 result (`v0.3.1`) |
| --- | ---: | ---: | ---: |
| Blank startup ready, median (8 rounds) | 96.16 ms | ≤ 60 ms (stretch 50 ms) | 83.68 ms (first paint 126.72 ms, down from 192.70 ms) |
| Blank working set, median (8 rounds) | 32.74 MiB | ≤ 20 MiB | 29.21 MiB (−3.53 MiB) |
| Mixed-emoji input through paint, p95 | 19.00 ms (17.30 ms in Phase 9) | Reduce repeated-run baseline | **6.13 ms** median of 3 rounds (−67.7%) |
| Mixed-emoji scroll paints/s | 70.0 fps | Improve mixed-script scroll | **162.7 fps** median of 3 rounds (+132%) |

### Missed targets explained

- **Blank startup (83.68 ms median vs ≤ 60 ms goal)**: Improved by 12.5 ms (−13.0%) and cut first completed paint by 66.0 ms (−34.2%, 192.70 → 126.72 ms), beating RichEdit's paired ready median (97.05 ms). The remaining floor on this machine breaks down to ~36 ms OS process/DLL load, 15.52 ms Win32 frame/tab/viewport creation, 31.86 ms DirectWrite/Direct2D factory and brush init, and 4.75 ms first paint draw.
- **Blank working set (29.21 MiB vs ≤ 20 MiB goal)**: Eliminating the D3D11/DXGI hardware swapchain saved 3.53 MiB (and up to 6.5 MiB on peak rounds), leaving a fixed ~7.7 MiB delta above RichEdit (21.52 MiB) from `d2d1.dll`, `dwrite.dll`, `d3d10warp.dll`, and the 1040×740 32-bit retained back-buffer DIB (~3 MiB).

## Release evidence

- **Recovery harness** (`scripts/verify-recovery.ps1`, seed `20261226`, log `logs/recovery-verify-20261226-204931.json`): passed all 5 forced-exit checks (before checkpoint, 3 trials during the 3 s checkpoint window at 2930/3010/3090 ms, and after a 3-tab sustained editing checkpoint) with identical Blood and `--richedit` reopens and zero data loss.
- **Verification suite**: 87/87 Blood tests (`blood test`), 6/6 native tests (`scripts/test-native.ps1`), RichEdit & Blood smoke tests (`scripts/smoke.ps1`, `scripts/smoke-engine.ps1`), and portable ZIP check (`scripts/verify-release.ps1`: 572,815 B ZIP, 1,009.00 KiB EXE, v0.3.1, GUI subsystem, 0 bundled DLLs).
