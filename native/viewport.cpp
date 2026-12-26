#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "viewport.h"

#ifndef D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT
#define D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT ((D2D1_DRAW_TEXT_OPTIONS)0x00000004)
#endif

static const wchar_t VP_CLASS_NAME[] = L"NotepadBlood.Viewport";
static const uint32_t VP_CACHE_CAP = 256;
static const float VP_NOWRAP_WIDTH = 1000000.0f;

typedef struct VpPalette {
    D2D1_COLOR_F page;
    D2D1_COLOR_F styles[NP_STYLE_COUNT];
    D2D1_COLOR_F selection;
    D2D1_COLOR_F caret;
} VpPalette;

static D2D1_COLOR_F rgb_f(uint32_t hex, float a) {
    D2D1_COLOR_F c;
    c.r = (float)((hex >> 16) & 0xFF) / 255.0f;
    c.g = (float)((hex >> 8) & 0xFF) / 255.0f;
    c.b = (float)(hex & 0xFF) / 255.0f;
    c.a = a;
    return c;
}

static VpPalette vp_palette(int dark) {
    VpPalette p;
    if (!dark) {
        p.page = rgb_f(0xffffff, 1.0f);
        p.styles[NP_STYLE_PLAIN]   = rgb_f(0x181a1f, 1.0f);
        p.styles[NP_STYLE_KEYWORD] = rgb_f(0x7435b5, 1.0f);
        p.styles[NP_STYLE_STRING]  = rgb_f(0xa53913, 1.0f);
        p.styles[NP_STYLE_NUMBER]  = rgb_f(0x0657bb, 1.0f);
        p.styles[NP_STYLE_COMMENT] = rgb_f(0x257044, 1.0f);
        p.styles[NP_STYLE_KEY]     = rgb_f(0x006877, 1.0f);
        p.selection = rgb_f(0x2563eb, 0.25f);
        p.caret     = rgb_f(0x181a1f, 1.0f);
    } else {
        p.page = rgb_f(0x181a1f, 1.0f);
        p.styles[NP_STYLE_PLAIN]   = rgb_f(0xeceff4, 1.0f);
        p.styles[NP_STYLE_KEYWORD] = rgb_f(0xd2a4ff, 1.0f);
        p.styles[NP_STYLE_STRING]  = rgb_f(0xffb597, 1.0f);
        p.styles[NP_STYLE_NUMBER]  = rgb_f(0x87c1ff, 1.0f);
        p.styles[NP_STYLE_COMMENT] = rgb_f(0x96cb94, 1.0f);
        p.styles[NP_STYLE_KEY]     = rgb_f(0x67dbda, 1.0f);
        p.selection = rgb_f(0x60a5fa, 0.33f);
        p.caret     = rgb_f(0xeceff4, 1.0f);
    }
    return p;
}

static uint64_t fnv1a_bytes(const void *data, size_t len, uint64_t h) {
    const uint8_t *p = (const uint8_t *)data;
    for (size_t i = 0; i < len; ++i) {
        h ^= (uint64_t)p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

typedef struct LayoutKeyC {
    uint64_t revision;
    uint64_t line_index;
    uint64_t font_hash;
    uint64_t text_hash;
    uint32_t text_len;
    uint32_t wrap_width_millidip;
    uint32_t font_points_x10;
    uint32_t zoom_pct;
    uint32_t dpi;
    int32_t word_wrap;
} LayoutKeyC;

static int layout_key_eq(const LayoutKeyC *a, const LayoutKeyC *b) {
    return a->revision == b->revision &&
           a->line_index == b->line_index &&
           a->font_hash == b->font_hash &&
           a->text_hash == b->text_hash &&
           a->text_len == b->text_len &&
           a->wrap_width_millidip == b->wrap_width_millidip &&
           a->font_points_x10 == b->font_points_x10 &&
           a->zoom_pct == b->zoom_pct &&
           a->dpi == b->dpi &&
           a->word_wrap == b->word_wrap;
}

typedef struct CachedLayout {
    LayoutKeyC key;
    IDWriteTextLayout *layout;
    float height_dip;
    float width_dip;
    uint32_t visual_rows;
    uint64_t last_used;
    int occupied;
} CachedLayout;

typedef struct ActiveLine {
    uint64_t line_index;
    wchar_t *text;
    uint32_t text_len;
    uint32_t cache_slot;
    float y_dip;
    float height_dip;
    float width_dip;
    uint32_t visual_rows;
    NpStyleSpan *styles;
    uint32_t style_count;
    NpSelectionSpan *selections;
    uint32_t selection_count;
    int32_t caret_u16;
} ActiveLine;

typedef struct BrushSet {
    ID2D1SolidColorBrush *styles[NP_STYLE_COUNT];
    ID2D1SolidColorBrush *selection;
    ID2D1SolidColorBrush *caret;
    int dark;
} BrushSet;

struct NpViewport {
    ID2D1Factory *d2d;
    IDWriteFactory *dwrite;
    IDWriteTextFormat *format;

    HWND hwnd;
    ID2D1HwndRenderTarget *hwnd_rt;
    BrushSet hwnd_brushes;

    ID2D1DCRenderTarget *dc_rt;
    BrushSet dc_brushes;

    int software_only;
    int using_software;

    wchar_t font_face[LF_FACESIZE];
    float font_points;
    uint32_t zoom_pct;
    uint32_t dpi;
    int dark_theme;
    int word_wrap;

    float padding_x_dip;
    float padding_y_dip;
    uint32_t width_px;
    uint32_t height_px;
    float scroll_y_dip;
    float scroll_x_dip;

    float base_line_height_dip;
    float base_char_width_dip;
    float content_height_dip;
    float max_line_width_dip;

    uint64_t revision;
    ActiveLine *active;
    uint32_t active_count;

    CachedLayout cache[VP_CACHE_CAP];
    uint64_t cache_clock;
    uint64_t cache_hits;
    uint64_t cache_misses;
};

static void release_brushes(BrushSet *bs) {
    for (int i = 0; i < NP_STYLE_COUNT; ++i) {
        if (bs->styles[i]) {
            bs->styles[i]->Release();
            bs->styles[i] = NULL;
        }
    }
    if (bs->selection) {
        bs->selection->Release();
        bs->selection = NULL;
    }
    if (bs->caret) {
        bs->caret->Release();
        bs->caret = NULL;
    }
}

static int ensure_brushes(ID2D1RenderTarget *rt, BrushSet *bs, int dark) {
    if (!rt) return 0;
    if (bs->styles[0] && bs->dark == dark) return 1;
    release_brushes(bs);
    VpPalette pal = vp_palette(dark);
    for (int i = 0; i < NP_STYLE_COUNT; ++i) {
        if (FAILED(rt->CreateSolidColorBrush(pal.styles[i], &bs->styles[i]))) {
            release_brushes(bs);
            return 0;
        }
    }
    if (FAILED(rt->CreateSolidColorBrush(pal.selection, &bs->selection)) ||
        FAILED(rt->CreateSolidColorBrush(pal.caret, &bs->caret))) {
        release_brushes(bs);
        return 0;
    }
    bs->dark = dark;
    return 1;
}

static void free_active_lines(NpViewport *vp) {
    if (!vp->active) return;
    for (uint32_t i = 0; i < vp->active_count; ++i) {
        free(vp->active[i].text);
        free(vp->active[i].styles);
        free(vp->active[i].selections);
    }
    free(vp->active);
    vp->active = NULL;
    vp->active_count = 0;
}

static void clear_layout_cache(NpViewport *vp) {
    for (uint32_t i = 0; i < VP_CACHE_CAP; ++i) {
        if (vp->cache[i].layout) {
            vp->cache[i].layout->Release();
            vp->cache[i].layout = NULL;
        }
        vp->cache[i].occupied = 0;
    }
}

static float vp_width_dip(const NpViewport *vp) {
    float eff_dpi = vp->dpi >= 48 ? (float)vp->dpi : 96.0f;
    return ((float)vp->width_px * 96.0f) / eff_dpi;
}

static float vp_height_dip(const NpViewport *vp) {
    float eff_dpi = vp->dpi >= 48 ? (float)vp->dpi : 96.0f;
    return ((float)vp->height_px * 96.0f) / eff_dpi;
}

static float vp_text_width_dip(const NpViewport *vp) {
    if (!vp->word_wrap) return VP_NOWRAP_WIDTH;
    float w = vp_width_dip(vp) - vp->padding_x_dip * 2.0f;
    return w > 32.0f ? w : 32.0f;
}

static float vp_font_dip(const NpViewport *vp) {
    float pts = vp->font_points;
    if (pts < 6.0f) pts = 6.0f;
    if (pts > 72.0f) pts = 72.0f;
    uint32_t z = vp->zoom_pct;
    if (z < 50) z = 50;
    if (z > 300) z = 300;
    return pts * (96.0f / 72.0f) * ((float)z / 100.0f);
}

static int rebuild_text_format(NpViewport *vp) {
    if (vp->format) {
        vp->format->Release();
        vp->format = NULL;
    }
    if (!vp->dwrite) return 0;

    float dip = vp_font_dip(vp);
    HRESULT hr = vp->dwrite->CreateTextFormat(
        vp->font_face,
        NULL,
        DWRITE_FONT_WEIGHT_NORMAL,
        DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL,
        dip,
        L"",
        &vp->format);
    if (FAILED(hr) || !vp->format) return 0;

    vp->format->SetWordWrapping(vp->word_wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
    vp->format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    vp->format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);

    // Measure baseline single-line metrics for empty lines and scroll steps.
    IDWriteTextLayout *sample = NULL;
    if (SUCCEEDED(vp->dwrite->CreateTextLayout(L"M", 1, vp->format, 1000.0f, 1000.0f, &sample)) && sample) {
        DWRITE_TEXT_METRICS m;
        if (SUCCEEDED(sample->GetMetrics(&m))) {
            vp->base_line_height_dip = m.height > 1.0f ? m.height : dip * 1.35f;
            vp->base_char_width_dip = m.widthIncludingTrailingWhitespace > 1.0f
                ? m.widthIncludingTrailingWhitespace : dip * 0.6f;
        }
        sample->Release();
    } else {
        vp->base_line_height_dip = dip * 1.35f;
        vp->base_char_width_dip = dip * 0.6f;
    }
    return 1;
}

static int find_or_create_layout(NpViewport *vp, uint64_t revision, const NpLineInput *line, uint32_t *out_slot) {
    if (!vp->format && !rebuild_text_format(vp)) return 0;

    float layout_w = vp_text_width_dip(vp);
    LayoutKeyC key;
    memset(&key, 0, sizeof(key));
    key.revision = revision;
    key.line_index = line->line_index;
    key.font_hash = fnv1a_bytes(vp->font_face, wcslen(vp->font_face) * sizeof(wchar_t), 14695981039346656037ULL);
    key.text_len = line->text_len;
    key.text_hash = line->text && line->text_len > 0
        ? fnv1a_bytes(line->text, (size_t)line->text_len * sizeof(wchar_t), 14695981039346656037ULL)
        : 0ULL;
    key.wrap_width_millidip = vp->word_wrap ? (uint32_t)(layout_w * 1000.0f + 0.5f) : 0;
    key.font_points_x10 = (uint32_t)(vp->font_points * 10.0f + 0.5f);
    key.zoom_pct = vp->zoom_pct;
    key.dpi = vp->dpi;
    key.word_wrap = vp->word_wrap ? 1 : 0;

    // 1. Check cache hit.
    for (uint32_t i = 0; i < VP_CACHE_CAP; ++i) {
        if (vp->cache[i].occupied && layout_key_eq(&vp->cache[i].key, &key)) {
            vp->cache[i].last_used = ++vp->cache_clock;
            vp->cache_hits++;
            *out_slot = i;
            return 1;
        }
    }

    // 2. Cache miss: create IDWriteTextLayout.
    vp->cache_misses++;
    const wchar_t *src = line->text ? line->text : L"";
    IDWriteTextLayout *layout = NULL;
    HRESULT hr = vp->dwrite->CreateTextLayout(src, line->text_len, vp->format, layout_w, 1000000.0f, &layout);
    if (FAILED(hr) || !layout) return 0;

    layout->SetWordWrapping(vp->word_wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);

    DWRITE_TEXT_METRICS tm;
    memset(&tm, 0, sizeof(tm));
    layout->GetMetrics(&tm);
    float h = tm.height > vp->base_line_height_dip ? tm.height : vp->base_line_height_dip;
    float w = tm.widthIncludingTrailingWhitespace;
    uint32_t rows = tm.lineCount > 0 ? tm.lineCount : 1;

    // 3. Pick free or LRU cache slot.
    uint32_t victim = 0;
    uint64_t oldest = UINT64_MAX;
    for (uint32_t i = 0; i < VP_CACHE_CAP; ++i) {
        if (!vp->cache[i].occupied) {
            victim = i;
            break;
        }
        if (vp->cache[i].last_used < oldest) {
            oldest = vp->cache[i].last_used;
            victim = i;
        }
    }
    if (vp->cache[victim].layout) {
        vp->cache[victim].layout->Release();
    }
    vp->cache[victim].key = key;
    vp->cache[victim].layout = layout;
    vp->cache[victim].height_dip = h;
    vp->cache[victim].width_dip = w;
    vp->cache[victim].visual_rows = rows;
    vp->cache[victim].last_used = ++vp->cache_clock;
    vp->cache[victim].occupied = 1;

    *out_slot = victim;
    return 1;
}

static void recompute_line_positions(NpViewport *vp) {
    float y = vp->padding_y_dip;
    float max_w = 0.0f;
    for (uint32_t i = 0; i < vp->active_count; ++i) {
        vp->active[i].y_dip = y;
        y += vp->active[i].height_dip;
        if (vp->active[i].width_dip > max_w) {
            max_w = vp->active[i].width_dip;
        }
    }
    vp->content_height_dip = (y - vp->padding_y_dip) + vp->padding_y_dip * 2.0f;
    vp->max_line_width_dip = max_w + vp->padding_x_dip * 2.0f;
}

static void relayout_active_lines(NpViewport *vp) {
    if (!vp || !vp->active || vp->active_count == 0) return;
    for (uint32_t i = 0; i < vp->active_count; ++i) {
        ActiveLine *al = &vp->active[i];
        NpLineInput tmp;
        memset(&tmp, 0, sizeof(tmp));
        tmp.line_index = al->line_index;
        tmp.text = al->text ? al->text : L"";
        tmp.text_len = al->text_len;
        uint32_t slot = 0;
        if (find_or_create_layout(vp, vp->revision, &tmp, &slot)) {
            al->cache_slot = slot;
            al->height_dip = vp->cache[slot].height_dip;
            al->width_dip = vp->cache[slot].width_dip;
            al->visual_rows = vp->cache[slot].visual_rows;
        }
    }
    recompute_line_positions(vp);
}

static void clamp_scroll(NpViewport *vp) {
    if (vp->scroll_y_dip < 0.0f) vp->scroll_y_dip = 0.0f;
    float max_y = vp->content_height_dip - vp_height_dip(vp);
    if (max_y < 0.0f) max_y = 0.0f;
    if (vp->scroll_y_dip > max_y) vp->scroll_y_dip = max_y;

    if (vp->word_wrap || vp->scroll_x_dip < 0.0f) {
        vp->scroll_x_dip = 0.0f;
    } else {
        float max_x = vp->max_line_width_dip - vp_width_dip(vp);
        if (max_x < 0.0f) max_x = 0.0f;
        if (vp->scroll_x_dip > max_x) vp->scroll_x_dip = max_x;
    }
}

static uint32_t visual_row_for_position(IDWriteTextLayout *layout, uint32_t pos_u16) {
    if (!layout) return 0;
    UINT32 line_count = 0;
    layout->GetLineMetrics(NULL, 0, &line_count);
    if (line_count <= 1) return 0;

    DWRITE_LINE_METRICS stack_buf[32];
    DWRITE_LINE_METRICS *lm = stack_buf;
    if (line_count > 32) {
        lm = (DWRITE_LINE_METRICS *)malloc(sizeof(DWRITE_LINE_METRICS) * line_count);
        if (!lm) return 0;
    }
    uint32_t row = 0;
    if (SUCCEEDED(layout->GetLineMetrics(lm, line_count, &line_count))) {
        uint32_t acc = 0;
        for (UINT32 r = 0; r < line_count; ++r) {
            uint32_t end = acc + lm[r].length;
            if (pos_u16 < end || r + 1 == line_count) {
                row = r;
                break;
            }
            acc = end;
        }
    }
    if (lm != stack_buf) free(lm);
    return row;
}

static void apply_line_brushes(IDWriteTextLayout *layout, const ActiveLine *al, const BrushSet *bs) {
    if (!layout || al->text_len == 0) return;
    DWRITE_TEXT_RANGE full = { 0, al->text_len };
    layout->SetDrawingEffect(bs->styles[NP_STYLE_PLAIN], full);
    for (uint32_t s = 0; s < al->style_count; ++s) {
        uint32_t kind = al->styles[s].kind;
        if (kind == NP_STYLE_PLAIN || kind >= NP_STYLE_COUNT) continue;
        uint32_t start = al->styles[s].start_u16;
        uint32_t len = al->styles[s].len_u16;
        if (start >= al->text_len || len == 0) continue;
        if (len > al->text_len - start) len = al->text_len - start;
        DWRITE_TEXT_RANGE tr = { start, len };
        layout->SetDrawingEffect(bs->styles[kind], tr);
    }
}

static void clear_line_brushes(IDWriteTextLayout *layout, uint32_t text_len) {
    if (!layout || text_len == 0) return;
    DWRITE_TEXT_RANGE full = { 0, text_len };
    layout->SetDrawingEffect(NULL, full);
}

static void draw_with_target(NpViewport *vp, ID2D1RenderTarget *rt, BrushSet *bs) {
    VpPalette pal = vp_palette(vp->dark_theme);
    rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);
    rt->Clear(pal.page);

    float view_h = vp_height_dip(vp);
    float origin_x = vp->padding_x_dip - vp->scroll_x_dip;

    for (uint32_t i = 0; i < vp->active_count; ++i) {
        const ActiveLine *al = &vp->active[i];
        float draw_y = al->y_dip - vp->scroll_y_dip;
        if (draw_y + al->height_dip < 0.0f) continue;
        if (draw_y > view_h) break;

        IDWriteTextLayout *layout = vp->cache[al->cache_slot].layout;
        if (!layout) continue;

        // 1. Selection rectangles behind text (using identical HitTestTextRange measurements).
        for (uint32_t s = 0; s < al->selection_count; ++s) {
            uint32_t s_start = al->selections[s].start_u16;
            uint32_t s_len = al->selections[s].len_u16;
            if (s_len == 0 || s_start >= al->text_len) continue;
            if (s_len > al->text_len - s_start) s_len = al->text_len - s_start;

            UINT32 needed = 0;
            layout->HitTestTextRange(s_start, s_len, origin_x, draw_y, NULL, 0, &needed);
            if (needed == 0) continue;
            DWRITE_HIT_TEST_METRICS stack_m[16];
            DWRITE_HIT_TEST_METRICS *hm = stack_m;
            if (needed > 16) {
                hm = (DWRITE_HIT_TEST_METRICS *)malloc(sizeof(DWRITE_HIT_TEST_METRICS) * needed);
                if (!hm) continue;
            }
            if (SUCCEEDED(layout->HitTestTextRange(s_start, s_len, origin_x, draw_y, hm, needed, &needed))) {
                for (UINT32 k = 0; k < needed; ++k) {
                    D2D1_RECT_F r = D2D1::RectF(hm[k].left, hm[k].top,
                                                hm[k].left + hm[k].width, hm[k].top + hm[k].height);
                    rt->FillRectangle(r, bs->selection);
                }
            }
            if (hm != stack_m) free(hm);
        }

        // 2. Pre-draw syntax brushes directly on the IDWriteTextLayout, then draw crisp glyphs.
        apply_line_brushes(layout, al, bs);
        D2D1_POINT_2F pt = D2D1::Point2F(origin_x, draw_y);
        rt->DrawTextLayout(pt, layout, bs->styles[NP_STYLE_PLAIN], D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
        clear_line_brushes(layout, al->text_len);

        // 3. Caret beam using identical HitTestTextPosition measurements.
        if (al->caret_u16 >= 0) {
            uint32_t pos = (uint32_t)al->caret_u16;
            if (pos > al->text_len) pos = al->text_len;
            FLOAT cx = 0.0f, cy = 0.0f;
            DWRITE_HIT_TEST_METRICS cm;
            memset(&cm, 0, sizeof(cm));
            if (SUCCEEDED(layout->HitTestTextPosition(pos, FALSE, &cx, &cy, &cm))) {
                float ch = cm.height > 1.0f ? cm.height : vp->base_line_height_dip;
                D2D1_RECT_F cr = D2D1::RectF(origin_x + cx, draw_y + cy,
                                             origin_x + cx + 1.5f, draw_y + cy + ch);
                rt->FillRectangle(cr, bs->caret);
            }
        }
    }
}

static int ensure_hwnd_target(NpViewport *vp) {
    if (!vp->hwnd || !vp->d2d) return 0;
    if (vp->hwnd_rt) return 1;

    RECT rc;
    GetClientRect(vp->hwnd, &rc);
    uint32_t w = rc.right > rc.left ? (uint32_t)(rc.right - rc.left) : 1;
    uint32_t h = rc.bottom > rc.top ? (uint32_t)(rc.bottom - rc.top) : 1;
    vp->width_px = w;
    vp->height_px = h;

    D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
        vp->software_only ? D2D1_RENDER_TARGET_TYPE_SOFTWARE : D2D1_RENDER_TARGET_TYPE_DEFAULT,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE),
        (float)vp->dpi, (float)vp->dpi);
    D2D1_HWND_RENDER_TARGET_PROPERTIES hprops = D2D1::HwndRenderTargetProperties(
        vp->hwnd, D2D1::SizeU(w, h));

    HRESULT hr = vp->d2d->CreateHwndRenderTarget(props, hprops, &vp->hwnd_rt);
    if (FAILED(hr) && !vp->software_only) {
        // Automatic fallback to software rendering when hardware target creation fails.
        props.type = D2D1_RENDER_TARGET_TYPE_SOFTWARE;
        hr = vp->d2d->CreateHwndRenderTarget(props, hprops, &vp->hwnd_rt);
        if (SUCCEEDED(hr)) vp->using_software = 1;
    } else if (SUCCEEDED(hr)) {
        vp->using_software = vp->software_only ? 1 : 0;
    }
    if (FAILED(hr) || !vp->hwnd_rt) return 0;
    vp->hwnd_rt->SetDpi((float)vp->dpi, (float)vp->dpi);
    return ensure_brushes(vp->hwnd_rt, &vp->hwnd_brushes, vp->dark_theme);
}

static void discard_hwnd_target(NpViewport *vp) {
    release_brushes(&vp->hwnd_brushes);
    if (vp->hwnd_rt) {
        vp->hwnd_rt->Release();
        vp->hwnd_rt = NULL;
    }
}

static int ensure_dc_target(NpViewport *vp) {
    if (!vp->d2d) return 0;
    if (!vp->dc_rt) {
        D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_SOFTWARE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE),
            (float)vp->dpi, (float)vp->dpi,
            D2D1_RENDER_TARGET_USAGE_GDI_COMPATIBLE);
        if (FAILED(vp->d2d->CreateDCRenderTarget(&props, &vp->dc_rt)) || !vp->dc_rt) {
            return 0;
        }
    }
    vp->dc_rt->SetDpi((float)vp->dpi, (float)vp->dpi);
    return ensure_brushes(vp->dc_rt, &vp->dc_brushes, vp->dark_theme);
}

static LRESULT CALLBACK vp_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    NpViewport *vp = (NpViewport *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
    case WM_NCCREATE: {
        CREATESTRUCTW *cs = (CREATESTRUCTW *)lp;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)cs->lpCreateParams);
        return TRUE;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_SIZE:
        if (vp) {
            uint32_t w = LOWORD(lp), h = HIWORD(lp);
            if (w > 0 && h > 0) {
                int width_changed = (vp->width_px != w);
                vp->width_px = w;
                vp->height_px = h;
                if (vp->hwnd_rt) {
                    vp->hwnd_rt->Resize(D2D1::SizeU(w, h));
                }
                if (width_changed && vp->word_wrap) {
                    relayout_active_lines(vp);
                }
                clamp_scroll(vp);
                InvalidateRect(hwnd, NULL, FALSE);
            }
        }
        return 0;
    case WM_DPICHANGED_AFTERPARENT:
        if (vp) {
            typedef UINT (WINAPI *GetDpiForWindowFn)(HWND);
            HMODULE u32 = GetModuleHandleW(L"user32.dll");
            GetDpiForWindowFn fn = u32 ? (GetDpiForWindowFn)GetProcAddress(u32, "GetDpiForWindow") : NULL;
            if (fn) {
                UINT ndpi = fn(hwnd);
                if (ndpi >= 48 && ndpi != vp->dpi) {
                    vp->dpi = ndpi;
                    if (vp->hwnd_rt) vp->hwnd_rt->SetDpi((float)ndpi, (float)ndpi);
                    if (vp->dc_rt) vp->dc_rt->SetDpi((float)ndpi, (float)ndpi);
                    relayout_active_lines(vp);
                    clamp_scroll(vp);
                    InvalidateRect(hwnd, NULL, FALSE);
                }
            }
        }
        return 0;
    case WM_MOUSEWHEEL:
        if (vp) {
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            float step = -(float)delta / (float)WHEEL_DELTA * vp->base_line_height_dip * 3.0f;
            vp->scroll_y_dip += step;
            clamp_scroll(vp);
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    case WM_MOUSEHWHEEL:
        if (vp && !vp->word_wrap) {
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            float step = (float)delta / (float)WHEEL_DELTA * vp->base_char_width_dip * 6.0f;
            vp->scroll_x_dip += step;
            clamp_scroll(vp);
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    case WM_PRINTCLIENT:
        if (vp) {
            RECT rc;
            GetClientRect(hwnd, &rc);
            uint32_t w = rc.right > rc.left ? (uint32_t)(rc.right - rc.left) : 1;
            uint32_t h = rc.bottom > rc.top ? (uint32_t)(rc.bottom - rc.top) : 1;
            np_vp_render_to_dc(vp, (HDC)wp, w, h);
        }
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        if (vp) np_vp_render_hwnd(vp);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_NCDESTROY:
        if (vp) {
            discard_hwnd_target(vp);
            vp->hwnd = NULL;
        }
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ---------------------------------------------------------------------------
// Public C API
// ---------------------------------------------------------------------------

NpViewport *np_vp_create(int software_only) {
    NpViewport *vp = (NpViewport *)calloc(1, sizeof(NpViewport));
    if (!vp) return NULL;

    vp->software_only = software_only ? 1 : 0;
    vp->using_software = vp->software_only;
    wcsncpy_s(vp->font_face, LF_FACESIZE, L"Consolas", _TRUNCATE);
    vp->font_points = 12.0f;
    vp->zoom_pct = 100;
    vp->dpi = 96;
    vp->dark_theme = 0;
    vp->word_wrap = 1;
    vp->padding_x_dip = 10.0f;
    vp->padding_y_dip = 6.0f;
    vp->width_px = 800;
    vp->height_px = 600;

    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &vp->d2d)) || !vp->d2d) {
        free(vp);
        return NULL;
    }
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown **>(&vp->dwrite))) || !vp->dwrite) {
        vp->d2d->Release();
        free(vp);
        return NULL;
    }
    if (!rebuild_text_format(vp)) {
        np_vp_destroy(vp);
        return NULL;
    }
    return vp;
}

void np_vp_destroy(NpViewport *vp) {
    if (!vp) return;
    if (vp->hwnd) {
        DestroyWindow(vp->hwnd);
        vp->hwnd = NULL;
    }
    free_active_lines(vp);
    clear_layout_cache(vp);
    discard_hwnd_target(vp);
    release_brushes(&vp->dc_brushes);
    if (vp->dc_rt) { vp->dc_rt->Release(); vp->dc_rt = NULL; }
    if (vp->format) { vp->format->Release(); vp->format = NULL; }
    if (vp->dwrite) { vp->dwrite->Release(); vp->dwrite = NULL; }
    if (vp->d2d) { vp->d2d->Release(); vp->d2d = NULL; }
    free(vp);
}

HWND np_vp_create_window(NpViewport *vp, HWND parent, int x, int y, int w, int h) {
    if (!vp) return NULL;
    HINSTANCE inst = GetModuleHandleW(NULL);
    WNDCLASSW wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = vp_wnd_proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(NULL, IDC_IBEAM);
    wc.lpszClassName = VP_CLASS_NAME;
    RegisterClassW(&wc);

    DWORD style = parent ? (WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS) : WS_POPUP;
    HWND hwnd = CreateWindowExW(0, VP_CLASS_NAME, L"", style, x, y, w, h, parent, NULL, inst, vp);
    if (!hwnd) return NULL;
    vp->hwnd = hwnd;
    if (w > 0) vp->width_px = (uint32_t)w;
    if (h > 0) vp->height_px = (uint32_t)h;
    return hwnd;
}

HWND np_vp_hwnd(const NpViewport *vp) {
    return vp ? vp->hwnd : NULL;
}

void np_vp_set_style(NpViewport *vp, const wchar_t *font_face, float font_points,
                     uint32_t zoom_pct, uint32_t dpi, int dark_theme, int word_wrap) {
    if (!vp) return;
    wchar_t next_face[LF_FACESIZE];
    wcsncpy_s(next_face, LF_FACESIZE, (font_face && *font_face) ? font_face : L"Consolas", _TRUNCATE);
    if (font_points < 6.0f) font_points = 6.0f;
    if (font_points > 72.0f) font_points = 72.0f;
    if (zoom_pct < 50) zoom_pct = 50;
    if (zoom_pct > 300) zoom_pct = 300;
    if (dpi < 48) dpi = 96;
    dark_theme = dark_theme ? 1 : 0;
    word_wrap = word_wrap ? 1 : 0;

    int dpi_changed = (vp->dpi != dpi);
    int format_changed = wcscmp(vp->font_face, next_face) != 0 ||
                         fabsf(vp->font_points - font_points) > 0.01f ||
                         vp->zoom_pct != zoom_pct ||
                         vp->word_wrap != word_wrap;
    wcsncpy_s(vp->font_face, LF_FACESIZE, next_face, _TRUNCATE);
    vp->font_points = font_points;
    vp->zoom_pct = zoom_pct;
    vp->dpi = dpi;
    vp->dark_theme = dark_theme;
    vp->word_wrap = word_wrap;

    if (format_changed) {
        rebuild_text_format(vp);
    }
    if (vp->hwnd_rt) {
        vp->hwnd_rt->SetDpi((float)vp->dpi, (float)vp->dpi);
    }
    if (vp->dc_rt) {
        vp->dc_rt->SetDpi((float)vp->dpi, (float)vp->dpi);
    }
    if (format_changed || dpi_changed) {
        relayout_active_lines(vp);
    }
    if (vp->word_wrap) {
        vp->scroll_x_dip = 0.0f;
    }
    clamp_scroll(vp);
    if (vp->hwnd) {
        InvalidateRect(vp->hwnd, NULL, FALSE);
    }
}

void np_vp_set_padding(NpViewport *vp, float padding_x_dip, float padding_y_dip) {
    if (!vp) return;
    vp->padding_x_dip = padding_x_dip >= 0.0f ? padding_x_dip : 0.0f;
    vp->padding_y_dip = padding_y_dip >= 0.0f ? padding_y_dip : 0.0f;
    relayout_active_lines(vp);
    clamp_scroll(vp);
}

void np_vp_set_viewport_size(NpViewport *vp, uint32_t width_px, uint32_t height_px) {
    if (!vp) return;
    uint32_t nw = width_px > 0 ? width_px : 1;
    uint32_t nh = height_px > 0 ? height_px : 1;
    int width_changed = (vp->width_px != nw);
    vp->width_px = nw;
    vp->height_px = nh;
    if (vp->hwnd_rt) {
        vp->hwnd_rt->Resize(D2D1::SizeU(vp->width_px, vp->height_px));
    }
    if (width_changed && vp->word_wrap) {
        relayout_active_lines(vp);
    }
    clamp_scroll(vp);
}

void np_vp_set_scroll(NpViewport *vp, float scroll_y_dip, float scroll_x_dip) {
    if (!vp) return;
    vp->scroll_y_dip = scroll_y_dip;
    vp->scroll_x_dip = scroll_x_dip;
    clamp_scroll(vp);
    if (vp->hwnd) InvalidateRect(vp->hwnd, NULL, FALSE);
}

void np_vp_get_scroll(const NpViewport *vp, float *scroll_y_dip, float *scroll_x_dip) {
    if (!vp) return;
    if (scroll_y_dip) *scroll_y_dip = vp->scroll_y_dip;
    if (scroll_x_dip) *scroll_x_dip = vp->scroll_x_dip;
}

int np_vp_set_lines(NpViewport *vp, uint64_t revision, const NpLineInput *lines, uint32_t line_count) {
    if (!vp) return 0;
    free_active_lines(vp);
    vp->revision = revision;
    if (line_count == 0 || !lines) {
        recompute_line_positions(vp);
        clamp_scroll(vp);
        return 1;
    }

    vp->active = (ActiveLine *)calloc(line_count, sizeof(ActiveLine));
    if (!vp->active) return 0;
    vp->active_count = line_count;

    for (uint32_t i = 0; i < line_count; ++i) {
        uint32_t slot = 0;
        if (!find_or_create_layout(vp, revision, &lines[i], &slot)) {
            free_active_lines(vp);
            return 0;
        }
        ActiveLine *al = &vp->active[i];
        al->line_index = lines[i].line_index;
        al->text_len = lines[i].text_len;
        if (lines[i].text_len > 0 && lines[i].text) {
            al->text = (wchar_t *)malloc(sizeof(wchar_t) * ((size_t)lines[i].text_len + 1));
            if (!al->text) { free_active_lines(vp); return 0; }
            memcpy(al->text, lines[i].text, sizeof(wchar_t) * lines[i].text_len);
            al->text[lines[i].text_len] = 0;
        }
        al->cache_slot = slot;
        al->height_dip = vp->cache[slot].height_dip;
        al->width_dip = vp->cache[slot].width_dip;
        al->visual_rows = vp->cache[slot].visual_rows;
        al->caret_u16 = lines[i].caret_u16;

        if (lines[i].style_count > 0 && lines[i].styles) {
            al->styles = (NpStyleSpan *)malloc(sizeof(NpStyleSpan) * lines[i].style_count);
            if (!al->styles) { free_active_lines(vp); return 0; }
            memcpy(al->styles, lines[i].styles, sizeof(NpStyleSpan) * lines[i].style_count);
            al->style_count = lines[i].style_count;
        }
        if (lines[i].selection_count > 0 && lines[i].selections) {
            al->selections = (NpSelectionSpan *)malloc(sizeof(NpSelectionSpan) * lines[i].selection_count);
            if (!al->selections) { free_active_lines(vp); return 0; }
            memcpy(al->selections, lines[i].selections, sizeof(NpSelectionSpan) * lines[i].selection_count);
            al->selection_count = lines[i].selection_count;
        }
    }

    recompute_line_positions(vp);
    clamp_scroll(vp);
    if (vp->hwnd) InvalidateRect(vp->hwnd, NULL, FALSE);
    return 1;
}

int np_vp_render_hwnd(NpViewport *vp) {
    if (!vp || !vp->hwnd) return 0;
    if (!ensure_hwnd_target(vp)) return 0;
    if (!ensure_brushes(vp->hwnd_rt, &vp->hwnd_brushes, vp->dark_theme)) return 0;

    vp->hwnd_rt->BeginDraw();
    draw_with_target(vp, vp->hwnd_rt, &vp->hwnd_brushes);
    HRESULT hr = vp->hwnd_rt->EndDraw();
    if (hr == (HRESULT)D2DERR_RECREATE_TARGET) {
        discard_hwnd_target(vp);
        if (!ensure_hwnd_target(vp)) return 0;
        vp->hwnd_rt->BeginDraw();
        draw_with_target(vp, vp->hwnd_rt, &vp->hwnd_brushes);
        hr = vp->hwnd_rt->EndDraw();
    }
    return SUCCEEDED(hr) ? 1 : 0;
}

int np_vp_render_to_dc(NpViewport *vp, HDC dc, uint32_t width_px, uint32_t height_px) {
    if (!vp || !dc || width_px == 0 || height_px == 0) return 0;
    if (!ensure_dc_target(vp)) return 0;

    RECT rc = { 0, 0, (LONG)width_px, (LONG)height_px };
    if (FAILED(vp->dc_rt->BindDC(dc, &rc))) return 0;
    vp->dc_rt->BeginDraw();
    draw_with_target(vp, vp->dc_rt, &vp->dc_brushes);
    HRESULT hr = vp->dc_rt->EndDraw();
    return SUCCEEDED(hr) ? 1 : 0;
}

int np_vp_render_to_dib(NpViewport *vp, uint32_t *bgra_pixels, uint32_t width_px, uint32_t height_px) {
    if (!vp || !bgra_pixels || width_px == 0 || height_px == 0) return 0;
    HDC screen = GetDC(NULL);
    HDC mem = CreateCompatibleDC(screen);
    if (screen) ReleaseDC(NULL, screen);
    if (!mem) return 0;

    BITMAPINFO bmi;
    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = (LONG)width_px;
    bmi.bmiHeader.biHeight = -(LONG)height_px; // top-down BGRA
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void *bits = NULL;
    HBITMAP bmp = CreateDIBSection(mem, &bmi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!bmp || !bits) {
        if (bmp) DeleteObject(bmp);
        DeleteDC(mem);
        return 0;
    }

    HGDIOBJ old = SelectObject(mem, bmp);
    int ok = np_vp_render_to_dc(vp, mem, width_px, height_px);
    if (ok) {
        GdiFlush();
        memcpy(bgra_pixels, bits, (size_t)width_px * (size_t)height_px * 4);
    }
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    return ok;
}

static const ActiveLine *find_active_line(const NpViewport *vp, uint64_t line_index) {
    if (!vp || !vp->active) return NULL;
    for (uint32_t i = 0; i < vp->active_count; ++i) {
        if (vp->active[i].line_index == line_index) return &vp->active[i];
    }
    return NULL;
}

int np_vp_hit_test(NpViewport *vp, float x_dip, float y_dip, NpHitTest *out) {
    if (!vp || !out || vp->active_count == 0) return 0;
    memset(out, 0, sizeof(*out));

    float doc_y = y_dip + vp->scroll_y_dip;
    const ActiveLine *target = &vp->active[vp->active_count - 1];
    if (doc_y < vp->active[0].y_dip) {
        target = &vp->active[0];
    } else {
        for (uint32_t i = 0; i < vp->active_count; ++i) {
            if (doc_y < vp->active[i].y_dip + vp->active[i].height_dip) {
                target = &vp->active[i];
                break;
            }
        }
    }

    IDWriteTextLayout *layout = vp->cache[target->cache_slot].layout;
    if (!layout) return 0;

    float origin_x = vp->padding_x_dip - vp->scroll_x_dip;
    float draw_y = target->y_dip - vp->scroll_y_dip;
    BOOL is_trailing = FALSE, is_inside = FALSE;
    DWRITE_HIT_TEST_METRICS hm;
    memset(&hm, 0, sizeof(hm));
    if (FAILED(layout->HitTestPoint(x_dip - origin_x, y_dip - draw_y, &is_trailing, &is_inside, &hm))) {
        return 0;
    }

    uint32_t col = is_trailing ? (hm.textPosition + hm.length) : hm.textPosition;
    if (col > target->text_len) col = target->text_len;

    FLOAT cx = 0.0f, cy = 0.0f;
    DWRITE_HIT_TEST_METRICS cm;
    memset(&cm, 0, sizeof(cm));
    layout->HitTestTextPosition(col, FALSE, &cx, &cy, &cm);

    out->line_index = target->line_index;
    out->col_u16 = col;
    out->visual_row = visual_row_for_position(layout, col);
    out->caret_x_dip = origin_x + cx;
    out->caret_y_dip = draw_y + cy;
    out->caret_height_dip = cm.height > 1.0f ? cm.height : vp->base_line_height_dip;
    out->is_trailing = is_trailing ? 1 : 0;
    out->is_inside = is_inside ? 1 : 0;
    return 1;
}

int np_vp_caret_rect(NpViewport *vp, uint64_t line_index, uint32_t col_u16, NpCaretRect *out) {
    if (!vp || !out) return 0;
    memset(out, 0, sizeof(*out));
    const ActiveLine *al = find_active_line(vp, line_index);
    if (!al) return 0;
    IDWriteTextLayout *layout = vp->cache[al->cache_slot].layout;
    if (!layout) return 0;

    if (col_u16 > al->text_len) col_u16 = al->text_len;
    FLOAT cx = 0.0f, cy = 0.0f;
    DWRITE_HIT_TEST_METRICS cm;
    memset(&cm, 0, sizeof(cm));
    if (FAILED(layout->HitTestTextPosition(col_u16, FALSE, &cx, &cy, &cm))) return 0;

    float origin_x = vp->padding_x_dip - vp->scroll_x_dip;
    float draw_y = al->y_dip - vp->scroll_y_dip;
    out->x_dip = origin_x + cx;
    out->y_dip = draw_y + cy;
    out->height_dip = cm.height > 1.0f ? cm.height : vp->base_line_height_dip;
    out->visual_row = visual_row_for_position(layout, col_u16);
    out->valid = 1;
    return 1;
}

uint32_t np_vp_selection_rects(NpViewport *vp, uint64_t line_index, uint32_t start_u16,
                               uint32_t len_u16, NpRectF *out, uint32_t max_rects) {
    if (!vp || len_u16 == 0) return 0;
    const ActiveLine *al = find_active_line(vp, line_index);
    if (!al || start_u16 >= al->text_len) return 0;
    IDWriteTextLayout *layout = vp->cache[al->cache_slot].layout;
    if (!layout) return 0;

    if (len_u16 > al->text_len - start_u16) len_u16 = al->text_len - start_u16;
    float origin_x = vp->padding_x_dip - vp->scroll_x_dip;
    float draw_y = al->y_dip - vp->scroll_y_dip;

    UINT32 needed = 0;
    layout->HitTestTextRange(start_u16, len_u16, origin_x, draw_y, NULL, 0, &needed);
    if (needed == 0 || !out || max_rects == 0) return needed;

    DWRITE_HIT_TEST_METRICS stack_m[16];
    DWRITE_HIT_TEST_METRICS *hm = stack_m;
    if (needed > 16) {
        hm = (DWRITE_HIT_TEST_METRICS *)malloc(sizeof(DWRITE_HIT_TEST_METRICS) * needed);
        if (!hm) return 0;
    }
    uint32_t written = 0;
    if (SUCCEEDED(layout->HitTestTextRange(start_u16, len_u16, origin_x, draw_y, hm, needed, &needed))) {
        uint32_t count = needed < max_rects ? needed : max_rects;
        for (uint32_t i = 0; i < count; ++i) {
            out[i].left = hm[i].left;
            out[i].top = hm[i].top;
            out[i].right = hm[i].left + hm[i].width;
            out[i].bottom = hm[i].top + hm[i].height;
        }
        written = count;
    }
    if (hm != stack_m) free(hm);
    return written;
}

uint32_t np_vp_line_visual_rows(NpViewport *vp, uint64_t line_index) {
    const ActiveLine *al = find_active_line(vp, line_index);
    return al ? al->visual_rows : 0;
}

float np_vp_line_height_dip(NpViewport *vp, uint64_t line_index) {
    const ActiveLine *al = find_active_line(vp, line_index);
    return al ? al->height_dip : (vp ? vp->base_line_height_dip : 0.0f);
}

void np_vp_metrics(const NpViewport *vp, NpViewportMetrics *out) {
    if (!vp || !out) return;
    memset(out, 0, sizeof(*out));
    out->line_height_dip = vp->base_line_height_dip;
    out->char_width_dip = vp->base_char_width_dip;
    out->content_height_dip = vp->content_height_dip;
    out->max_line_width_dip = vp->max_line_width_dip;
    uint32_t cached = 0;
    for (uint32_t i = 0; i < VP_CACHE_CAP; ++i) {
        if (vp->cache[i].occupied) cached++;
    }
    out->cached_layouts = cached;
    out->cache_hits = vp->cache_hits;
    out->cache_misses = vp->cache_misses;
    out->using_software = vp->using_software;
}

// ---------------------------------------------------------------------------
// Flat slice-based FFI wrappers for safe Blood extern service bindings
// ---------------------------------------------------------------------------

extern "C" {

uint64_t np_vp_open(int32_t software_only) {
    return (uint64_t)(uintptr_t)np_vp_create(software_only);
}

void np_vp_close(uint64_t handle) {
    np_vp_destroy((NpViewport *)(uintptr_t)handle);
}

void np_vp_configure(uint64_t handle, const uint16_t *font, size_t font_len,
                     float font_points, uint32_t zoom_pct, uint32_t dpi,
                     int32_t dark, int32_t wrap) {
    NpViewport *vp = (NpViewport *)(uintptr_t)handle;
    if (!vp) return;
    wchar_t face[LF_FACESIZE];
    size_t n = font_len < (LF_FACESIZE - 1) ? font_len : (LF_FACESIZE - 1);
    if (font && n > 0) {
        memcpy(face, font, n * sizeof(wchar_t));
        face[n] = 0;
    } else {
        wcsncpy_s(face, LF_FACESIZE, L"Consolas", _TRUNCATE);
    }
    np_vp_set_style(vp, face, font_points, zoom_pct, dpi, dark, wrap);
}

void np_vp_resize(uint64_t handle, uint32_t width_px, uint32_t height_px) {
    np_vp_set_viewport_size((NpViewport *)(uintptr_t)handle, width_px, height_px);
}

void np_vp_scroll(uint64_t handle, float scroll_y_dip, float scroll_x_dip) {
    np_vp_set_scroll((NpViewport *)(uintptr_t)handle, scroll_y_dip, scroll_x_dip);
}

int32_t np_vp_begin_frame(uint64_t handle, uint64_t revision, uint32_t line_count) {
    NpViewport *vp = (NpViewport *)(uintptr_t)handle;
    if (!vp) return 0;
    free_active_lines(vp);
    vp->revision = revision;
    if (line_count == 0) return 1;
    vp->active = (ActiveLine *)calloc(line_count, sizeof(ActiveLine));
    if (!vp->active) return 0;
    vp->active_count = line_count;
    return 1;
}

int32_t np_vp_push_line(uint64_t handle, uint32_t slot_idx, uint64_t line_index,
                        const uint16_t *text, size_t text_len,
                        const uint32_t *style_triples, size_t style_u32_len,
                        const uint32_t *sel_pairs, size_t sel_u32_len,
                        int32_t caret_u16) {
    NpViewport *vp = (NpViewport *)(uintptr_t)handle;
    if (!vp || !vp->active || slot_idx >= vp->active_count) return 0;

    NpLineInput input;
    memset(&input, 0, sizeof(input));
    input.line_index = line_index;
    input.text = (const wchar_t *)text;
    input.text_len = (uint32_t)text_len;

    uint32_t cache_slot = 0;
    if (!find_or_create_layout(vp, vp->revision, &input, &cache_slot)) return 0;

    ActiveLine *al = &vp->active[slot_idx];
    al->line_index = line_index;
    al->text_len = (uint32_t)text_len;
    if (text_len > 0 && text) {
        al->text = (wchar_t *)malloc(sizeof(wchar_t) * (text_len + 1));
        if (!al->text) return 0;
        memcpy(al->text, text, sizeof(wchar_t) * text_len);
        al->text[text_len] = 0;
    }
    al->cache_slot = cache_slot;
    al->height_dip = vp->cache[cache_slot].height_dip;
    al->width_dip = vp->cache[cache_slot].width_dip;
    al->visual_rows = vp->cache[cache_slot].visual_rows;
    al->caret_u16 = caret_u16;

    uint32_t style_count = (uint32_t)(style_u32_len / 3);
    if (style_count > 0 && style_triples) {
        al->styles = (NpStyleSpan *)malloc(sizeof(NpStyleSpan) * style_count);
        if (!al->styles) return 0;
        for (uint32_t i = 0; i < style_count; ++i) {
            al->styles[i].start_u16 = style_triples[i * 3];
            al->styles[i].len_u16   = style_triples[i * 3 + 1];
            al->styles[i].kind      = style_triples[i * 3 + 2];
        }
        al->style_count = style_count;
    }
    uint32_t sel_count = (uint32_t)(sel_u32_len / 2);
    if (sel_count > 0 && sel_pairs) {
        al->selections = (NpSelectionSpan *)malloc(sizeof(NpSelectionSpan) * sel_count);
        if (!al->selections) return 0;
        for (uint32_t i = 0; i < sel_count; ++i) {
            al->selections[i].start_u16 = sel_pairs[i * 2];
            al->selections[i].len_u16   = sel_pairs[i * 2 + 1];
        }
        al->selection_count = sel_count;
    }
    return 1;
}

int32_t np_vp_end_frame(uint64_t handle) {
    NpViewport *vp = (NpViewport *)(uintptr_t)handle;
    if (!vp) return 0;
    recompute_line_positions(vp);
    clamp_scroll(vp);
    if (vp->hwnd) InvalidateRect(vp->hwnd, NULL, FALSE);
    return 1;
}

int32_t np_vp_draw_dib(uint64_t handle, uint32_t *pixels, size_t pixel_len,
                       uint32_t width_px, uint32_t height_px) {
    NpViewport *vp = (NpViewport *)(uintptr_t)handle;
    if (!vp || !pixels || (size_t)width_px * (size_t)height_px > pixel_len) return 0;
    return np_vp_render_to_dib(vp, pixels, width_px, height_px);
}

int32_t np_vp_hit_point(uint64_t handle, float x_dip, float y_dip,
                        uint64_t *out_u64, size_t u64_len,
                        float *out_f32, size_t f32_len) {
    NpViewport *vp = (NpViewport *)(uintptr_t)handle;
    if (!vp || !out_u64 || u64_len < 5 || !out_f32 || f32_len < 3) return 0;
    NpHitTest ht;
    if (!np_vp_hit_test(vp, x_dip, y_dip, &ht)) return 0;
    out_u64[0] = ht.line_index;
    out_u64[1] = ht.col_u16;
    out_u64[2] = ht.visual_row;
    out_u64[3] = (uint64_t)ht.is_trailing;
    out_u64[4] = (uint64_t)ht.is_inside;
    out_f32[0] = ht.caret_x_dip;
    out_f32[1] = ht.caret_y_dip;
    out_f32[2] = ht.caret_height_dip;
    return 1;
}

int32_t np_vp_query_caret(uint64_t handle, uint64_t line_index, uint32_t col_u16,
                          float *out_f32, size_t f32_len,
                          uint32_t *out_row, size_t row_len) {
    NpViewport *vp = (NpViewport *)(uintptr_t)handle;
    if (!vp || !out_f32 || f32_len < 3 || !out_row || row_len < 1) return 0;
    NpCaretRect cr;
    if (!np_vp_caret_rect(vp, line_index, col_u16, &cr) || !cr.valid) return 0;
    out_f32[0] = cr.x_dip;
    out_f32[1] = cr.y_dip;
    out_f32[2] = cr.height_dip;
    out_row[0] = cr.visual_row;
    return 1;
}

int32_t np_vp_query_line(uint64_t handle, uint64_t line_index,
                         uint32_t *out_rows, size_t rows_len,
                         float *out_h, size_t h_len) {
    NpViewport *vp = (NpViewport *)(uintptr_t)handle;
    if (!vp || !out_rows || rows_len < 1 || !out_h || h_len < 1) return 0;
    uint32_t rows = np_vp_line_visual_rows(vp, line_index);
    if (rows == 0) return 0;
    out_rows[0] = rows;
    out_h[0] = np_vp_line_height_dip(vp, line_index);
    return 1;
}

void np_vp_query_stats(uint64_t handle, uint64_t *out_u64, size_t len) {
    NpViewport *vp = (NpViewport *)(uintptr_t)handle;
    if (!vp || !out_u64 || len < 4) return;
    NpViewportMetrics m;
    np_vp_metrics(vp, &m);
    out_u64[0] = m.cached_layouts;
    out_u64[1] = m.cache_hits;
    out_u64[2] = m.cache_misses;
    out_u64[3] = (uint64_t)m.using_software;
}

} // extern "C"
