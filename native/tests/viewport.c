// Native DirectWrite + Direct2D read-only viewport verification:
// verifies glyphs, pre-draw syntax colors in both themes, multiple DPIs (96/144/192),
// word wrapping, zoom, scrolling, unified hit testing, caret & selection rects,
// font fallback (Latin/Vietnamese/CJK/Korean/Arabic/Emoji), layout caching, and HWND + software rendering.
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "../viewport.h"

extern float np_vp_take_wheel_ffi(uint64_t handle);

typedef struct PixelStats {
    int non_bg;
    int target_colored;
    int min_y;
    int max_y;
} PixelStats;

static int rgb_dist_sq(int r1, int g1, int b1, int r2, int g2, int b2) {
    int dr = r1 - r2, dg = g1 - g2, db = b1 - b2;
    return dr * dr + dg * dg + db * db;
}

// Inspect pixels inside a DIP rectangle converted to physical pixels at `dpi`.
// Counts pixels significantly differing from `bg_rgb` and pixels clearly tinted toward `want_rgb`
// (closer to the blend segment bg->want than bg->ink, with strong chroma toward want_rgb).
static PixelStats inspect_rect(const uint32_t *bgra, uint32_t w, uint32_t h,
                               NpRectF dip_rect, uint32_t dpi,
                               uint32_t bg_rgb, uint32_t ink_rgb, uint32_t want_rgb) {
    PixelStats st = { 0, 0, (int)h, -1 };
    float scale = (float)dpi / 96.0f;
    int x0 = (int)floorf(dip_rect.left * scale) - 1;
    int y0 = (int)floorf(dip_rect.top * scale) - 1;
    int x1 = (int)ceilf(dip_rect.right * scale) + 1;
    int y1 = (int)ceilf(dip_rect.bottom * scale) + 1;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (int)w) x1 = (int)w;
    if (y1 > (int)h) y1 = (int)h;

    int br = (bg_rgb >> 16) & 0xFF, bg = (bg_rgb >> 8) & 0xFF, bb = bg_rgb & 0xFF;
    int ir = (ink_rgb >> 16) & 0xFF, ig = (ink_rgb >> 8) & 0xFF, ib = ink_rgb & 0xFF;
    int wr = (want_rgb >> 16) & 0xFF, wg = (want_rgb >> 8) & 0xFF, wb = want_rgb & 0xFF;

    for (int y = y0; y < y1; ++y) {
        const uint32_t *row = bgra + (size_t)y * (size_t)w;
        for (int x = x0; x < x1; ++x) {
            uint32_t px = row[x];
            int pb = (px) & 0xFF;
            int pg = (px >> 8) & 0xFF;
            int pr = (px >> 16) & 0xFF;
            int d_bg = rgb_dist_sq(pr, pg, pb, br, bg, bb);
            if (d_bg > 400) {
                st.non_bg++;
                if (y < st.min_y) st.min_y = y;
                if (y > st.max_y) st.max_y = y;
                // Check strong color match along bg -> want vs bg -> ink.
                int d_want = rgb_dist_sq(pr, pg, pb, wr, wg, wb);
                int d_ink = rgb_dist_sq(pr, pg, pb, ir, ig, ib);
                if (d_want < d_ink && d_want < d_bg) {
                    st.target_colored++;
                }
            }
        }
    }
    return st;
}

static void verify_themes_colors_and_dpi(void) {
    // Representative TypeScript/Blood-style line with Keyword, Key, String (Vietnamese+Emoji), Number, Comment.
    const wchar_t *line0 = L"const msg = \"H\u1ed9i An \U0001f4dd\"; // 42";
    // Offsets in UTF-16:
    // "const" -> 0..5 (Keyword)
    // "msg"   -> 6..9 (Key)
    // "\"Hội An 📝\"" -> 12..23 (len 11: " H ộ i ' ' A n ' ' \uD83D \uDCDD ")
    // "// 42" -> 25..30 (len 5: Comment)
    uint32_t len0 = (uint32_t)wcslen(line0);
    assert(len0 == 30);
    NpStyleSpan styles0[] = {
        { 0, 5, NP_STYLE_KEYWORD },
        { 6, 3, NP_STYLE_KEY },
        { 12, 11, NP_STYLE_STRING },
        { 25, 5, NP_STYLE_COMMENT },
    };
    const wchar_t *line1 = L"return 12345;";
    NpStyleSpan styles1[] = {
        { 0, 6, NP_STYLE_KEYWORD },
        { 7, 5, NP_STYLE_NUMBER },
    };
    NpLineInput lines[2] = {
        { 0, line0, len0, styles0, 4, NULL, 0, -1 },
        { 1, line1, (uint32_t)wcslen(line1), styles1, 2, NULL, 0, 6 },
    };

    const uint32_t dpis[3] = { 96, 144, 192 };
    int glyph_span_px[3] = { 0, 0, 0 };

    for (int dark = 0; dark <= 1; ++dark) {
        uint32_t bg_rgb  = dark ? 0x181a1f : 0xffffff;
        uint32_t ink_rgb = dark ? 0xeceff4 : 0x181a1f;
        uint32_t kw_rgb  = dark ? 0xd2a4ff : 0x7435b5;
        uint32_t str_rgb = dark ? 0xffb597 : 0xa53913;
        uint32_t num_rgb = dark ? 0x87c1ff : 0x0657bb;
        uint32_t cmt_rgb = dark ? 0x96cb94 : 0x257044;
        uint32_t key_rgb = dark ? 0x67dbda : 0x006877;

        for (int di = 0; di < 3; ++di) {
            uint32_t dpi = dpis[di];
            uint32_t w_px = (520 * dpi) / 96;
            uint32_t h_px = (120 * dpi) / 96;

            NpViewport *vp = np_vp_create(1);
            assert(vp != NULL);
            np_vp_set_style(vp, L"Consolas", 12.0f, 100, dpi, dark, 0);
            np_vp_set_viewport_size(vp, w_px, h_px);
            assert(np_vp_set_lines(vp, 1, lines, 2));

            uint32_t *pixels = (uint32_t *)calloc((size_t)w_px * (size_t)h_px, sizeof(uint32_t));
            assert(pixels != NULL);
            assert(np_vp_render_to_dib(vp, pixels, w_px, h_px));

            // Corner pixel must be exact theme page color.
            uint32_t corner = pixels[0] & 0x00FFFFFF;
            assert(corner == bg_rgb);

            // Check every syntax token renders visible colored pixels in BOTH Light and Dark themes!
            NpRectF r_kw, r_key, r_str, r_cmt, r_num;
            assert(np_vp_selection_rects(vp, 0, 0, 5, &r_kw, 1) == 1);
            assert(np_vp_selection_rects(vp, 0, 6, 3, &r_key, 1) == 1);
            assert(np_vp_selection_rects(vp, 0, 12, 11, &r_str, 1) == 1);
            assert(np_vp_selection_rects(vp, 0, 25, 5, &r_cmt, 1) == 1);
            assert(np_vp_selection_rects(vp, 1, 7, 5, &r_num, 1) == 1);

            PixelStats s_kw  = inspect_rect(pixels, w_px, h_px, r_kw,  dpi, bg_rgb, ink_rgb, kw_rgb);
            PixelStats s_key = inspect_rect(pixels, w_px, h_px, r_key, dpi, bg_rgb, ink_rgb, key_rgb);
            PixelStats s_str = inspect_rect(pixels, w_px, h_px, r_str, dpi, bg_rgb, ink_rgb, str_rgb);
            PixelStats s_cmt = inspect_rect(pixels, w_px, h_px, r_cmt, dpi, bg_rgb, ink_rgb, cmt_rgb);
            PixelStats s_num = inspect_rect(pixels, w_px, h_px, r_num, dpi, bg_rgb, ink_rgb, num_rgb);

            assert(s_kw.target_colored > 10);
            assert(s_key.target_colored > 6);
            assert(s_str.target_colored > 10);
            assert(s_cmt.target_colored > 8);
            assert(s_num.target_colored > 10);

            if (!dark) {
                glyph_span_px[di] = s_kw.max_y - s_kw.min_y + 1;
            }

            // Unified hit-test verification at every DPI: caret_rect -> hit_test round trip!
            uint32_t probe_cols[] = { 0, 3, 6, 12, 14, 20, 22, 25, 30 };
            for (size_t p = 0; p < sizeof(probe_cols) / sizeof(probe_cols[0]); ++p) {
                uint32_t col = probe_cols[p];
                NpCaretRect cr;
                assert(np_vp_caret_rect(vp, 0, col, &cr) && cr.valid);
                NpHitTest ht;
                // Click 0.5 DIP right of caret (or 0.5 DIP left at EOL) to land on exact cluster boundary.
                float probe_x = col < len0 ? (cr.x_dip + 0.5f) : (cr.x_dip + 4.0f);
                assert(np_vp_hit_test(vp, probe_x, cr.y_dip + cr.height_dip * 0.5f, &ht));
                assert(ht.line_index == 0);
                assert(ht.col_u16 == col);
                assert(ht.visual_row == 0);
            }

            // Clicking line 1 hits line 1!
            NpCaretRect cr1;
            assert(np_vp_caret_rect(vp, 1, 7, &cr1) && cr1.valid);
            NpHitTest ht1;
            assert(np_vp_hit_test(vp, cr1.x_dip + 0.5f, cr1.y_dip + cr1.height_dip * 0.5f, &ht1));
            assert(ht1.line_index == 1 && ht1.col_u16 == 7);

            // Sweeping across surrogate-pair emoji '📝' (UTF-16 units 20..22) must NEVER return 21!
            NpRectF emoji_r;
            assert(np_vp_selection_rects(vp, 0, 20, 2, &emoji_r, 1) == 1);
            for (int step = 0; step <= 8; ++step) {
                float sx = emoji_r.left + (emoji_r.right - emoji_r.left) * ((float)step / 8.0f);
                NpHitTest eht;
                assert(np_vp_hit_test(vp, sx, (emoji_r.top + emoji_r.bottom) * 0.5f, &eht));
                assert(eht.line_index == 0);
                assert(eht.col_u16 == 20 || eht.col_u16 == 22);
            }

            free(pixels);
            np_vp_destroy(vp);
        }
    }

    // Physical glyph height must scale monotonically across 96 -> 144 -> 192 DPI.
    assert(glyph_span_px[0] > 5);
    assert(glyph_span_px[1] > glyph_span_px[0]);
    assert(glyph_span_px[2] > glyph_span_px[1]);
}

static void verify_empty_lines_and_auto_rewrap(void) {
    const wchar_t *long_line =
        L"DirectWrite automatically rewraps existing visible lines whenever the viewport resizes cleanly.";
    NpLineInput lines[3] = {
        { 0, L"", 0, NULL, 0, NULL, 0, 0 },
        { 1, long_line, (uint32_t)wcslen(long_line), NULL, 0, NULL, 0, -1 },
        { 2, L"", 0, NULL, 0, NULL, 0, -1 },
    };

    // Test default (hardware with automatic software fallback) viewport as well.
    NpViewport *vp = np_vp_create(0);
    assert(vp != NULL);
    np_vp_set_style(vp, L"Consolas", 12.0f, 100, 96, 0, 1);
    np_vp_set_viewport_size(vp, 900, 240);
    assert(np_vp_set_lines(vp, 1, lines, 3));
    assert(np_vp_line_visual_rows(vp, 0) == 1);
    assert(np_vp_line_visual_rows(vp, 1) == 1);

    // Hit test & caret on empty line 0 must succeed at col 0.
    NpCaretRect empty_c;
    assert(np_vp_caret_rect(vp, 0, 0, &empty_c) && empty_c.valid);
    NpHitTest empty_h;
    assert(np_vp_hit_test(vp, empty_c.x_dip + 2.0f, empty_c.y_dip + empty_c.height_dip * 0.5f, &empty_h));
    assert(empty_h.line_index == 0 && empty_h.col_u16 == 0);

    // Narrowing viewport size automatically re-wraps line 1 without needing another np_vp_set_lines call!
    np_vp_set_viewport_size(vp, 180, 240);
    assert(np_vp_line_visual_rows(vp, 1) >= 3);

    // Widening viewport back collapses line 1 to 1 row automatically.
    np_vp_set_viewport_size(vp, 900, 240);
    assert(np_vp_line_visual_rows(vp, 1) == 1);

    np_vp_destroy(vp);
}

static void verify_wrap_zoom_scroll_and_cache(void) {
    const wchar_t *long_line =
        L"The quick brown fox jumps over the lazy dog while DirectWrite wraps long lines cleanly across multiple visual rows.";
    NpSelectionSpan sel = { 4, 80 };
    NpLineInput line = { 0, long_line, (uint32_t)wcslen(long_line), NULL, 0, &sel, 1, 50 };

    NpViewport *vp = np_vp_create(1);
    assert(vp != NULL);
    np_vp_set_style(vp, L"Consolas", 12.0f, 100, 96, 0, 1);
    np_vp_set_viewport_size(vp, 220, 200);
    assert(np_vp_set_lines(vp, 1, &line, 1));

    uint32_t rows_narrow = np_vp_line_visual_rows(vp, 0);
    float h_narrow = np_vp_line_height_dip(vp, 0);
    assert(rows_narrow >= 3);

    // Selection across wrapped rows returns multiple disjoint rectangles with increasing top.
    NpRectF rects[16];
    uint32_t nrects = np_vp_selection_rects(vp, 0, 4, 80, rects, 16);
    assert(nrects >= 2);
    for (uint32_t i = 1; i < nrects; ++i) {
        assert(rects[i].top > rects[i - 1].top);
    }

    // Hit-testing on wrapped row 2 lands on visual_row >= 1 with matching caret position!
    NpCaretRect c50;
    assert(np_vp_caret_rect(vp, 0, 50, &c50) && c50.valid);
    assert(c50.visual_row >= 1);
    NpHitTest h50;
    assert(np_vp_hit_test(vp, c50.x_dip + 0.5f, c50.y_dip + c50.height_dip * 0.5f, &h50));
    assert(h50.line_index == 0 && h50.col_u16 == 50 && h50.visual_row == c50.visual_row);

    // Cache hit on identical revision/style/width.
    NpViewportMetrics m1, m2;
    np_vp_metrics(vp, &m1);
    assert(np_vp_set_lines(vp, 1, &line, 1));
    np_vp_metrics(vp, &m2);
    assert(m2.cache_hits == m1.cache_hits + 1);
    assert(m2.cache_misses == m1.cache_misses);

    // Zoom 200% increases line height and misses cache cleanly.
    np_vp_set_style(vp, L"Consolas", 12.0f, 200, 96, 0, 1);
    assert(np_vp_set_lines(vp, 1, &line, 1));
    float h_zoom = np_vp_line_height_dip(vp, 0);
    assert(h_zoom > h_narrow * 1.8f);
    NpViewportMetrics m3;
    np_vp_metrics(vp, &m3);
    assert(m3.cache_misses == m2.cache_misses + 1);

    // Turning wrap OFF collapses back to 1 visual row and enables horizontal scroll.
    np_vp_set_style(vp, L"Consolas", 12.0f, 100, 96, 0, 0);
    assert(np_vp_set_lines(vp, 1, &line, 1));
    assert(np_vp_line_visual_rows(vp, 0) == 1);

    NpCaretRect before_scroll, after_scroll;
    assert(np_vp_caret_rect(vp, 0, 20, &before_scroll) && before_scroll.valid);
    np_vp_set_scroll(vp, 0.0f, 40.0f);
    float sy = 0.0f, sx = 0.0f;
    np_vp_get_scroll(vp, &sy, &sx);
    assert(fabsf(sx - 40.0f) < 0.01f);
    assert(np_vp_caret_rect(vp, 0, 20, &after_scroll) && after_scroll.valid);
    assert(fabsf((before_scroll.x_dip - after_scroll.x_dip) - 40.0f) < 0.01f);

    // Turning wrap back ON resets horizontal scroll to 0.
    np_vp_set_style(vp, L"Consolas", 12.0f, 100, 96, 0, 1);
    np_vp_get_scroll(vp, &sy, &sx);
    assert(sx == 0.0f);

    np_vp_destroy(vp);
}

static void verify_font_fallback_and_hwnd(void) {
    // Mixed scripts exercising DirectWrite font fallback: Latin, Vietnamese, CJK, Korean, Arabic, Emoji.
    const wchar_t *fallback = L"H\u1ed9i An \u4e2d\u6587 \uc548\ub155 \u0645\u0631\u062d\u0628\u0627 \U0001f4dd";
    NpLineInput lines[3] = {
        { 0, fallback, (uint32_t)wcslen(fallback), NULL, 0, NULL, 0, -1 },
        { 1, L"second line", 11, NULL, 0, NULL, 0, -1 },
        { 2, L"third line", 10, NULL, 0, NULL, 0, -1 },
    };

    NpViewport *vp = np_vp_create(1);
    assert(vp != NULL);
    np_vp_set_style(vp, L"Consolas", 12.0f, 100, 96, 1, 0);
    np_vp_set_viewport_size(vp, 480, 120);
    assert(np_vp_set_lines(vp, 1, lines, 3));

    uint32_t *pixels = (uint32_t *)calloc(480u * 120u, sizeof(uint32_t));
    assert(pixels != NULL);
    assert(np_vp_render_to_dib(vp, pixels, 480, 120));

    // Verify glyphs are actually rendered for the fallback line (non-background pixels across the line).
    NpRectF full_r;
    assert(np_vp_selection_rects(vp, 0, 0, (uint32_t)wcslen(fallback), &full_r, 1) == 1);
    PixelStats fs = inspect_rect(pixels, 480, 120, full_r, 96, 0x181a1f, 0x181a1f, 0xeceff4);
    assert(fs.non_bg > 80);
    free(pixels);

    // Live Win32 child HWND creation, resize, WM_MOUSEWHEEL scroll, render, and WM_PRINTCLIENT.
    HINSTANCE inst = GetModuleHandleW(NULL);
    HWND parent = CreateWindowW(L"STATIC", NULL, WS_POPUP, -3000, -3000, 420, 80, NULL, NULL, inst, NULL);
    assert(parent != NULL);
    HWND child = np_vp_create_window(vp, parent, 0, 0, 420, 40);
    assert(child != NULL);
    ShowWindow(parent, SW_SHOWNOACTIVATE);
    assert(np_vp_render_hwnd(vp));

    // Resize & wheel scroll vertically (content height > 40 DIPs with 3 lines).
    MoveWindow(child, 0, 0, 300, 32, TRUE);
    SendMessageW(child, WM_MOUSEWHEEL, MAKEWPARAM(0, -WHEEL_DELTA), 0);
    float sy = 0.0f, sx = 0.0f;
    np_vp_get_scroll(vp, &sy, &sx);
    assert(sy > 0.0f);

    // Touchpads send steps smaller than one pixel. They add up instead of being rounded away.
    for (int hosted = 0; hosted < 2; ++hosted) {
        np_vp_set_scroll(vp, 0.0f, 0.0f);
        np_vp_set_hosted(vp, hosted);
        float moved = 0.0f;
        for (int i = 0; i < 40; ++i) {
            SendMessageW(child, WM_MOUSEWHEEL, MAKEWPARAM(0, -1), 0);
            if (!hosted) continue;
            float step = np_vp_take_wheel_ffi((uint64_t)(uintptr_t)vp);
            assert(step == floorf(step)); // whole pixels at 96 DPI
            moved += step;
        }
        np_vp_set_hosted(vp, 0);
        if (!hosted) np_vp_get_scroll(vp, &moved, &sx);
        NpViewportMetrics wheel;
        np_vp_metrics(vp, &wheel);
        assert(fabsf(moved - wheel.line_height_dip) < 1.5f); // 40 of 120 units is one of three lines
    }

    // Verify WM_PRINTCLIENT renders to an offscreen DC cleanly.
    HDC screen = GetDC(NULL);
    HDC mem = CreateCompatibleDC(screen);
    if (screen) ReleaseDC(NULL, screen);
    HBITMAP bmp = CreateBitmap(300, 32, 1, 32, NULL);
    HGDIOBJ old = SelectObject(mem, bmp);
    SendMessageW(child, WM_PRINTCLIENT, (WPARAM)mem, PRF_CLIENT);
    COLORREF c0 = GetPixel(mem, 0, 0);
    assert(c0 == RGB(0x18, 0x1a, 0x1f));
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);

    np_vp_destroy(vp);
    DestroyWindow(parent);
}

static void verify_gutter_current_line_brackets_and_wrapped_carets(void) {
    const wchar_t *wrapped = L"fn wrap_test(a: [int]) { return (a[0] + 1234567890 + 9876543210); }";
    NpLineInput lines[2] = {
        { 0, wrapped, (uint32_t)wcslen(wrapped), NULL, 0, NULL, 0, 12 },
        { 1, L"second", 6, NULL, 0, NULL, 0, -1 },
    };
    NpViewport *vp = np_vp_create(1);
    assert(vp != NULL);
    np_vp_set_style(vp, L"Consolas", 12.0f, 100, 96, 1, 1);
    np_vp_set_chrome_options(vp, 1, 1, 250);
    np_vp_set_viewport_size(vp, 260, 140);
    assert(np_vp_gutter_width_dip(vp) > 24.0f);
    assert(np_vp_set_lines(vp, 1, lines, 2));
    assert(np_vp_line_visual_rows(vp, 0) >= 2);

    // Add multiple carets on wrapped line 0 + bracket highlight boxes on '(' and ')'.
    uint32_t carets[] = { 12, 45 };
    NpHighlightSpan hls[] = { { 12, 1, NP_HL_BRACKET }, { 21, 1, NP_HL_BRACKET } };
    assert(np_vp_set_line_extras(vp, 0, 1, carets, 2, hls, 2));

    // Caret & hit testing account for the gutter offset cleanly on wrapped rows!
    NpCaretRect c45;
    assert(np_vp_caret_rect(vp, 0, 45, &c45) && c45.valid);
    assert(c45.x_dip >= np_vp_gutter_width_dip(vp));
    assert(c45.visual_row >= 1);
    NpHitTest h45;
    assert(np_vp_hit_test(vp, c45.x_dip + 0.5f, c45.y_dip + c45.height_dip * 0.5f, &h45));
    assert(h45.line_index == 0 && h45.col_u16 == 45 && h45.visual_row == c45.visual_row);

    // Render to DIB and verify gutter background (#1f2229) vs page background (#181a1f).
    uint32_t *px = (uint32_t *)calloc(260u * 140u, sizeof(uint32_t));
    assert(px && np_vp_render_to_dib(vp, px, 260, 140));
    assert((px[0] & 0x00FFFFFF) == 0x1f2229);
    assert((px[139u * 260u + 259u] & 0x00FFFFFF) == 0x181a1f);
    free(px);
    np_vp_destroy(vp);
}

static void verify_evicted_layout_reapplies_colors(void) {
    NpViewport *vp = np_vp_create(1);
    assert(vp);
    np_vp_set_style(vp, L"Consolas", 12.0f, 100, 96, 1, 0);
    np_vp_set_viewport_size(vp, 180, 60);
    NpStyleSpan span = { 0, 5, NP_STYLE_KEYWORD };
    NpLineInput line = { 0, L"const", 5, &span, 1, NULL, 0, -1 };
    uint32_t before[180*60], after[180*60];
    for (int i = 0; i <= 256; ++i) {
        line.line_index = i;
        assert(np_vp_set_lines(vp, 1, &line, 1));
        if (i == 0 || i == 256) assert(np_vp_render_to_dib(vp, i == 0 ? before : after, 180, 60));
    }
    assert(!memcmp(before, after, sizeof(before)));
    np_vp_destroy(vp);
}

static void verify_mixed_script_zoom_levels(void) {
    // Mixed-script line: Latin + Vietnamese + CJK + Korean + Arabic + Emoji.
    const wchar_t *line0 = L"Hello H\u1ed9i An \u4e2d\u6587 \uc548\ub155 \U0001f4dd end";
    uint32_t len0 = (uint32_t)wcslen(line0);
    // Probe cluster boundaries: 0, 6 ('H' of Hội), 8 ('i'), 13 ('中'), 16 ('안'), 19 (before 📝), 21 (after 📝), len0.
    const uint32_t probes[] = { 0, 6, 8, 13, 16, 19, 21, len0 };
    const uint32_t zooms[] = { 50, 75, 100, 125, 150, 200, 300 };
    NpLineInput input = { 0, line0, len0, NULL, 0, NULL, 0, 0 };

    float prev_h = 0.0f;
    for (size_t zi = 0; zi < sizeof(zooms) / sizeof(zooms[0]); ++zi) {
        uint32_t z = zooms[zi];
        NpViewport *vp = np_vp_create(1);
        assert(vp != NULL);
        np_vp_set_style(vp, L"Consolas", 12.0f, z, 96, (int)(zi & 1), 0);
        np_vp_set_chrome_options(vp, 1, 1, 100);
        np_vp_set_viewport_size(vp, 1200, 160);
        assert(np_vp_set_lines(vp, 1, &input, 1));

        float lh = np_vp_line_height_dip(vp, 0);
        if (prev_h > 0.0f) assert(lh > prev_h);
        prev_h = lh;

        for (size_t pi = 0; pi < sizeof(probes) / sizeof(probes[0]); ++pi) {
            uint32_t col = probes[pi];
            NpCaretRect cr;
            assert(np_vp_caret_rect(vp, 0, col, &cr) && cr.valid);
            assert(cr.x_dip >= np_vp_gutter_width_dip(vp));
            NpHitTest ht;
            float px = col < len0 ? (cr.x_dip + 0.5f) : (cr.x_dip + 4.0f);
            assert(np_vp_hit_test(vp, px, cr.y_dip + cr.height_dip * 0.5f, &ht));
            assert(ht.line_index == 0);
            assert(ht.col_u16 == col);
        }

        // Surrogate-pair emoji (19..21) must never hit mid-surrogate (20) at any zoom!
        NpRectF er;
        assert(np_vp_selection_rects(vp, 0, 19, 2, &er, 1) == 1);
        for (int s = 0; s <= 6; ++s) {
            float sx = er.left + (er.right - er.left) * ((float)s / 6.0f);
            NpHitTest eht;
            assert(np_vp_hit_test(vp, sx, (er.top + er.bottom) * 0.5f, &eht));
            assert(eht.col_u16 == 19 || eht.col_u16 == 21);
        }
        np_vp_destroy(vp);
    }
}

static void verify_incremental_matches_full_redraw(void) {
    const uint32_t W = 480, H = 180;
    const wchar_t *texts[12] = {
        L"const a = \"H\u1ed9i An \U0001f4dd\"; // line 0",
        L"const b = \"H\u1ed9i An \U0001f4dd\"; // line 1",
        L"const c = \"H\u1ed9i An \U0001f4dd\"; // line 2",
        L"const d = \"H\u1ed9i An \U0001f4dd\"; // line 3",
        L"const e = \"H\u1ed9i An \U0001f4dd\"; // line 4",
        L"const f = \"H\u1ed9i An \U0001f4dd\"; // line 5",
        L"const g = \"H\u1ed9i An \U0001f4dd\"; // line 6",
        L"const h = \"H\u1ed9i An \U0001f4dd\"; // line 7",
        L"const i = \"H\u1ed9i An \U0001f4dd\"; // line 8",
        L"const j = \"H\u1ed9i An \U0001f4dd\"; // line 9",
        L"const k = \"H\u1ed9i An \U0001f4dd\"; // line 10",
        L"const l = \"H\u1ed9i An \U0001f4dd\"; // line 11",
    };
    NpStyleSpan sp[3] = {
        { 0, 5, NP_STYLE_KEYWORD },
        { 10, 11, NP_STYLE_STRING },
        { 23, 9, NP_STYLE_COMMENT },
    };
    NpLineInput lines[12];
    for (int i = 0; i < 12; ++i) {
        lines[i] = (NpLineInput){ (uint64_t)i, texts[i], (uint32_t)wcslen(texts[i]), sp, 3, NULL, 0, i == 0 ? 5 : -1 };
    }

    NpViewport *vp = np_vp_create(1);
    assert(vp != NULL);
    np_vp_set_style(vp, L"Consolas", 12.0f, 100, 96, 1, 0);
    np_vp_set_chrome_options(vp, 1, 1, 12);

    HINSTANCE inst = GetModuleHandleW(NULL);
    HWND parent = CreateWindowW(L"STATIC", NULL, WS_POPUP, -3000, -3000, (int)W, (int)H, NULL, NULL, inst, NULL);
    assert(parent != NULL);
    HWND child = np_vp_create_window(vp, parent, 0, 0, (int)W, (int)H);
    assert(child != NULL);
    ShowWindow(parent, SW_SHOWNOACTIVATE);

    uint32_t *full_px = (uint32_t *)calloc((size_t)W * H, sizeof(uint32_t));
    uint32_t *hwnd_px = (uint32_t *)calloc((size_t)W * H, sizeof(uint32_t));
    assert(full_px && hwnd_px);

    // 1. Initial full frame via HWND back buffer.
    assert(np_vp_set_lines(vp, 1, lines, 12));
    assert(np_vp_render_hwnd(vp));

    // 2. Single-line edit on line 0 (dirty-band incremental update).
    const wchar_t *edited0 = L"const a = \"EDITED \U0001f4dd\"; // line 0";
    lines[0].text = edited0;
    lines[0].text_len = (uint32_t)wcslen(edited0);
    lines[0].caret_u16 = 17;
    assert(np_vp_set_lines(vp, 2, lines, 12));
    assert(np_vp_render_hwnd(vp));

    // Compare retained back-buffer pixels directly against a clean full DIB render.
    assert(np_vp_render_to_dib(vp, full_px, W, H));
    assert(np_vp_copy_back_buffer(vp, hwnd_px, W, H));
    for (size_t p = 0; p < (size_t)W * H; ++p) {
        assert((hwnd_px[p] & 0x00FFFFFF) == (full_px[p] & 0x00FFFFFF));
    }

    // 3. Vertical scroll down (exercises DIB scroll-blit + exposed bottom band) and scroll back up.
    float step = np_vp_line_height_dip(vp, 0) * 2.0f;
    np_vp_set_scroll(vp, step, 0.0f);
    assert(np_vp_render_hwnd(vp));
    assert(np_vp_render_to_dib(vp, full_px, W, H));
    assert(np_vp_copy_back_buffer(vp, hwnd_px, W, H));
    for (size_t p = 0; p < (size_t)W * H; ++p) {
        assert((hwnd_px[p] & 0x00FFFFFF) == (full_px[p] & 0x00FFFFFF));
    }

    np_vp_set_scroll(vp, 0.0f, 0.0f);
    assert(np_vp_render_hwnd(vp));
    assert(np_vp_render_to_dib(vp, full_px, W, H));
    assert(np_vp_copy_back_buffer(vp, hwnd_px, W, H));
    for (size_t p = 0; p < (size_t)W * H; ++p) {
        assert((hwnd_px[p] & 0x00FFFFFF) == (full_px[p] & 0x00FFFFFF));
    }

    free(full_px);
    free(hwnd_px);
    np_vp_destroy(vp);
    DestroyWindow(parent);
}

static void verify_indent_guides_folds_and_completion_popup(void) {
    const uint32_t W = 420, H = 160;
    const wchar_t *l0 = L"fn demo() {";
    const wchar_t *l1 = L"        return calc";
    NpLineInput lines[2] = {
        { 0, l0, (uint32_t)wcslen(l0), NULL, 0, NULL, 0, -1 },
        { 1, l1, (uint32_t)wcslen(l1), NULL, 0, NULL, 0, 19 },
    };
    NpViewport *vp = np_vp_create(1);
    assert(vp != NULL);
    np_vp_set_style(vp, L"Consolas", 12.0f, 100, 96, 1, 0);
    np_vp_set_chrome_options(vp, 1, 1, 20);
    np_vp_set_viewport_size(vp, W, H);
    assert(np_vp_set_lines(vp, 1, lines, 2));
    np_vp_set_active_caret(vp, 1, 19);

    uint32_t *plain_px = (uint32_t *)calloc((size_t)W * H, sizeof(uint32_t));
    uint32_t *guided_px = (uint32_t *)calloc((size_t)W * H, sizeof(uint32_t));
    uint32_t *popup_px = (uint32_t *)calloc((size_t)W * H, sizeof(uint32_t));
    assert(plain_px && guided_px && popup_px);

    assert(np_vp_render_to_dib(vp, plain_px, W, H));
    assert(np_vp_set_line_guides_fold(vp, 0, 0, 2)); // collapsed fold marker + ellipsis badge
    assert(np_vp_set_line_guides_fold(vp, 1, 2, 0)); // 2 indentation guide bars
    assert(np_vp_render_to_dib(vp, guided_px, W, H));

    int diff_gf = 0;
    for (size_t i = 0; i < (size_t)W * H; ++i) if (plain_px[i] != guided_px[i]) diff_gf++;
    assert(diff_gf > 80);

    // Render completion popup overlay and verify visible pixels change!
    const wchar_t *items = L"calculateTax\ncalculateTotal";
    np_vp_set_completions(vp, items, (uint32_t)wcslen(items), 0);
    assert(np_vp_render_to_dib(vp, popup_px, W, H));
    int diff_pop = 0;
    for (size_t i = 0; i < (size_t)W * H; ++i) if (guided_px[i] != popup_px[i]) diff_pop++;
    assert(diff_pop > 500);

    free(plain_px);
    free(guided_px);
    free(popup_px);
    np_vp_destroy(vp);
}

static void verify_tabs_match_four_spaces(void) {
    const wchar_t *fonts[] = { L"Consolas", L"Segoe UI" };
    for (int f = 0; f < 2; ++f) {
        NpViewport *vp = np_vp_create(1);
        assert(vp != NULL);
        np_vp_set_style(vp, fonts[f], 12.0f, 100, 96, 0, 0);
        np_vp_set_viewport_size(vp, 600, 200);
        NpLineInput lines[2] = {
            { 0, L"\t\tx", 3, NULL, 0, NULL, 0, -1 },
            { 1, L"        x", 9, NULL, 0, NULL, 0, -1 },
        };
        assert(np_vp_set_lines(vp, 1, lines, 2));
        for (uint32_t level = 1; level <= 2; ++level) {
            NpCaretRect tab, spaces;
            assert(np_vp_caret_rect(vp, 0, level, &tab) && tab.valid);
            assert(np_vp_caret_rect(vp, 1, level * 4, &spaces) && spaces.valid);
            assert(fabsf(tab.x_dip - spaces.x_dip) < 0.1f);
        }
        np_vp_destroy(vp);
    }
}

int main(void) {
    verify_evicted_layout_reapplies_colors();
    verify_themes_colors_and_dpi();
    verify_empty_lines_and_auto_rewrap();
    verify_wrap_zoom_scroll_and_cache();
    verify_font_fallback_and_hwnd();
    verify_gutter_current_line_brackets_and_wrapped_carets();
    verify_mixed_script_zoom_levels();
    verify_incremental_matches_full_redraw();
    verify_indent_guides_folds_and_completion_popup();
    verify_tabs_match_four_spaces();
    puts("DirectWrite/Direct2D viewport glyphs, colors, themes, DPI, wrap, zoom, scroll and hit testing passed");
    return 0;
}
