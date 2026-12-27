#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <objbase.h>
#include <oleauto.h>
#include <imm.h>
#include <uiautomation.h>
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
static const uint32_t VP_INPUT_QUEUE_CAP = 128;
static const float VP_NOWRAP_WIDTH = 1000000.0f;

class VpUiaProvider;

typedef struct VpPalette {
    D2D1_COLOR_F page;
    D2D1_COLOR_F styles[NP_STYLE_COUNT];
    D2D1_COLOR_F selection;
    D2D1_COLOR_F caret;
    D2D1_COLOR_F gutter_bg;
    D2D1_COLOR_F gutter_ink;
    D2D1_COLOR_F current_line;
    D2D1_COLOR_F bracket_bg;
    D2D1_COLOR_F match_bg;
    D2D1_COLOR_F active_match_bg;
    D2D1_COLOR_F indent_guide;
    D2D1_COLOR_F fold_badge_bg;
    D2D1_COLOR_F popup_bg;
    D2D1_COLOR_F popup_border;
    D2D1_COLOR_F popup_sel_bg;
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
        p.gutter_bg = rgb_f(0xf8f9fa, 1.0f);
        p.gutter_ink = rgb_f(0x6b7280, 1.0f);
        p.current_line = rgb_f(0x2563eb, 0.06f);
        p.bracket_bg = rgb_f(0x2563eb, 0.18f);
        p.match_bg = rgb_f(0xf59e0b, 0.30f);
        p.active_match_bg = rgb_f(0xf97316, 0.55f);
        p.indent_guide = rgb_f(0x181a1f, 0.12f);
        p.fold_badge_bg = rgb_f(0x2563eb, 0.14f);
        p.popup_bg = rgb_f(0xf8f9fa, 1.0f);
        p.popup_border = rgb_f(0x9ca3af, 1.0f);
        p.popup_sel_bg = rgb_f(0x2563eb, 0.22f);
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
        p.gutter_bg = rgb_f(0x1f2229, 1.0f);
        p.gutter_ink = rgb_f(0x8b95a5, 1.0f);
        p.current_line = rgb_f(0x60a5fa, 0.09f);
        p.bracket_bg = rgb_f(0x60a5fa, 0.28f);
        p.match_bg = rgb_f(0xfbbf24, 0.28f);
        p.active_match_bg = rgb_f(0xfb923c, 0.52f);
        p.indent_guide = rgb_f(0xeceff4, 0.14f);
        p.fold_badge_bg = rgb_f(0x60a5fa, 0.22f);
        p.popup_bg = rgb_f(0x232731, 1.0f);
        p.popup_border = rgb_f(0x4b5563, 1.0f);
        p.popup_sel_bg = rgb_f(0x60a5fa, 0.30f);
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
    return a->line_index == b->line_index &&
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
    ID2D1RenderTarget *brush_rt;
    uint64_t brush_style_hash;
    int brush_dark;
    int has_color_candidate;
    int occupied;
} CachedLayout;

typedef struct PaintedLineMeta {
    uint64_t line_index;
    uint64_t base_u16;
    uint64_t content_hash;
    float draw_y;
    float height_dip;
    int32_t top_px;
    int32_t bottom_px;
} PaintedLineMeta;

typedef struct ActiveLine {
    uint64_t base_u16;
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
    int is_current_line;
    uint32_t *extra_carets;
    uint32_t extra_caret_count;
    NpHighlightSpan *highlights;
    uint32_t highlight_count;
    uint32_t indent_guides;
    int32_t fold_marker; // 0 = none, 1 = foldable/expanded, 2 = collapsed
} ActiveLine;

typedef struct BrushSet {
    ID2D1SolidColorBrush *page;
    ID2D1SolidColorBrush *styles[NP_STYLE_COUNT];
    ID2D1SolidColorBrush *selection;
    ID2D1SolidColorBrush *caret;
    ID2D1SolidColorBrush *gutter_bg;
    ID2D1SolidColorBrush *gutter_ink;
    ID2D1SolidColorBrush *current_line;
    ID2D1SolidColorBrush *bracket_bg;
    ID2D1SolidColorBrush *match_bg;
    ID2D1SolidColorBrush *active_match_bg;
    ID2D1SolidColorBrush *indent_guide;
    ID2D1SolidColorBrush *fold_badge_bg;
    ID2D1SolidColorBrush *popup_bg;
    ID2D1SolidColorBrush *popup_border;
    ID2D1SolidColorBrush *popup_sel_bg;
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

    // Phase 11: Retained offscreen 32-bit DIB back buffer for low-memory
    // GDI-compatible Direct2D presentation and dirty-line / scroll-blit updates.
    HDC back_dc;
    HBITMAP back_bmp;
    HGDIOBJ back_old;
    uint32_t *back_bits;
    uint32_t back_w;
    uint32_t back_h;
    int back_valid;
    int back_dirty;
    uint64_t back_env_hash;
    PaintedLineMeta *back_lines;
    uint32_t back_line_count;
    uint32_t back_line_cap;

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
    float tab_width_dip;
    float content_height_dip;
    float max_line_width_dip;

    uint64_t revision;
    ActiveLine *active;
    uint32_t active_count;

    CachedLayout cache[VP_CACHE_CAP];
    uint64_t cache_clock;
    uint64_t cache_hits;
    uint64_t cache_misses;

    // Phase 4: input queue, mouse tracking, IME composition, and UI Automation state.
    NpInputCallback input_cb;
    void *input_user;
    NpInputEvent input_q[VP_INPUT_QUEUE_CAP];
    const wchar_t *last_input_text;
    uint32_t input_head;
    uint32_t input_count;

    wchar_t pending_high_surrogate;
    int mouse_dragging;
    DWORD last_click_tick;
    POINT last_click_pt;
    uint32_t click_streak;

    int ime_composing;
    uint64_t comp_line_index;
    uint32_t comp_start_u16;
    uint32_t comp_len_u16;
    uint64_t active_caret_line;
    uint32_t active_caret_col_u16;

    wchar_t acc_name[256];
    wchar_t *acc_text;
    uint32_t acc_text_len;
    uint32_t acc_sel_start;
    uint32_t acc_sel_end;
    int acc_read_only;
    uint64_t acc_doc_epoch;
    VpUiaProvider *uia;

    // Phase 7: line-number gutter and current-line highlight options.
    int show_line_numbers;
    int highlight_current_line;
    uint64_t total_lines;

    // Phase 9 & 11: viewport resize / wheel-scroll sync wakeup & startup timing counters.
    int engine_hosted;
    int needs_sync;
    float pending_wheel_dip;
    float pending_horizontal;
    uint64_t ready_revision, painted_revision, paint_count, scroll_paints;
    uint64_t painted_top, painted_base;
    float painted_y;
    uint64_t window_create_us;
    uint64_t gfx_init_us;
    uint64_t first_paint_us;

    // Phase 12: inline word-completion popup overlay anchored to active caret.
    wchar_t comp_items[8][128];
    uint32_t comp_item_count;
    int32_t comp_selected;
};

static uint64_t vp_qpc_now(void) {
    LARGE_INTEGER li;
    QueryPerformanceCounter(&li);
    return (uint64_t)li.QuadPart;
}

static uint64_t vp_qpc_us(uint64_t t0, uint64_t t1) {
    static LARGE_INTEGER freq = { 0 };
    if (freq.QuadPart == 0) QueryPerformanceFrequency(&freq);
    if (freq.QuadPart <= 0 || t1 <= t0) return 0;
    return ((t1 - t0) * 1000000ULL) / (uint64_t)freq.QuadPart;
}

static void vp_emit_input(NpViewport *vp, const NpInputEvent *ev) {
    if (!vp || !ev) return;
    if (vp->input_cb) {
        vp->input_cb(vp->input_user, ev);
        free((void *)ev->extended_text);
        return;
    }
    if (vp->input_count == VP_INPUT_QUEUE_CAP) {
        free((void *)vp->input_q[vp->input_head].extended_text);
        vp->input_head = (vp->input_head + 1) % VP_INPUT_QUEUE_CAP;
        vp->input_count--;
    }
    uint32_t slot = (vp->input_head + vp->input_count) % VP_INPUT_QUEUE_CAP;
    vp->input_q[slot] = *ev;
    vp->input_count++;
    if (vp->hwnd) PostMessageW(vp->hwnd, WM_NULL, 0, 0);
}

static bool vp_read_composition(HIMC imc, DWORD kind, NpInputEvent *ev) {
    LONG bytes = ImmGetCompositionStringW(imc, kind, NULL, 0);
    if (bytes < 0 || bytes % sizeof(wchar_t)) return false;
    if (!bytes) return true;
    uint32_t units = (uint32_t)bytes / sizeof(wchar_t);
    wchar_t *dst = units < ARRAYSIZE(ev->text) ? ev->text : (wchar_t *)malloc(bytes);
    if (!dst) return false;
    if (ImmGetCompositionStringW(imc, kind, dst, bytes) != bytes) {
        if (dst != ev->text) free(dst);
        return false;
    }
    if (dst != ev->text) ev->extended_text = dst;
    ev->text_len = units;
    return true;
}

static uint32_t vp_current_modifiers(void) {
    uint32_t mods = 0;
    if (GetKeyState(VK_SHIFT) & 0x8000) mods |= NP_MOD_SHIFT;
    if (GetKeyState(VK_CONTROL) & 0x8000) mods |= NP_MOD_CTRL;
    if (GetKeyState(VK_MENU) & 0x8000) mods |= NP_MOD_ALT;
    return mods;
}

static void vp_update_ime_window(NpViewport *vp) {
    if (!vp || !vp->hwnd) return;
    HIMC himc = ImmGetContext(vp->hwnd);
    if (!himc) return;

    NpCaretRect cr;
    if (np_vp_caret_rect(vp, vp->active_caret_line, vp->active_caret_col_u16, &cr) && cr.valid) {
        float scale = (vp->dpi >= 48 ? (float)vp->dpi : 96.0f) / 96.0f;
        LONG px = (LONG)(cr.x_dip * scale + 0.5f);
        LONG py = (LONG)(cr.y_dip * scale + 0.5f);
        LONG ph = (LONG)(cr.height_dip * scale + 0.5f);

        COMPOSITIONFORM cf;
        memset(&cf, 0, sizeof(cf));
        cf.dwStyle = CFS_POINT;
        cf.ptCurrentPos.x = px;
        cf.ptCurrentPos.y = py;
        ImmSetCompositionWindow(himc, &cf);

        CANDIDATEFORM cand;
        memset(&cand, 0, sizeof(cand));
        cand.dwIndex = 0;
        cand.dwStyle = CFS_EXCLUDE;
        cand.ptCurrentPos.x = px;
        cand.ptCurrentPos.y = py + ph;
        cand.rcArea.left = px;
        cand.rcArea.top = py;
        cand.rcArea.right = px + 2;
        cand.rcArea.bottom = py + ph;
        ImmSetCandidateWindow(himc, &cand);
    }
    ImmReleaseContext(vp->hwnd, himc);
}

static void release_brushes(BrushSet *bs) {
    if (bs->page) {
        bs->page->Release();
        bs->page = NULL;
    }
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
    if (bs->gutter_bg) { bs->gutter_bg->Release(); bs->gutter_bg = NULL; }
    if (bs->gutter_ink) { bs->gutter_ink->Release(); bs->gutter_ink = NULL; }
    if (bs->current_line) { bs->current_line->Release(); bs->current_line = NULL; }
    if (bs->bracket_bg) { bs->bracket_bg->Release(); bs->bracket_bg = NULL; }
    if (bs->match_bg) { bs->match_bg->Release(); bs->match_bg = NULL; }
    if (bs->active_match_bg) { bs->active_match_bg->Release(); bs->active_match_bg = NULL; }
    if (bs->indent_guide) { bs->indent_guide->Release(); bs->indent_guide = NULL; }
    if (bs->fold_badge_bg) { bs->fold_badge_bg->Release(); bs->fold_badge_bg = NULL; }
    if (bs->popup_bg) { bs->popup_bg->Release(); bs->popup_bg = NULL; }
    if (bs->popup_border) { bs->popup_border->Release(); bs->popup_border = NULL; }
    if (bs->popup_sel_bg) { bs->popup_sel_bg->Release(); bs->popup_sel_bg = NULL; }
}

static void clear_cached_brushes(NpViewport *vp, ID2D1RenderTarget *rt);

static int ensure_brushes(NpViewport *vp, ID2D1RenderTarget *rt, BrushSet *bs, int dark) {
    if (!rt) return 0;
    if (bs->styles[0] && bs->dark == dark) return 1;
    uint64_t t0 = vp_qpc_now();
    if (vp) clear_cached_brushes(vp, rt);
    release_brushes(bs);
    VpPalette pal = vp_palette(dark);
    if (FAILED(rt->CreateSolidColorBrush(pal.page, &bs->page))) {
        release_brushes(bs);
        return 0;
    }
    for (int i = 0; i < NP_STYLE_COUNT; ++i) {
        if (FAILED(rt->CreateSolidColorBrush(pal.styles[i], &bs->styles[i]))) {
            release_brushes(bs);
            return 0;
        }
    }
    if (FAILED(rt->CreateSolidColorBrush(pal.selection, &bs->selection)) ||
        FAILED(rt->CreateSolidColorBrush(pal.caret, &bs->caret)) ||
        FAILED(rt->CreateSolidColorBrush(pal.gutter_bg, &bs->gutter_bg)) ||
        FAILED(rt->CreateSolidColorBrush(pal.gutter_ink, &bs->gutter_ink)) ||
        FAILED(rt->CreateSolidColorBrush(pal.current_line, &bs->current_line)) ||
        FAILED(rt->CreateSolidColorBrush(pal.bracket_bg, &bs->bracket_bg)) ||
        FAILED(rt->CreateSolidColorBrush(pal.match_bg, &bs->match_bg)) ||
        FAILED(rt->CreateSolidColorBrush(pal.active_match_bg, &bs->active_match_bg)) ||
        FAILED(rt->CreateSolidColorBrush(pal.indent_guide, &bs->indent_guide)) ||
        FAILED(rt->CreateSolidColorBrush(pal.fold_badge_bg, &bs->fold_badge_bg)) ||
        FAILED(rt->CreateSolidColorBrush(pal.popup_bg, &bs->popup_bg)) ||
        FAILED(rt->CreateSolidColorBrush(pal.popup_border, &bs->popup_border)) ||
        FAILED(rt->CreateSolidColorBrush(pal.popup_sel_bg, &bs->popup_sel_bg))) {
        release_brushes(bs);
        return 0;
    }
    bs->dark = dark;
    if (vp && vp->paint_count == 0) vp->gfx_init_us += vp_qpc_us(t0, vp_qpc_now());
    return 1;
}

static void free_active_lines(NpViewport *vp) {
    if (!vp->active) return;
    for (uint32_t i = 0; i < vp->active_count; ++i) {
        free(vp->active[i].text);
        free(vp->active[i].styles);
        free(vp->active[i].selections);
        free(vp->active[i].extra_carets);
        free(vp->active[i].highlights);
    }
    free(vp->active);
    vp->active = NULL;
    vp->active_count = 0;
}

static void clear_cached_brushes(NpViewport *vp, ID2D1RenderTarget *rt) {
    for (uint32_t i = 0; i < VP_CACHE_CAP; ++i) {
        if (vp->cache[i].occupied && vp->cache[i].layout &&
            (rt == NULL || vp->cache[i].brush_rt == rt)) {
            if (vp->cache[i].key.text_len > 0) {
                DWRITE_TEXT_RANGE full = { 0, vp->cache[i].key.text_len };
                vp->cache[i].layout->SetDrawingEffect(NULL, full);
            }
            vp->cache[i].brush_rt = NULL;
            vp->cache[i].brush_style_hash = 0;
        }
    }
}

static void clear_layout_cache(NpViewport *vp) {
    clear_cached_brushes(vp, NULL);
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

float np_vp_gutter_width_dip(const NpViewport *vp) {
    if (!vp || !vp->show_line_numbers) return 0.0f;
    uint64_t n = vp->total_lines > 0 ? vp->total_lines : 1;
    uint32_t digits = 1;
    while (n >= 10) { n /= 10; digits++; }
    if (digits < 2) digits = 2;
    float cw = vp->base_char_width_dip > 1.0f ? vp->base_char_width_dip : 8.0f;
    return (float)(digits + 2) * cw + 16.0f;
}

static float vp_text_origin_x(const NpViewport *vp) {
    return np_vp_gutter_width_dip(vp) + vp->padding_x_dip - vp->scroll_x_dip;
}

static float vp_text_width_dip(const NpViewport *vp) {
    if (!vp->word_wrap) return VP_NOWRAP_WIDTH;
    float w = vp_width_dip(vp) - np_vp_gutter_width_dip(vp) - vp->padding_x_dip * 2.0f;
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

static int ensure_dwrite(NpViewport *vp) {
    if (!vp) return 0;
    if (vp->dwrite) return 1;
    uint64_t t0 = vp_qpc_now();
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown **>(&vp->dwrite))) || !vp->dwrite) {
        return 0;
    }
    if (vp->paint_count == 0) vp->gfx_init_us += vp_qpc_us(t0, vp_qpc_now());
    return 1;
}

static int ensure_d2d(NpViewport *vp) {
    if (!vp) return 0;
    if (vp->d2d) return 1;
    uint64_t t0 = vp_qpc_now();
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &vp->d2d)) || !vp->d2d) {
        return 0;
    }
    if (vp->paint_count == 0) vp->gfx_init_us += vp_qpc_us(t0, vp_qpc_now());
    return 1;
}

static int rebuild_text_format(NpViewport *vp) {
    if (vp->format) {
        vp->format->Release();
        vp->format = NULL;
    }
    if (!ensure_dwrite(vp)) return 0;

    uint64_t t0 = vp_qpc_now();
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

    // A tab is as wide as four spaces, so tabs, spaces and indent guides share the same columns.
    vp->tab_width_dip = vp->base_char_width_dip * 4.0f;
    IDWriteTextLayout *spaces = NULL;
    if (SUCCEEDED(vp->dwrite->CreateTextLayout(L"    ", 4, vp->format, 1000.0f, 1000.0f, &spaces)) && spaces) {
        DWRITE_TEXT_METRICS m;
        if (SUCCEEDED(spaces->GetMetrics(&m)) && m.widthIncludingTrailingWhitespace > 1.0f)
            vp->tab_width_dip = m.widthIncludingTrailingWhitespace;
        spaces->Release();
    }
    vp->format->SetIncrementalTabStop(vp->tab_width_dip);
    if (vp->paint_count == 0) vp->gfx_init_us += vp_qpc_us(t0, vp_qpc_now());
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

    // 1. Check direct-mapped hint first, then scan cache.
    uint32_t hint = (uint32_t)(key.line_index & (VP_CACHE_CAP - 1));
    if (vp->cache[hint].occupied && layout_key_eq(&vp->cache[hint].key, &key)) {
        vp->cache[hint].last_used = ++vp->cache_clock;
        vp->cache_hits++;
        *out_slot = hint;
        return 1;
    }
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
    float scale = (vp->dpi >= 48 ? (float)vp->dpi : 96.0f) / 96.0f;
    float h = tm.height > vp->base_line_height_dip ? tm.height : vp->base_line_height_dip;
    h = ceilf(h * scale) / scale;
    float w = tm.widthIncludingTrailingWhitespace;
    uint32_t rows = tm.lineCount > 0 ? tm.lineCount : 1;

    int has_color = 0;
    for (uint32_t ti = 0; ti < line->text_len; ++ti) {
        if (src[ti] >= 0x2000) { has_color = 1; break; }
    }

    // 3. Pick hint slot if free, else free or LRU cache slot.
    uint32_t victim = 0;
    if (!vp->cache[hint].occupied) {
        victim = hint;
    } else {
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
    }
    if (vp->cache[victim].layout) {
        vp->cache[victim].layout->Release();
    }
    // Drawing effects belong to the old layout, even when the next line has identical spans.
    vp->cache[victim].brush_rt = NULL;
    vp->cache[victim].brush_style_hash = 0;
    vp->cache[victim].has_color_candidate = has_color;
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
    float scale = (vp->dpi >= 48 ? (float)vp->dpi : 96.0f) / 96.0f;
    float y = floorf(vp->padding_y_dip * scale + 0.5f) / scale;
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
    // The host supplies the logical top line plus a displacement within it.
    if (vp->engine_hosted && vp->active_count) max_y = vp->active[0].height_dip;
    if (max_y < 0.0f) max_y = 0.0f;
    if (vp->scroll_y_dip > max_y) vp->scroll_y_dip = max_y;
    float scale = (vp->dpi >= 48 ? (float)vp->dpi : 96.0f) / 96.0f;
    vp->scroll_y_dip = floorf(vp->scroll_y_dip * scale + 0.5f) / scale;

    if (vp->word_wrap || vp->scroll_x_dip < 0.0f) {
        vp->scroll_x_dip = 0.0f;
    } else {
        float max_x = vp->max_line_width_dip + np_vp_gutter_width_dip(vp) - vp_width_dip(vp);
        if (max_x < 0.0f) max_x = 0.0f;
        if (vp->scroll_x_dip > max_x) vp->scroll_x_dip = max_x;
    }
}

// Take the whole device pixels out of a pending scroll and leave the rest for the next event.
// The scroll offset is rounded to pixels, so smaller touchpad steps would otherwise be lost.
static float take_whole_pixels(const NpViewport *vp, float *pending) {
    float scale = (vp->dpi >= 48 ? (float)vp->dpi : 96.0f) / 96.0f;
    float step = truncf(*pending * scale) / scale;
    *pending -= step;
    return step;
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

static void draw_line_item(NpViewport *vp, ID2D1RenderTarget *rt, BrushSet *bs,
                           const ActiveLine *al, float draw_y, float view_w, float view_h,
                           float gutter_w, float origin_x) {
    IDWriteTextLayout *layout = vp->cache[al->cache_slot].layout;
    if (!layout) return;

    // 0. Current-line highlight across the full text area (covering all wrapped visual rows).
    if (vp->highlight_current_line && (al->is_current_line || al->caret_u16 >= 0 || al->extra_caret_count > 0)) {
        D2D1_RECT_F cl = D2D1::RectF(gutter_w, draw_y, view_w, draw_y + al->height_dip);
        rt->FillRectangle(cl, bs->current_line);
    }

    // 0b. Line number + fold chevron marker in gutter (aligned to first visual row of wrapped line).
    if (gutter_w > 0.0f && vp->format) {
        wchar_t num_buf[32];
        int nlen = swprintf(num_buf, 32, L"%llu", (unsigned long long)(al->line_index + 1));
        if (nlen > 0) {
            D2D1_RECT_F nr = D2D1::RectF(4.0f, draw_y, gutter_w - 14.0f, draw_y + vp->base_line_height_dip);
            rt->DrawText(num_buf, (UINT32)nlen, vp->format, nr, bs->gutter_ink);
        }
        if (al->fold_marker > 0) {
            const wchar_t ch = al->fold_marker == 2 ? L'\x25B8' : L'\x25BE'; // ▸ collapsed / ▾ expanded
            D2D1_RECT_F fr = D2D1::RectF(gutter_w - 13.0f, draw_y, gutter_w - 1.0f, draw_y + vp->base_line_height_dip);
            rt->DrawText(&ch, 1, vp->format, fr, al->fold_marker == 2 ? bs->styles[NP_STYLE_KEYWORD] : bs->gutter_ink);
        }
    }

    if (gutter_w > 0.0f)
        rt->PushAxisAlignedClip(D2D1::RectF(gutter_w, 0, view_w, view_h), D2D1_ANTIALIAS_MODE_ALIASED);

    // 0b2. Indentation guides aligned with 4-column tab stops behind text.
    if (al->indent_guides > 0 && vp->tab_width_dip > 1.0f) {
        uint32_t max_g = al->indent_guides > 32 ? 32 : al->indent_guides;
        for (uint32_t g = 0; g < max_g; ++g) {
            float gx = floorf(origin_x + (float)g * vp->tab_width_dip) + 0.5f;
            if (gx >= gutter_w && gx < view_w) {
                D2D1_RECT_F gr = D2D1::RectF(gx, draw_y, gx + 1.0f, draw_y + al->height_dip);
                rt->FillRectangle(gr, bs->indent_guide);
            }
        }
    }

    // 0c. Bracket-match and search-match highlight boxes behind text.
    for (uint32_t h = 0; h < al->highlight_count; ++h) {
        uint32_t h_start = al->highlights[h].start_u16;
        uint32_t h_len = al->highlights[h].len_u16;
        if (h_len == 0 || h_start >= al->text_len) continue;
        if (h_len > al->text_len - h_start) h_len = al->text_len - h_start;
        ID2D1SolidColorBrush *hbrush = al->highlights[h].kind == NP_HL_ACTIVE_MATCH ? bs->active_match_bg :
                                       al->highlights[h].kind == NP_HL_MATCH ? bs->match_bg : bs->bracket_bg;
        UINT32 needed = 0;
        layout->HitTestTextRange(h_start, h_len, origin_x, draw_y, NULL, 0, &needed);
        if (needed == 0) continue;
        DWRITE_HIT_TEST_METRICS stack_m[16];
        DWRITE_HIT_TEST_METRICS *hm = stack_m;
        if (needed > 16) hm = (DWRITE_HIT_TEST_METRICS *)malloc(sizeof(DWRITE_HIT_TEST_METRICS) * needed);
        if (hm && SUCCEEDED(layout->HitTestTextRange(h_start, h_len, origin_x, draw_y, hm, needed, &needed))) {
            for (UINT32 k = 0; k < needed; ++k) {
                D2D1_RECT_F r = D2D1::RectF(hm[k].left, hm[k].top,
                                            hm[k].left + hm[k].width, hm[k].top + hm[k].height);
                rt->FillRectangle(r, hbrush);
            }
        }
        if (hm != stack_m) free(hm);
    }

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

    // 2. Pre-draw syntax brushes directly on the IDWriteTextLayout, caching them per
    // render target + theme + style spans so unchanged lines skip SetDrawingEffect.
    CachedLayout *cl = &vp->cache[al->cache_slot];
    int has_styled = 0;
    uint64_t sh = 14695981039346656037ULL;
    for (uint32_t s = 0; s < al->style_count; ++s) {
        if (al->styles[s].kind != NP_STYLE_PLAIN && al->styles[s].kind < NP_STYLE_COUNT) {
            has_styled = 1;
            sh = fnv1a_bytes(&al->styles[s], sizeof(NpStyleSpan), sh);
        }
    }
    if (has_styled) {
        if (cl->brush_rt != rt || cl->brush_dark != vp->dark_theme || cl->brush_style_hash != sh) {
            apply_line_brushes(layout, al, bs);
            cl->brush_rt = rt;
            cl->brush_dark = vp->dark_theme;
            cl->brush_style_hash = sh;
        }
    } else if (cl->brush_rt != NULL) {
        clear_line_brushes(layout, al->text_len);
        cl->brush_rt = NULL;
        cl->brush_style_hash = 0;
    }
    D2D1_DRAW_TEXT_OPTIONS draw_opts = cl->has_color_candidate
        ? D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT
        : D2D1_DRAW_TEXT_OPTIONS_NONE;
    D2D1_POINT_2F pt = D2D1::Point2F(origin_x, draw_y);
    rt->DrawTextLayout(pt, layout, bs->styles[NP_STYLE_PLAIN], draw_opts);

    // 2b. Active IME composition underline beneath preedit text.
    if (vp->comp_len_u16 > 0 && al->line_index == vp->comp_line_index && vp->comp_start_u16 < al->text_len) {
        uint32_t c_len = vp->comp_len_u16;
        if (c_len > al->text_len - vp->comp_start_u16) c_len = al->text_len - vp->comp_start_u16;
        UINT32 needed = 0;
        layout->HitTestTextRange(vp->comp_start_u16, c_len, origin_x, draw_y, NULL, 0, &needed);
        if (needed > 0) {
            DWRITE_HIT_TEST_METRICS stack_m[8];
            DWRITE_HIT_TEST_METRICS *hm = stack_m;
            if (needed > 8) hm = (DWRITE_HIT_TEST_METRICS *)malloc(sizeof(DWRITE_HIT_TEST_METRICS) * needed);
            if (hm && SUCCEEDED(layout->HitTestTextRange(vp->comp_start_u16, c_len, origin_x, draw_y, hm, needed, &needed))) {
                for (UINT32 k = 0; k < needed; ++k) {
                    float y_u = hm[k].top + hm[k].height - 1.5f;
                    D2D1_RECT_F ur = D2D1::RectF(hm[k].left, y_u, hm[k].left + hm[k].width, y_u + 1.5f);
                    rt->FillRectangle(ur, bs->styles[NP_STYLE_KEYWORD]);
                }
            }
            if (hm != stack_m) free(hm);
        }
    }

    // 3. Caret beam(s) using identical HitTestTextPosition measurements.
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
    for (uint32_t ci = 0; ci < al->extra_caret_count; ++ci) {
        uint32_t pos = al->extra_carets[ci];
        if (pos > al->text_len) pos = al->text_len;
        if ((int32_t)pos == al->caret_u16) continue;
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
    // 4. Folded-block ellipsis badge at end of collapsed header line.
    if (al->fold_marker == 2 && vp->format) {
        float bx = origin_x + al->width_dip + 6.0f;
        float bw = vp->base_char_width_dip * 3.0f + 6.0f;
        float bh = vp->base_line_height_dip - 2.0f;
        if (bx < view_w) {
            D2D1_RECT_F badge = D2D1::RectF(bx, draw_y + 1.0f, bx + bw, draw_y + 1.0f + bh);
            rt->FillRectangle(badge, bs->fold_badge_bg);
            D2D1_RECT_F tr = D2D1::RectF(bx + 3.0f, draw_y, bx + bw, draw_y + vp->base_line_height_dip);
            rt->DrawText(L"\x2026", 1, vp->format, tr, bs->gutter_ink);
        }
    }
    if (gutter_w > 0.0f) rt->PopAxisAlignedClip();
}

static void draw_completion_popup(NpViewport *vp, ID2D1RenderTarget *rt, BrushSet *bs) {
    if (!vp || vp->comp_item_count == 0 || !vp->format) return;
    NpCaretRect cr;
    if (!np_vp_caret_rect(vp, vp->active_caret_line, vp->active_caret_col_u16, &cr) || !cr.valid) {
        cr.x_dip = vp_text_origin_x(vp);
        cr.y_dip = vp->padding_y_dip;
        cr.height_dip = vp->base_line_height_dip;
    }
    float view_w = vp_width_dip(vp);
    float view_h = vp_height_dip(vp);
    float row_h = vp->base_line_height_dip + 4.0f;
    uint32_t max_chars = 12;
    for (uint32_t i = 0; i < vp->comp_item_count; ++i) {
        uint32_t l = (uint32_t)wcslen(vp->comp_items[i]);
        if (l > max_chars) max_chars = l;
    }
    if (max_chars > 36) max_chars = 36;
    float pop_w = (float)max_chars * vp->base_char_width_dip + 20.0f;
    if (pop_w > view_w - 16.0f) pop_w = fmaxf(80.0f, view_w - 16.0f);
    float pop_h = (float)vp->comp_item_count * row_h + 6.0f;
    float px = cr.x_dip;
    if (px + pop_w > view_w - 6.0f) px = fmaxf(6.0f, view_w - pop_w - 6.0f);
    float py = cr.y_dip + cr.height_dip + 2.0f;
    if (py + pop_h > view_h - 4.0f && cr.y_dip > pop_h + 4.0f) {
        py = cr.y_dip - pop_h - 2.0f;
    }
    D2D1_RECT_F box = D2D1::RectF(px, py, px + pop_w, py + pop_h);
    rt->FillRectangle(box, bs->popup_bg);
    rt->DrawRectangle(box, bs->popup_border, 1.0f);
    for (uint32_t i = 0; i < vp->comp_item_count; ++i) {
        float ry = py + 3.0f + (float)i * row_h;
        D2D1_RECT_F rr = D2D1::RectF(px + 2.0f, ry, px + pop_w - 2.0f, ry + row_h);
        if ((int32_t)i == vp->comp_selected) rt->FillRectangle(rr, bs->popup_sel_bg);
        D2D1_RECT_F tr = D2D1::RectF(px + 8.0f, ry + 2.0f, px + pop_w - 6.0f, ry + row_h);
        rt->DrawText(vp->comp_items[i], (UINT32)wcslen(vp->comp_items[i]), vp->format, tr, bs->styles[NP_STYLE_PLAIN]);
    }
}

static void draw_with_target(NpViewport *vp, ID2D1RenderTarget *rt, BrushSet *bs) {
    VpPalette pal = vp_palette(vp->dark_theme);
    rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);
    rt->Clear(pal.page);

    float view_w = vp_width_dip(vp);
    float view_h = vp_height_dip(vp);
    float gutter_w = np_vp_gutter_width_dip(vp);
    float origin_x = vp_text_origin_x(vp);

    if (gutter_w > 0.0f) {
        D2D1_RECT_F gr = D2D1::RectF(0.0f, 0.0f, gutter_w, view_h);
        rt->FillRectangle(gr, bs->gutter_bg);
    }

    for (uint32_t i = 0; i < vp->active_count; ++i) {
        const ActiveLine *al = &vp->active[i];
        float draw_y = al->y_dip - vp->scroll_y_dip;
        if (draw_y + al->height_dip < 0.0f) continue;
        if (draw_y > view_h) break;
        draw_line_item(vp, rt, bs, al, draw_y, view_w, view_h, gutter_w, origin_x);
    }
    draw_completion_popup(vp, rt, bs);
}

static uint64_t vp_env_hash(const NpViewport *vp, uint32_t w, uint32_t h) {
    uint64_t hv = 14695981039346656037ULL;
    hv = fnv1a_bytes(&w, sizeof(w), hv);
    hv = fnv1a_bytes(&h, sizeof(h), hv);
    hv = fnv1a_bytes(&vp->dpi, sizeof(vp->dpi), hv);
    hv = fnv1a_bytes(&vp->dark_theme, sizeof(vp->dark_theme), hv);
    hv = fnv1a_bytes(&vp->zoom_pct, sizeof(vp->zoom_pct), hv);
    hv = fnv1a_bytes(&vp->word_wrap, sizeof(vp->word_wrap), hv);
    hv = fnv1a_bytes(&vp->font_points, sizeof(vp->font_points), hv);
    hv = fnv1a_bytes(vp->font_face, wcslen(vp->font_face) * sizeof(wchar_t), hv);
    hv = fnv1a_bytes(&vp->show_line_numbers, sizeof(vp->show_line_numbers), hv);
    hv = fnv1a_bytes(&vp->highlight_current_line, sizeof(vp->highlight_current_line), hv);
    float gw = np_vp_gutter_width_dip(vp);
    hv = fnv1a_bytes(&gw, sizeof(gw), hv);
    hv = fnv1a_bytes(&vp->scroll_x_dip, sizeof(vp->scroll_x_dip), hv);
    hv = fnv1a_bytes(&vp->padding_x_dip, sizeof(vp->padding_x_dip), hv);
    hv = fnv1a_bytes(&vp->padding_y_dip, sizeof(vp->padding_y_dip), hv);
    hv = fnv1a_bytes(&vp->comp_item_count, sizeof(vp->comp_item_count), hv);
    if (vp->comp_item_count > 0) {
        hv = fnv1a_bytes(&vp->comp_selected, sizeof(vp->comp_selected), hv);
        hv = fnv1a_bytes(&vp->active_caret_line, sizeof(vp->active_caret_line), hv);
        hv = fnv1a_bytes(&vp->active_caret_col_u16, sizeof(vp->active_caret_col_u16), hv);
        for (uint32_t i = 0; i < vp->comp_item_count; ++i) {
            hv = fnv1a_bytes(vp->comp_items[i], wcslen(vp->comp_items[i]) * sizeof(wchar_t), hv);
        }
    }
    return hv;
}

static uint64_t vp_line_content_hash(const NpViewport *vp, const ActiveLine *al) {
    uint64_t hv = 14695981039346656037ULL;
    hv = fnv1a_bytes(&al->line_index, sizeof(al->line_index), hv);
    hv = fnv1a_bytes(&al->base_u16, sizeof(al->base_u16), hv);
    hv = fnv1a_bytes(&al->text_len, sizeof(al->text_len), hv);
    uint64_t th = vp->cache[al->cache_slot].key.text_hash;
    hv = fnv1a_bytes(&th, sizeof(th), hv);
    hv = fnv1a_bytes(&al->height_dip, sizeof(al->height_dip), hv);
    hv = fnv1a_bytes(&al->width_dip, sizeof(al->width_dip), hv);
    hv = fnv1a_bytes(&al->visual_rows, sizeof(al->visual_rows), hv);
    hv = fnv1a_bytes(&al->caret_u16, sizeof(al->caret_u16), hv);
    hv = fnv1a_bytes(&al->is_current_line, sizeof(al->is_current_line), hv);
    hv = fnv1a_bytes(&al->indent_guides, sizeof(al->indent_guides), hv);
    hv = fnv1a_bytes(&al->fold_marker, sizeof(al->fold_marker), hv);
    hv = fnv1a_bytes(&al->style_count, sizeof(al->style_count), hv);
    if (al->style_count > 0 && al->styles)
        hv = fnv1a_bytes(al->styles, sizeof(NpStyleSpan) * al->style_count, hv);
    hv = fnv1a_bytes(&al->selection_count, sizeof(al->selection_count), hv);
    if (al->selection_count > 0 && al->selections)
        hv = fnv1a_bytes(al->selections, sizeof(NpSelectionSpan) * al->selection_count, hv);
    hv = fnv1a_bytes(&al->extra_caret_count, sizeof(al->extra_caret_count), hv);
    if (al->extra_caret_count > 0 && al->extra_carets)
        hv = fnv1a_bytes(al->extra_carets, sizeof(uint32_t) * al->extra_caret_count, hv);
    hv = fnv1a_bytes(&al->highlight_count, sizeof(al->highlight_count), hv);
    if (al->highlight_count > 0 && al->highlights)
        hv = fnv1a_bytes(al->highlights, sizeof(NpHighlightSpan) * al->highlight_count, hv);
    if (vp->comp_len_u16 > 0 && al->line_index == vp->comp_line_index) {
        hv = fnv1a_bytes(&vp->comp_start_u16, sizeof(vp->comp_start_u16), hv);
        hv = fnv1a_bytes(&vp->comp_len_u16, sizeof(vp->comp_len_u16), hv);
    }
    return hv ? hv : 1ULL;
}

static void release_back_buffer(NpViewport *vp) {
    if (vp->back_dc) {
        if (vp->back_old) SelectObject(vp->back_dc, vp->back_old);
        DeleteDC(vp->back_dc);
        vp->back_dc = NULL;
        vp->back_old = NULL;
    }
    if (vp->back_bmp) {
        DeleteObject(vp->back_bmp);
        vp->back_bmp = NULL;
    }
    vp->back_bits = NULL;
    vp->back_w = 0;
    vp->back_h = 0;
    vp->back_valid = 0;
    vp->back_dirty = 1;
    vp->back_line_count = 0;
}

static int ensure_back_buffer(NpViewport *vp, uint32_t w, uint32_t h) {
    if (w == 0 || h == 0) return 0;
    if (vp->back_dc && vp->back_bmp && vp->back_w == w && vp->back_h == h) return 1;
    release_back_buffer(vp);
    HDC screen = GetDC(NULL);
    HDC mem = CreateCompatibleDC(screen);
    if (screen) ReleaseDC(NULL, screen);
    if (!mem) return 0;

    BITMAPINFO bmi;
    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = (LONG)w;
    bmi.bmiHeader.biHeight = -(LONG)h;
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
    vp->back_dc = mem;
    vp->back_bmp = bmp;
    vp->back_old = SelectObject(mem, bmp);
    vp->back_bits = (uint32_t *)bits;
    vp->back_w = w;
    vp->back_h = h;
    vp->back_valid = 0;
    vp->back_dirty = 1;
    return 1;
}

static void discard_hwnd_target(NpViewport *vp) {
    if (vp->hwnd_rt) clear_cached_brushes(vp, vp->hwnd_rt);
    release_brushes(&vp->hwnd_brushes);
    if (vp->hwnd_rt) {
        vp->hwnd_rt->Release();
        vp->hwnd_rt = NULL;
    }
    release_back_buffer(vp);
}

static int ensure_dc_target(NpViewport *vp) {
    if (!ensure_d2d(vp)) return 0;
    if (!vp->dc_rt) {
        uint64_t t0 = vp_qpc_now();
        D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_SOFTWARE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE),
            (float)vp->dpi, (float)vp->dpi,
            D2D1_RENDER_TARGET_USAGE_GDI_COMPATIBLE);
        if (FAILED(vp->d2d->CreateDCRenderTarget(&props, &vp->dc_rt)) || !vp->dc_rt) {
            return 0;
        }
        vp->using_software = 1;
        if (vp->paint_count == 0) vp->gfx_init_us += vp_qpc_us(t0, vp_qpc_now());
    }
    vp->dc_rt->SetDpi((float)vp->dpi, (float)vp->dpi);
    return ensure_brushes(vp, vp->dc_rt, &vp->dc_brushes, vp->dark_theme);
}

typedef struct DirtyBand {
    int32_t y0;
    int32_t y1;
} DirtyBand;

static void add_dirty_band(DirtyBand *bands, int *count, int cap, int32_t y0, int32_t y1, int32_t max_h) {
    if (y0 < 0) y0 = 0;
    if (y1 > max_h) y1 = max_h;
    if (y1 <= y0) return;
    for (int i = 0; i < *count; ++i) {
        if (y0 <= bands[i].y1 + 2 && y1 >= bands[i].y0 - 2) {
            if (y0 < bands[i].y0) bands[i].y0 = y0;
            if (y1 > bands[i].y1) bands[i].y1 = y1;
            // Re-merge any subsequent overlapping bands.
            for (int j = i + 1; j < *count; ) {
                if (bands[j].y0 <= bands[i].y1 + 2 && bands[j].y1 >= bands[i].y0 - 2) {
                    if (bands[j].y0 < bands[i].y0) bands[i].y0 = bands[j].y0;
                    if (bands[j].y1 > bands[i].y1) bands[i].y1 = bands[j].y1;
                    bands[j] = bands[--(*count)];
                } else {
                    ++j;
                }
            }
            return;
        }
    }
    if (*count < cap) {
        bands[(*count)++] = { y0, y1 };
    } else {
        // Fallback: collapse into bounding band.
        int32_t lo = y0, hi = y1;
        for (int i = 0; i < *count; ++i) {
            if (bands[i].y0 < lo) lo = bands[i].y0;
            if (bands[i].y1 > hi) hi = bands[i].y1;
        }
        bands[0] = { lo, hi };
        *count = 1;
    }
}

static int render_back_buffer(NpViewport *vp, uint32_t w, uint32_t h) {
    if (!ensure_back_buffer(vp, w, h)) return 0;
    if (!ensure_dc_target(vp)) return 0;

    vp->width_px = w;
    vp->height_px = h;

    float scale = (vp->dpi >= 48 ? (float)vp->dpi : 96.0f) / 96.0f;
    float view_w = vp_width_dip(vp);
    float view_h = vp_height_dip(vp);
    uint64_t env_hash = vp_env_hash(vp, w, h);

    // Build metadata for current visible lines.
    PaintedLineMeta stack_cur[128];
    PaintedLineMeta *cur = stack_cur;
    uint32_t cur_count = 0;
    if (vp->active_count > 128) {
        cur = (PaintedLineMeta *)malloc(sizeof(PaintedLineMeta) * vp->active_count);
        if (!cur) return 0;
    }
    for (uint32_t i = 0; i < vp->active_count; ++i) {
        const ActiveLine *al = &vp->active[i];
        float draw_y = al->y_dip - vp->scroll_y_dip;
        if (draw_y + al->height_dip < 0.0f) continue;
        if (draw_y > view_h) break;
        PaintedLineMeta m;
        m.line_index = al->line_index;
        m.base_u16 = al->base_u16;
        m.content_hash = vp_line_content_hash(vp, al);
        m.draw_y = draw_y;
        m.height_dip = al->height_dip;
        m.top_px = (int32_t)floorf(draw_y * scale);
        m.bottom_px = (int32_t)ceilf((draw_y + al->height_dip) * scale);
        cur[cur_count++] = m;
    }

    RECT rc = { 0, 0, (LONG)w, (LONG)h };
    int ok = 1;
    if (!vp->back_valid || vp->back_env_hash != env_hash || vp->comp_item_count > 0) {
        if (FAILED(vp->dc_rt->BindDC(vp->back_dc, &rc))) {
            ok = 0;
        } else {
            vp->dc_rt->BeginDraw();
            draw_with_target(vp, vp->dc_rt, &vp->dc_brushes);
            ok = SUCCEEDED(vp->dc_rt->EndDraw()) ? 1 : 0;
        }
    } else {
        DirtyBand dirty[8];
        int dirty_count = 0;

        // Detect uniform integer-pixel vertical scroll shift for DIB memmove scroll-blit.
        int did_scroll_blit = 0;
        if (vp->back_line_count > 0 && cur_count > 0) {
            int32_t cand_dy = 0;
            float cand_dy_dip = 0.0f;
            int found_cand = 0;
            for (uint32_t i = 0; i < cur_count && !found_cand; ++i) {
                for (uint32_t j = 0; j < vp->back_line_count; ++j) {
                    const PaintedLineMeta *p = &vp->back_lines[j];
                    if (p->content_hash != 0 &&
                        p->line_index == cur[i].line_index &&
                        p->base_u16 == cur[i].base_u16 &&
                        p->content_hash == cur[i].content_hash) {
                        float dy_dip = cur[i].draw_y - p->draw_y;
                        float dy_f = dy_dip * scale;
                        int32_t dy_px = (int32_t)lrintf(dy_f);
                        if (dy_px != 0 && abs(dy_px) < (int32_t)h && fabsf(dy_f - (float)dy_px) < 0.01f) {
                            cand_dy = dy_px;
                            cand_dy_dip = dy_dip;
                            found_cand = 1;
                        }
                        break;
                    }
                }
            }
            if (found_cand) {
                uint32_t matches = 0;
                for (uint32_t i = 0; i < cur_count; ++i) {
                    for (uint32_t j = 0; j < vp->back_line_count; ++j) {
                        const PaintedLineMeta *p = &vp->back_lines[j];
                        if (p->content_hash != 0 &&
                            p->line_index == cur[i].line_index &&
                            p->base_u16 == cur[i].base_u16 &&
                            p->content_hash == cur[i].content_hash &&
                            p->top_px >= 0 && p->bottom_px <= (int32_t)h &&
                            fabsf((cur[i].draw_y - p->draw_y) * scale - (float)cand_dy) < 0.01f) {
                            matches++;
                            break;
                        }
                    }
                }
                if (matches >= 2 || (matches > 0 && matches * 2 >= cur_count)) {
                    GdiFlush();
                    size_t stride = (size_t)w * 4;
                    uint8_t *bytes = (uint8_t *)vp->back_bits;
                    if (cand_dy > 0) {
                        uint32_t shift = (uint32_t)cand_dy;
                        memmove(bytes + (size_t)shift * stride, bytes, (size_t)(h - shift) * stride);
                        add_dirty_band(dirty, &dirty_count, 8, 0, cand_dy + 1, (int32_t)h);
                    } else {
                        uint32_t shift = (uint32_t)(-cand_dy);
                        memmove(bytes, bytes + (size_t)shift * stride, (size_t)(h - shift) * stride);
                        add_dirty_band(dirty, &dirty_count, 8, (int32_t)(h - shift) - 1, (int32_t)h, (int32_t)h);
                    }
                    for (uint32_t j = 0; j < vp->back_line_count; ++j) {
                        PaintedLineMeta *p = &vp->back_lines[j];
                        if (p->top_px < 0 || p->bottom_px > (int32_t)h) {
                            // Partially clipped before shift: invalidate so newly revealed pixels redraw.
                            p->content_hash = 0;
                        } else {
                            p->draw_y += cand_dy_dip;
                            p->top_px += cand_dy;
                            p->bottom_px += cand_dy;
                            if (p->bottom_px <= 0 || p->top_px >= (int32_t)h) p->content_hash = 0;
                        }
                    }
                    did_scroll_blit = 1;
                }
            }
        }

        // Mark every changed, new, or moved current line dirty.
        for (uint32_t i = 0; i < cur_count; ++i) {
            int unchanged = 0;
            for (uint32_t j = 0; j < vp->back_line_count; ++j) {
                const PaintedLineMeta *p = &vp->back_lines[j];
                if (p->content_hash == cur[i].content_hash &&
                    p->line_index == cur[i].line_index &&
                    p->base_u16 == cur[i].base_u16 &&
                    fabsf(p->draw_y - cur[i].draw_y) < 0.001f &&
                    fabsf(p->height_dip - cur[i].height_dip) < 0.001f) {
                    unchanged = 1;
                    break;
                }
            }
            if (!unchanged) {
                add_dirty_band(dirty, &dirty_count, 8, cur[i].top_px - 1, cur[i].bottom_px + 1, (int32_t)h);
            }
        }
        // Mark vacated bands from previous lines that no longer match.
        for (uint32_t j = 0; j < vp->back_line_count; ++j) {
            const PaintedLineMeta *p = &vp->back_lines[j];
            if (p->content_hash == 0 && !did_scroll_blit) continue;
            if (p->bottom_px <= 0 || p->top_px >= (int32_t)h) continue;
            int kept = 0;
            if (p->content_hash != 0) {
                for (uint32_t i = 0; i < cur_count; ++i) {
                    if (p->content_hash == cur[i].content_hash &&
                        p->line_index == cur[i].line_index &&
                        p->base_u16 == cur[i].base_u16 &&
                        fabsf(p->draw_y - cur[i].draw_y) < 0.001f &&
                        fabsf(p->height_dip - cur[i].height_dip) < 0.001f) {
                        kept = 1;
                        break;
                    }
                }
            }
            if (!kept) {
                add_dirty_band(dirty, &dirty_count, 8, p->top_px - 1, p->bottom_px + 1, (int32_t)h);
            }
        }

        if (dirty_count > 0) {
            float gutter_w = np_vp_gutter_width_dip(vp);
            float origin_x = vp_text_origin_x(vp);
            for (int b = 0; b < dirty_count && ok; ++b) {
                RECT band_rc = { 0, dirty[b].y0, (LONG)w, dirty[b].y1 };
                if (FAILED(vp->dc_rt->BindDC(vp->back_dc, &band_rc))) {
                    ok = 0;
                    break;
                }
                float top_dip = (float)dirty[b].y0 / scale;
                float bot_dip = (float)dirty[b].y1 / scale;
                vp->dc_rt->BeginDraw();
                vp->dc_rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);
                vp->dc_rt->SetTransform(D2D1::Matrix3x2F::Translation(0.0f, -top_dip));
                D2D1_RECT_F band_dip = D2D1::RectF(0.0f, top_dip, view_w, bot_dip);
                vp->dc_rt->FillRectangle(band_dip, vp->dc_brushes.page);
                if (gutter_w > 0.0f) {
                    D2D1_RECT_F gclip = D2D1::RectF(0.0f, top_dip, gutter_w, bot_dip);
                    vp->dc_rt->FillRectangle(gclip, vp->dc_brushes.gutter_bg);
                }
                for (uint32_t i = 0; i < vp->active_count; ++i) {
                    const ActiveLine *al = &vp->active[i];
                    float draw_y = al->y_dip - vp->scroll_y_dip;
                    if (draw_y + al->height_dip < top_dip - 1.0f) continue;
                    if (draw_y > bot_dip + 1.0f) break;
                    draw_line_item(vp, vp->dc_rt, &vp->dc_brushes, al, draw_y, view_w, view_h, gutter_w, origin_x);
                }
                vp->dc_rt->SetTransform(D2D1::Matrix3x2F::Identity());
                if (FAILED(vp->dc_rt->EndDraw())) ok = 0;
            }
        }
    }

    if (ok) {
        if (cur_count > vp->back_line_cap) {
            PaintedLineMeta *grown = (PaintedLineMeta *)realloc(vp->back_lines, sizeof(PaintedLineMeta) * cur_count);
            if (grown) {
                vp->back_lines = grown;
                vp->back_line_cap = cur_count;
            }
        }
        if (vp->back_lines && cur_count <= vp->back_line_cap) {
            if (cur_count > 0) memcpy(vp->back_lines, cur, sizeof(PaintedLineMeta) * cur_count);
            vp->back_line_count = cur_count;
            vp->back_env_hash = env_hash;
            vp->back_valid = 1;
            vp->back_dirty = 0;
        } else {
            vp->back_valid = 0;
            vp->back_dirty = 1;
        }
    } else {
        vp->back_valid = 0;
        vp->back_dirty = 1;
    }

    if (cur != stack_cur) free(cur);
    return ok;
}

// Forward declarations for UI Automation provider teardown/lookup.
static IRawElementProviderSimple *vp_ensure_uia(NpViewport *vp);
static void vp_disconnect_uia(NpViewport *vp);

static void vp_handle_mouse_click(NpViewport *vp, HWND hwnd, LPARAM lp, int is_dblclk) {
    SetFocus(hwnd);
    int x_px = GET_X_LPARAM(lp);
    int y_px = GET_Y_LPARAM(lp);
    float scale = 96.0f / (vp->dpi >= 48 ? (float)vp->dpi : 96.0f);
    float x_dip = (float)x_px * scale;
    float y_dip = (float)y_px * scale;

    DWORD now = GetTickCount();
    int dx = abs(x_px - vp->last_click_pt.x);
    int dy = abs(y_px - vp->last_click_pt.y);
    int near_prev = (now - vp->last_click_tick) <= GetDoubleClickTime() &&
                    dx <= GetSystemMetrics(SM_CXDOUBLECLK) &&
                    dy <= GetSystemMetrics(SM_CYDOUBLECLK);
    if (is_dblclk) {
        vp->click_streak = 2;
    } else if (near_prev && vp->click_streak == 2) {
        vp->click_streak = 3;
    } else {
        vp->click_streak = 1;
    }
    vp->last_click_tick = now;
    vp->last_click_pt.x = x_px;
    vp->last_click_pt.y = y_px;

    // Clicking a fold chevron in the gutter toggles folding for that logical line.
    float gw = np_vp_gutter_width_dip(vp);
    if (!is_dblclk && gw > 0.0f && x_dip < gw && vp->active_count > 0) {
        float doc_y = y_dip + vp->scroll_y_dip;
        for (uint32_t i = 0; i < vp->active_count; ++i) {
            if (doc_y >= vp->active[i].y_dip && doc_y < vp->active[i].y_dip + vp->active[i].height_dip) {
                if (vp->active[i].fold_marker > 0) {
                    NpInputEvent ev;
                    memset(&ev, 0, sizeof(ev));
                    ev.kind = NP_IN_TOGGLE_FOLD;
                    ev.line_index = vp->active[i].line_index;
                    vp_emit_input(vp, &ev);
                    return;
                }
                break;
            }
        }
    }

    NpHitTest ht;
    if (np_vp_hit_test(vp, x_dip, y_dip, &ht)) {
        NpInputEvent ev;
        memset(&ev, 0, sizeof(ev));
        ev.kind = NP_IN_MOUSE_DOWN;
        ev.modifiers = vp_current_modifiers();
        ev.click_count = vp->click_streak;
        ev.line_index = ht.line_index;
        ev.col_u16 = ht.col_u16;
        vp_emit_input(vp, &ev);
    }
    if (vp->click_streak == 1) {
        vp->mouse_dragging = 1;
        SetCapture(hwnd);
    }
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
    case NP_OBSERVE_FRAME:
        if (!vp) return 0;
        switch (wp) {
        case NP_EDIT_REVISION: return (LRESULT)vp->ready_revision;
        case NP_PAINT_REVISION: return (LRESULT)vp->painted_revision;
        case NP_SCROLL_PAINT: return (LRESULT)vp->scroll_paints;
        case NP_PAINT_COUNT: return (LRESULT)vp->paint_count;
        case NP_TIME_WINDOW_US: return (LRESULT)vp->window_create_us;
        case NP_TIME_GFX_US: return (LRESULT)vp->gfx_init_us;
        case NP_TIME_FIRST_PAINT_US: return (LRESULT)vp->first_paint_us;
        }
        return 0;
    case WM_GETDLGCODE:
        return DLGC_WANTALLKEYS | DLGC_WANTCHARS | DLGC_WANTARROWS | DLGC_WANTTAB;
    case WM_GETOBJECT:
        if (vp && (LONG)lp == UiaRootObjectId) {
            IRawElementProviderSimple *prov = vp_ensure_uia(vp);
            if (prov) {
                return UiaReturnRawElementProvider(hwnd, wp, lp, prov);
            }
        }
        break;
    case WM_KEYDOWN:
        if (vp) {
            uint32_t mods = vp_current_modifiers();
            int ctrl = (mods & NP_MOD_CTRL) != 0;
            int alt = (mods & NP_MOD_ALT) != 0;
            NpInputEvent ev;
            memset(&ev, 0, sizeof(ev));
            ev.modifiers = mods;

            if (vp->comp_item_count > 0 && !ctrl && !alt) {
                if (wp == VK_UP)     { ev.kind = NP_IN_COMPLETE_MOVE; ev.motion = 0; vp_emit_input(vp, &ev); return 0; }
                if (wp == VK_DOWN)   { ev.kind = NP_IN_COMPLETE_MOVE; ev.motion = 1; vp_emit_input(vp, &ev); return 0; }
                if (wp == VK_RETURN || wp == VK_TAB) { ev.kind = NP_IN_COMPLETE_ACCEPT; vp_emit_input(vp, &ev); return 0; }
                if (wp == VK_ESCAPE) { ev.kind = NP_IN_COMPLETE_DISMISS; vp_emit_input(vp, &ev); return 0; }
            }

            if (ctrl && !alt) {
                switch (wp) {
                case 'Z': ev.kind = (mods & NP_MOD_SHIFT) ? NP_IN_REDO : NP_IN_UNDO; vp_emit_input(vp, &ev); return 0;
                case 'Y': ev.kind = NP_IN_REDO; vp_emit_input(vp, &ev); return 0;
                case 'X': ev.kind = NP_IN_CUT; vp_emit_input(vp, &ev); return 0;
                case 'C': ev.kind = NP_IN_COPY; vp_emit_input(vp, &ev); return 0;
                case 'V': ev.kind = NP_IN_PASTE; vp_emit_input(vp, &ev); return 0;
                case 'A': ev.kind = NP_IN_SELECT_ALL; vp_emit_input(vp, &ev); return 0;
                default: break;
                }
            }
            switch (wp) {
            case VK_LEFT:   ev.kind = NP_IN_KEY_MOTION; ev.motion = ctrl ? NP_MOTION_WORD_LEFT : NP_MOTION_LEFT; vp_emit_input(vp, &ev); return 0;
            case VK_RIGHT:  ev.kind = NP_IN_KEY_MOTION; ev.motion = ctrl ? NP_MOTION_WORD_RIGHT : NP_MOTION_RIGHT; vp_emit_input(vp, &ev); return 0;
            case VK_UP:     ev.kind = NP_IN_KEY_MOTION; ev.motion = NP_MOTION_UP; vp_emit_input(vp, &ev); return 0;
            case VK_DOWN:   ev.kind = NP_IN_KEY_MOTION; ev.motion = NP_MOTION_DOWN; vp_emit_input(vp, &ev); return 0;
            case VK_HOME:   ev.kind = NP_IN_KEY_MOTION; ev.motion = ctrl ? NP_MOTION_DOC_START : NP_MOTION_LINE_START; vp_emit_input(vp, &ev); return 0;
            case VK_END:    ev.kind = NP_IN_KEY_MOTION; ev.motion = ctrl ? NP_MOTION_DOC_END : NP_MOTION_LINE_END; vp_emit_input(vp, &ev); return 0;
            case VK_PRIOR:  ev.kind = NP_IN_KEY_MOTION; ev.motion = NP_MOTION_PAGE_UP; vp_emit_input(vp, &ev); return 0;
            case VK_NEXT:   ev.kind = NP_IN_KEY_MOTION; ev.motion = NP_MOTION_PAGE_DOWN; vp_emit_input(vp, &ev); return 0;
            case VK_BACK:   ev.kind = ctrl ? NP_IN_WORD_BACKSPACE : NP_IN_BACKSPACE; vp_emit_input(vp, &ev); return 0;
            case VK_DELETE: ev.kind = ctrl ? NP_IN_WORD_DELETE : NP_IN_DELETE; vp_emit_input(vp, &ev); return 0;
            case VK_RETURN: ev.kind = NP_IN_ENTER; vp_emit_input(vp, &ev); return 0;
            case VK_TAB:    ev.kind = NP_IN_TAB; vp_emit_input(vp, &ev); return 0;
            case VK_ESCAPE: ev.kind = NP_IN_ESCAPE; vp_emit_input(vp, &ev); return 0;
            default: break;
            }
        }
        break;
    case WM_CHAR:
        if (vp) {
            wchar_t ch = (wchar_t)wp;
            if (ch < 0x20 || ch == 0x7F) {
                vp->pending_high_surrogate = 0;
                return 0;
            }
            if (ch >= 0xD800 && ch <= 0xDBFF) {
                vp->pending_high_surrogate = ch;
                return 0;
            }
            NpInputEvent ev;
            memset(&ev, 0, sizeof(ev));
            ev.kind = NP_IN_TEXT;
            ev.modifiers = vp_current_modifiers();
            if (ch >= 0xDC00 && ch <= 0xDFFF) {
                if (vp->pending_high_surrogate) {
                    ev.text[0] = vp->pending_high_surrogate;
                    ev.text[1] = ch;
                    ev.text_len = 2;
                    vp->pending_high_surrogate = 0;
                    vp_emit_input(vp, &ev);
                }
                return 0;
            }
            vp->pending_high_surrogate = 0;
            ev.text[0] = ch;
            ev.text_len = 1;
            vp_emit_input(vp, &ev);
            return 0;
        }
        return 0;
    case WM_UNICHAR:
        if (wp == UNICODE_NOCHAR) return TRUE;
        if (vp && wp >= 0x20 && wp != 0x7F && wp <= 0x10FFFF) {
            NpInputEvent ev;
            memset(&ev, 0, sizeof(ev));
            ev.kind = NP_IN_TEXT;
            if (wp <= 0xFFFF) {
                ev.text[0] = (wchar_t)wp;
                ev.text_len = 1;
            } else {
                uint32_t u = (uint32_t)(wp - 0x10000);
                ev.text[0] = (wchar_t)(0xD800 + (u >> 10));
                ev.text[1] = (wchar_t)(0xDC00 + (u & 0x3FF));
                ev.text_len = 2;
            }
            vp_emit_input(vp, &ev);
        }
        return 0;
    case WM_LBUTTONDOWN:
        if (vp) vp_handle_mouse_click(vp, hwnd, lp, 0);
        return 0;
    case WM_LBUTTONDBLCLK:
        if (vp) vp_handle_mouse_click(vp, hwnd, lp, 1);
        return 0;
    case WM_MOUSEMOVE:
        if (vp && vp->mouse_dragging) {
            int x_px = GET_X_LPARAM(lp);
            int y_px = GET_Y_LPARAM(lp);
            float scale = 96.0f / (vp->dpi >= 48 ? (float)vp->dpi : 96.0f);
            NpHitTest ht;
            if (np_vp_hit_test(vp, (float)x_px * scale, (float)y_px * scale, &ht)) {
                NpInputEvent ev;
                memset(&ev, 0, sizeof(ev));
                ev.kind = NP_IN_MOUSE_DRAG;
                ev.modifiers = vp_current_modifiers();
                ev.line_index = ht.line_index;
                ev.col_u16 = ht.col_u16;
                vp_emit_input(vp, &ev);
            }
        }
        return 0;
    case WM_LBUTTONUP:
        if (vp && vp->mouse_dragging) {
            vp->mouse_dragging = 0;
            ReleaseCapture();
        }
        return 0;
    case WM_CAPTURECHANGED:
        if (vp) vp->mouse_dragging = 0;
        return 0;
    case WM_IME_STARTCOMPOSITION:
        if (vp) {
            if (vp->comp_item_count > 0) {
                vp->comp_item_count = 0;
                vp->comp_selected = 0;
                vp->back_dirty = 1;
                NpInputEvent dim;
                memset(&dim, 0, sizeof(dim));
                dim.kind = NP_IN_COMPLETE_DISMISS;
                vp_emit_input(vp, &dim);
            }
            vp->ime_composing = 1;
            vp_update_ime_window(vp);
            NpInputEvent ev;
            memset(&ev, 0, sizeof(ev));
            ev.kind = NP_IN_IME_START;
            vp_emit_input(vp, &ev);
            return 0;
        }
        break;
    case WM_IME_COMPOSITION:
        if (vp) {
            HIMC himc = ImmGetContext(hwnd);
            if (himc) {
                if (lp == 0) {
                    vp->ime_composing = 0;
                    NpInputEvent ev;
                    memset(&ev, 0, sizeof(ev));
                    ev.kind = NP_IN_IME_CANCEL;
                    vp_emit_input(vp, &ev);
                }
                if (lp & GCS_RESULTSTR) {
                    NpInputEvent ev = {};
                    ev.kind = NP_IN_IME_COMMIT;
                    if (!vp_read_composition(himc, GCS_RESULTSTR, &ev)) {
                        ImmReleaseContext(hwnd, himc);
                        return 0;
                    }
                    vp->ime_composing = 0;
                    vp_emit_input(vp, &ev);
                }
                if (lp & GCS_COMPSTR) {
                    NpInputEvent ev = {};
                    ev.kind = NP_IN_IME_UPDATE;
                    if (!vp_read_composition(himc, GCS_COMPSTR, &ev)) {
                        ImmReleaseContext(hwnd, himc);
                        return 0;
                    }
                    LONG cur = ImmGetCompositionStringW(himc, GCS_CURSORPOS, NULL, 0);
                    ev.cursor_u16 = cur >= 0 ? (uint32_t)cur : ev.text_len;
                    if (ev.cursor_u16 > ev.text_len) ev.cursor_u16 = ev.text_len;
                    vp->ime_composing = 1;
                    vp_emit_input(vp, &ev);
                    vp_update_ime_window(vp);
                }
                ImmReleaseContext(hwnd, himc);
            }
            return 0;
        }
        break;
    case WM_IME_ENDCOMPOSITION:
        if (vp) {
            if (vp->ime_composing) {
                vp->ime_composing = 0;
                NpInputEvent ev;
                memset(&ev, 0, sizeof(ev));
                ev.kind = NP_IN_IME_CANCEL;
                vp_emit_input(vp, &ev);
            }
            return 0;
        }
        break;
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
                vp->back_dirty = 1;
                vp->needs_sync = 1;
                PostMessageW(hwnd, WM_NULL, 0, 0);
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
                    vp->back_dirty = 1;
                    InvalidateRect(hwnd, NULL, FALSE);
                }
            }
        }
        return 0;
    case WM_MOUSEWHEEL:
        if (vp) {
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            float step = -(float)delta / (float)WHEEL_DELTA * vp->base_line_height_dip * 3.0f;
            vp->pending_wheel_dip += step;
            if (vp->engine_hosted) {
                vp->needs_sync = 1;
                PostMessageW(hwnd, WM_NULL, 0, 0);
            } else {
                vp->scroll_y_dip += take_whole_pixels(vp, &vp->pending_wheel_dip);
                clamp_scroll(vp);
                vp->back_dirty = 1;
                InvalidateRect(hwnd, NULL, FALSE);
            }
        }
        return 0;
    case WM_MOUSEHWHEEL:
        if (vp && !vp->word_wrap) {
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            float step = (float)delta / (float)WHEEL_DELTA * vp->base_char_width_dip * 6.0f;
            if (vp->engine_hosted) {
                vp->pending_horizontal += step;
                vp->needs_sync = 1;
                PostMessageW(hwnd, WM_NULL, 0, 0);
                return 0;
            }
            vp->scroll_x_dip += step;
            clamp_scroll(vp);
            vp->back_dirty = 1;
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
        HDC hdc = BeginPaint(hwnd, &ps);
        int drawn = 0;
        if (vp) {
            if (vp->engine_hosted && vp->active_count == 0) {
                // Paint theme background with GDI before first frame is pushed (avoids D2D init before ShowWindow).
                COLORREF bg = vp->dark_theme ? RGB(0x18, 0x1a, 0x1f) : RGB(0xff, 0xff, 0xff);
                HBRUSH br = CreateSolidBrush(bg);
                if (br) { FillRect(hdc, &ps.rcPaint, br); DeleteObject(br); }
            } else {
                uint64_t t0 = vp->paint_count == 0 ? vp_qpc_now() : 0;
                uint64_t gfx_before = vp->gfx_init_us;
                RECT rc;
                GetClientRect(hwnd, &rc);
                uint32_t w = rc.right > rc.left ? (uint32_t)(rc.right - rc.left) : 0;
                uint32_t h = rc.bottom > rc.top ? (uint32_t)(rc.bottom - rc.top) : 0;
                if (w > 0 && h > 0) {
                    int need_update = !vp->back_valid || vp->back_dirty || vp->back_w != w || vp->back_h != h;
                    drawn = need_update ? render_back_buffer(vp, w, h) : 1;
                    if (drawn && vp->back_dc) {
                        int pw = ps.rcPaint.right - ps.rcPaint.left;
                        int ph = ps.rcPaint.bottom - ps.rcPaint.top;
                        if (pw > 0 && ph > 0) {
                            BitBlt(hdc, ps.rcPaint.left, ps.rcPaint.top, pw, ph,
                                   vp->back_dc, ps.rcPaint.left, ps.rcPaint.top, SRCCOPY);
                        }
                    }
                }
                if (drawn && vp->paint_count == 0 && t0 != 0) {
                    uint64_t total_us = vp_qpc_us(t0, vp_qpc_now());
                    uint64_t gfx_delta = vp->gfx_init_us - gfx_before;
                    vp->first_paint_us = total_us > gfx_delta ? (total_us - gfx_delta) : 0;
                }
            }
        }
        EndPaint(hwnd, &ps);
        if (drawn && vp->active_count) {
            const ActiveLine &top = vp->active[0];
            if (vp->painted_top != top.line_index || vp->painted_y != vp->scroll_y_dip ||
                vp->painted_base != top.base_u16) ++vp->scroll_paints;
            vp->painted_top = top.line_index;
            vp->painted_base = top.base_u16;
            vp->painted_y = vp->scroll_y_dip;
            vp->painted_revision = vp->ready_revision;
            ++vp->paint_count;
        }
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
    vp->using_software = 1;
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
    vp->base_line_height_dip = 19.0f;
    vp->base_char_width_dip = 8.8f;
    vp->back_dirty = 1;
    wcsncpy_s(vp->acc_name, 256, L"Text Editor", _TRUNCATE);
    return vp;
}

void np_vp_record_window_us(NpViewport *vp, uint64_t us) {
    if (vp) vp->window_create_us = us;
}

void np_vp_destroy(NpViewport *vp) {
    if (!vp) return;
    vp_disconnect_uia(vp);
    if (vp->hwnd) {
        DestroyWindow(vp->hwnd);
        vp->hwnd = NULL;
    }
    free(vp->acc_text);
    vp->acc_text = NULL;
    free_active_lines(vp);
    clear_layout_cache(vp);
    np_vp_clear_input(vp);
    discard_hwnd_target(vp);
    free(vp->back_lines);
    vp->back_lines = NULL;
    vp->back_line_count = 0;
    vp->back_line_cap = 0;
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
    wc.style = CS_DBLCLKS;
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

    if (format_changed && vp->format) {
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
    vp->back_dirty = 1;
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
    vp->back_dirty = 1;
}

void np_vp_set_viewport_size(NpViewport *vp, uint32_t width_px, uint32_t height_px) {
    if (!vp) return;
    uint32_t nw = width_px > 0 ? width_px : 1;
    uint32_t nh = height_px > 0 ? height_px : 1;
    int width_changed = (vp->width_px != nw);
    int size_changed = width_changed || (vp->height_px != nh);
    vp->width_px = nw;
    vp->height_px = nh;
    if (vp->hwnd_rt) {
        vp->hwnd_rt->Resize(D2D1::SizeU(vp->width_px, vp->height_px));
    }
    if (width_changed && vp->word_wrap) {
        relayout_active_lines(vp);
    }
    clamp_scroll(vp);
    if (size_changed) vp->back_dirty = 1;
}

void np_vp_set_scroll(NpViewport *vp, float scroll_y_dip, float scroll_x_dip) {
    if (!vp) return;
    float old_y = vp->scroll_y_dip, old_x = vp->scroll_x_dip;
    vp->scroll_y_dip = scroll_y_dip;
    vp->scroll_x_dip = scroll_x_dip;
    clamp_scroll(vp);
    if (vp->scroll_y_dip != old_y || vp->scroll_x_dip != old_x) {
        vp->back_dirty = 1;
        if (vp->hwnd) InvalidateRect(vp->hwnd, NULL, FALSE);
    }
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
    vp->back_dirty = 1;
    if (vp->hwnd) InvalidateRect(vp->hwnd, NULL, FALSE);
    return 1;
}

int np_vp_render_hwnd(NpViewport *vp) {
    if (!vp || !vp->hwnd) return 0;
    RECT rc;
    GetClientRect(vp->hwnd, &rc);
    uint32_t w = rc.right > rc.left ? (uint32_t)(rc.right - rc.left) : 0;
    uint32_t h = rc.bottom > rc.top ? (uint32_t)(rc.bottom - rc.top) : 0;
    if (w == 0 || h == 0) return 0;
    if (!render_back_buffer(vp, w, h)) return 0;
    HDC hdc = GetDC(vp->hwnd);
    if (!hdc) return 0;
    BitBlt(hdc, 0, 0, (int)w, (int)h, vp->back_dc, 0, 0, SRCCOPY);
    ReleaseDC(vp->hwnd, hdc);
    return 1;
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

int np_vp_copy_back_buffer(NpViewport *vp, uint32_t *bgra_pixels, uint32_t width_px, uint32_t height_px) {
    if (!vp || !bgra_pixels || !vp->back_valid || !vp->back_bits) return 0;
    if (vp->back_w != width_px || vp->back_h != height_px) return 0;
    GdiFlush();
    memcpy(bgra_pixels, vp->back_bits, (size_t)width_px * (size_t)height_px * 4);
    return 1;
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

    float origin_x = vp_text_origin_x(vp);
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
    out->col_u16 = (uint32_t)(target->base_u16 + col);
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

    if (col_u16 < al->base_u16) return 0;
    col_u16 -= (uint32_t)al->base_u16;
    if (col_u16 > al->text_len) col_u16 = al->text_len;
    FLOAT cx = 0.0f, cy = 0.0f;
    DWRITE_HIT_TEST_METRICS cm;
    memset(&cm, 0, sizeof(cm));
    if (FAILED(layout->HitTestTextPosition(col_u16, FALSE, &cx, &cy, &cm))) return 0;

    float origin_x = vp_text_origin_x(vp);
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
    if (!al || (uint64_t)start_u16 + len_u16 <= al->base_u16) return 0;
    if (start_u16 < al->base_u16) {
        len_u16 -= (uint32_t)al->base_u16 - start_u16;
        start_u16 = 0;
    } else start_u16 -= (uint32_t)al->base_u16;
    if (start_u16 >= al->text_len) return 0;
    IDWriteTextLayout *layout = vp->cache[al->cache_slot].layout;
    if (!layout) return 0;

    if (len_u16 > al->text_len - start_u16) len_u16 = al->text_len - start_u16;
    float origin_x = vp_text_origin_x(vp);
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
    vp->ready_revision = vp->revision;
    recompute_line_positions(vp);
    clamp_scroll(vp);
    vp->back_dirty = 1;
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

void np_vp_line_origin(uint64_t handle, uint32_t slot, uint64_t base) {
    NpViewport *vp = (NpViewport *)(uintptr_t)handle;
    if (vp && slot < vp->active_count) vp->active[slot].base_u16 = base;
}

float np_vp_take_horizontal(uint64_t handle) {
    NpViewport *vp = (NpViewport *)(uintptr_t)handle;
    if (!vp) return 0;
    float step = vp->pending_horizontal;
    vp->pending_horizontal = 0;
    return step;
}

void np_vp_adjust_scroll(uint64_t handle, int32_t reveal, uint64_t line, uint32_t col,
                         float *out, size_t count) {
    NpViewport *vp = (NpViewport *)(uintptr_t)handle;
    if (!vp || !out || count < 4) return;
    float w = vp_width_dip(vp), h = vp_height_dip(vp);
    NpCaretRect cr;
    if (reveal && np_vp_caret_rect(vp, line, col, &cr)) {
        float left = np_vp_gutter_width_dip(vp) + vp->padding_x_dip;
        float dx = cr.x_dip < left ? cr.x_dip - left : fmaxf(0, cr.x_dip + vp->padding_x_dip - w);
        float dy = cr.y_dip < vp->padding_y_dip ? cr.y_dip - vp->padding_y_dip :
                   fmaxf(0, cr.y_dip + cr.height_dip + vp->padding_y_dip - h);
        np_vp_set_scroll(vp, vp->scroll_y_dip + dy, vp->scroll_x_dip + dx);
    }
    out[0] = vp->scroll_y_dip;
    out[1] = vp->scroll_x_dip;
    out[2] = vp->active_count ? vp->active[0].height_dip : 0;
    out[3] = fmaxf(0, vp->max_line_width_dip + np_vp_gutter_width_dip(vp) - w);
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

// ---------------------------------------------------------------------------
// Phase 4: Windows UI Automation Provider (IRawElementProviderSimple + IValueProvider + ITextProvider)
// ---------------------------------------------------------------------------

class VpUiaTextRange : public ITextRangeProvider {
    LONG refs_;
    NpViewport *vp_;
    VpUiaProvider *owner_;
    uint64_t doc_epoch_;
    uint32_t start_;
    uint32_t end_;

public:
    static void *operator new(size_t n) { return malloc(n); }
    static void operator delete(void *p) { free(p); }

    VpUiaTextRange(NpViewport *vp, VpUiaProvider *owner, uint32_t s, uint32_t e);
    ~VpUiaTextRange();

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override {
        if (!ppv) return E_POINTER;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_ITextRangeProvider)) {
            *ppv = static_cast<ITextRangeProvider *>(this);
            AddRef();
            return S_OK;
        }
        *ppv = NULL;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return (ULONG)InterlockedIncrement(&refs_); }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = (ULONG)InterlockedDecrement(&refs_);
        if (r == 0) delete this;
        return r;
    }

    HRESULT STDMETHODCALLTYPE Clone(ITextRangeProvider **out) override {
        if (!out) return E_POINTER;
        VpUiaTextRange *copy = new VpUiaTextRange(vp_, owner_, start_, end_);
        if (copy) copy->doc_epoch_ = doc_epoch_; // a copy of a stale range stays stale
        *out = copy;
        return copy ? S_OK : E_OUTOFMEMORY;
    }

    HRESULT STDMETHODCALLTYPE Compare(ITextRangeProvider *other, BOOL *ret) override {
        if (!ret) return E_POINTER;
        VpUiaTextRange *o = static_cast<VpUiaTextRange *>(other);
        *ret = (o && o->vp_ == vp_ && o->start_ == start_ && o->end_ == end_) ? TRUE : FALSE;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE CompareEndpoints(TextPatternRangeEndpoint ep, ITextRangeProvider *target,
                                               TextPatternRangeEndpoint target_ep, int *ret) override {
        if (!ret || !target) return E_POINTER;
        VpUiaTextRange *o = static_cast<VpUiaTextRange *>(target);
        uint32_t a = (ep == TextPatternRangeEndpoint_Start) ? start_ : end_;
        uint32_t b = (target_ep == TextPatternRangeEndpoint_Start) ? o->start_ : o->end_;
        *ret = (a < b) ? -1 : (a > b ? 1 : 0);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE ExpandToEnclosingUnit(TextUnit unit) override {
        if (!vp_) return UIA_E_ELEMENTNOTAVAILABLE;
        uint32_t len = vp_->acc_text_len;
        if (start_ > len) start_ = len;
        if (end_ > len) end_ = len;
        if (unit == TextUnit_Document) {
            start_ = 0;
            end_ = len;
            return S_OK;
        }
        if (unit == TextUnit_Line || unit == TextUnit_Paragraph) {
            const wchar_t *t = vp_->acc_text ? vp_->acc_text : L"";
            uint32_t s = start_;
            while (s > 0 && t[s - 1] != L'\n') s--;
            uint32_t e = start_;
            while (e < len && t[e] != L'\n') e++;
            if (e < len && t[e] == L'\n') e++;
            start_ = s;
            end_ = e;
            return S_OK;
        }
        if (unit == TextUnit_Character) {
            if (start_ < len) {
                const wchar_t *t = vp_->acc_text;
                uint32_t step = 1;
                if (t && start_ + 1 < len && t[start_] >= 0xD800 && t[start_] <= 0xDBFF &&
                    t[start_ + 1] >= 0xDC00 && t[start_ + 1] <= 0xDFFF) {
                    step = 2;
                }
                end_ = start_ + step;
            } else {
                end_ = start_;
            }
            return S_OK;
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE FindAttribute(TEXTATTRIBUTEID, VARIANT, BOOL, ITextRangeProvider **out) override {
        if (out) *out = NULL;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE FindText(BSTR, BOOL, BOOL, ITextRangeProvider **out) override {
        if (out) *out = NULL;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetAttributeValue(TEXTATTRIBUTEID, VARIANT *out) override {
        if (!out) return E_POINTER;
        VariantInit(out);
        out->vt = VT_UNKNOWN;
        out->punkVal = NULL;
        return UiaGetReservedNotSupportedValue(&out->punkVal);
    }

    HRESULT STDMETHODCALLTYPE GetBoundingRectangles(SAFEARRAY **out) override {
        if (!out) return E_POINTER;
        *out = NULL;
        if (!vp_ || !vp_->hwnd) return UIA_E_ELEMENTNOTAVAILABLE;
        RECT wr;
        GetClientRect(vp_->hwnd, &wr);
        POINT tl = { wr.left, wr.top };
        ClientToScreen(vp_->hwnd, &tl);
        double vals[4] = { (double)tl.x, (double)tl.y,
                           (double)(wr.right - wr.left), (double)(wr.bottom - wr.top) };
        SAFEARRAY *sa = SafeArrayCreateVector(VT_R8, 0, 4);
        if (!sa) return E_OUTOFMEMORY;
        double *dst = NULL;
        if (SUCCEEDED(SafeArrayAccessData(sa, (void **)&dst))) {
            memcpy(dst, vals, sizeof(vals));
            SafeArrayUnaccessData(sa);
        }
        *out = sa;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetEnclosingElement(IRawElementProviderSimple **out) override;

    HRESULT STDMETHODCALLTYPE GetText(int max_len, BSTR *out) override {
        if (!out) return E_POINTER;
        *out = NULL;
        if (!vp_) return UIA_E_ELEMENTNOTAVAILABLE;
        // Stale ranges from a previous tab/document never expose another document's text.
        if (doc_epoch_ != vp_->acc_doc_epoch) {
            *out = SysAllocStringLen(L"", 0);
            return *out ? S_OK : E_OUTOFMEMORY;
        }
        uint32_t len = vp_->acc_text_len;
        uint32_t s = start_ <= len ? start_ : len;
        uint32_t e = end_ <= len ? end_ : len;
        if (e < s) e = s;
        uint32_t n = e - s;
        if (max_len >= 0 && (uint32_t)max_len < n) n = (uint32_t)max_len;
        *out = SysAllocStringLen(n > 0 && vp_->acc_text ? vp_->acc_text + s : L"", n);
        return *out ? S_OK : E_OUTOFMEMORY;
    }

    HRESULT STDMETHODCALLTYPE Move(TextUnit unit, int count, int *moved) override {
        if (moved) *moved = 0;
        if (!vp_) return UIA_E_ELEMENTNOTAVAILABLE;
        if (unit == TextUnit_Character && count != 0) {
            int64_t next = (int64_t)start_ + count;
            if (next < 0) next = 0;
            if (next > (int64_t)vp_->acc_text_len) next = (int64_t)vp_->acc_text_len;
            int actual = (int)(next - (int64_t)start_);
            start_ = (uint32_t)next;
            end_ = start_;
            if (moved) *moved = actual;
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE MoveEndpointByUnit(TextPatternRangeEndpoint ep, TextUnit, int count, int *moved) override {
        if (moved) *moved = 0;
        if (!vp_) return UIA_E_ELEMENTNOTAVAILABLE;
        uint32_t &target = (ep == TextPatternRangeEndpoint_Start) ? start_ : end_;
        int64_t next = (int64_t)target + count;
        if (next < 0) next = 0;
        if (next > (int64_t)vp_->acc_text_len) next = (int64_t)vp_->acc_text_len;
        int actual = (int)(next - (int64_t)target);
        target = (uint32_t)next;
        if (start_ > end_) {
            if (ep == TextPatternRangeEndpoint_Start) end_ = start_;
            else start_ = end_;
        }
        if (moved) *moved = actual;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE MoveEndpointByRange(TextPatternRangeEndpoint ep, ITextRangeProvider *target,
                                                  TextPatternRangeEndpoint target_ep) override {
        if (!target) return E_POINTER;
        VpUiaTextRange *o = static_cast<VpUiaTextRange *>(target);
        uint32_t val = (target_ep == TextPatternRangeEndpoint_Start) ? o->start_ : o->end_;
        if (ep == TextPatternRangeEndpoint_Start) {
            start_ = val;
            if (end_ < start_) end_ = start_;
        } else {
            end_ = val;
            if (start_ > end_) start_ = end_;
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Select() override {
        if (!vp_ || doc_epoch_ != vp_->acc_doc_epoch) return UIA_E_ELEMENTNOTAVAILABLE;
        vp_->acc_sel_start = start_;
        vp_->acc_sel_end = end_;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE AddToSelection() override { return Select(); }
    HRESULT STDMETHODCALLTYPE RemoveFromSelection() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE ScrollIntoView(BOOL) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE GetChildren(SAFEARRAY **out) override {
        if (!out) return E_POINTER;
        *out = SafeArrayCreateVector(VT_UNKNOWN, 0, 0);
        return *out ? S_OK : E_OUTOFMEMORY;
    }
};

class VpUiaProvider : public IRawElementProviderSimple, public IValueProvider, public ITextProvider {
    LONG refs_;
    NpViewport *vp_;

public:
    static void *operator new(size_t n) { return malloc(n); }
    static void operator delete(void *p) { free(p); }

    explicit VpUiaProvider(NpViewport *vp) : refs_(1), vp_(vp) {}
    void Detach() { vp_ = NULL; }
    NpViewport *Viewport() const { return vp_; }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override {
        if (!ppv) return E_POINTER;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_IRawElementProviderSimple)) {
            *ppv = static_cast<IRawElementProviderSimple *>(this);
            AddRef();
            return S_OK;
        }
        if (IsEqualIID(riid, IID_IValueProvider)) {
            *ppv = static_cast<IValueProvider *>(this);
            AddRef();
            return S_OK;
        }
        if (IsEqualIID(riid, IID_ITextProvider)) {
            *ppv = static_cast<ITextProvider *>(this);
            AddRef();
            return S_OK;
        }
        *ppv = NULL;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return (ULONG)InterlockedIncrement(&refs_); }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = (ULONG)InterlockedDecrement(&refs_);
        if (r == 0) delete this;
        return r;
    }

    // IRawElementProviderSimple
    HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions *ret) override {
        if (!ret) return E_POINTER;
        *ret = (ProviderOptions)(ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID pid, IUnknown **ret) override {
        if (!ret) return E_POINTER;
        *ret = NULL;
        if (!vp_) return UIA_E_ELEMENTNOTAVAILABLE;
        if (pid == UIA_TextPatternId) {
            *ret = static_cast<ITextProvider *>(this);
            AddRef();
            return S_OK;
        }
        if (pid == UIA_ValuePatternId) {
            *ret = static_cast<IValueProvider *>(this);
            AddRef();
            return S_OK;
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID pid, VARIANT *ret) override {
        if (!ret) return E_POINTER;
        VariantInit(ret);
        if (!vp_) return UIA_E_ELEMENTNOTAVAILABLE;
        switch (pid) {
        case UIA_ControlTypePropertyId:
            ret->vt = VT_I4;
            ret->lVal = UIA_DocumentControlTypeId;
            return S_OK;
        case UIA_NamePropertyId:
            ret->vt = VT_BSTR;
            ret->bstrVal = SysAllocString(vp_->acc_name[0] ? vp_->acc_name : L"Text Editor");
            return ret->bstrVal ? S_OK : E_OUTOFMEMORY;
        case UIA_IsKeyboardFocusablePropertyId:
        case UIA_IsTextPatternAvailablePropertyId:
        case UIA_IsValuePatternAvailablePropertyId:
            ret->vt = VT_BOOL;
            ret->boolVal = VARIANT_TRUE;
            return S_OK;
        default:
            return S_OK;
        }
    }
    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple **ret) override {
        if (!ret) return E_POINTER;
        if (!vp_ || !vp_->hwnd) { *ret = NULL; return S_OK; }
        return UiaHostProviderFromHwnd(vp_->hwnd, ret);
    }

    // IValueProvider
    HRESULT STDMETHODCALLTYPE SetValue(LPCWSTR val) override {
        if (!vp_) return UIA_E_ELEMENTNOTAVAILABLE;
        if (vp_->acc_read_only) return E_ACCESSDENIED;
        NpInputEvent ev;
        memset(&ev, 0, sizeof(ev));
        if (!val) return E_INVALIDARG;
        if (vp_->input_count == VP_INPUT_QUEUE_CAP) return HRESULT_FROM_WIN32(ERROR_BUSY);
        size_t len = wcslen(val);
        if (len >= INT_MAX || (len && !WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
                val, (int)len, NULL, 0, NULL, NULL))) return E_INVALIDARG;
        // Queue one replacement, including the empty string. Never select the
        // document before the entire value has been validated and copied.
        ev.kind = NP_IN_SET_VALUE;
        ev.text_len = (uint32_t)len;
        if (len >= ARRAYSIZE(ev.text)) {
            ev.extended_text = _wcsdup(val);
            if (!ev.extended_text) return E_OUTOFMEMORY;
        } else memcpy(ev.text, val, (len + 1) * sizeof(wchar_t));
        vp_emit_input(vp_, &ev);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_Value(BSTR *ret) override {
        if (!ret) return E_POINTER;
        *ret = NULL;
        if (!vp_) return UIA_E_ELEMENTNOTAVAILABLE;
        *ret = SysAllocStringLen(vp_->acc_text ? vp_->acc_text : L"", vp_->acc_text_len);
        return *ret ? S_OK : E_OUTOFMEMORY;
    }
    HRESULT STDMETHODCALLTYPE get_IsReadOnly(BOOL *ret) override {
        if (!ret) return E_POINTER;
        *ret = (vp_ && vp_->acc_read_only) ? TRUE : FALSE;
        return S_OK;
    }

    // ITextProvider
    HRESULT STDMETHODCALLTYPE GetSelection(SAFEARRAY **ret) override {
        if (!ret) return E_POINTER;
        *ret = NULL;
        if (!vp_) return UIA_E_ELEMENTNOTAVAILABLE;
        SAFEARRAY *sa = SafeArrayCreateVector(VT_UNKNOWN, 0, 1);
        if (!sa) return E_OUTOFMEMORY;
        VpUiaTextRange *r = new VpUiaTextRange(vp_, this, vp_->acc_sel_start, vp_->acc_sel_end);
        if (!r) { SafeArrayDestroy(sa); return E_OUTOFMEMORY; }
        LONG idx = 0;
        SafeArrayPutElement(sa, &idx, static_cast<ITextRangeProvider *>(r));
        r->Release();
        *ret = sa;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetVisibleRanges(SAFEARRAY **ret) override {
        if (!ret) return E_POINTER;
        *ret = NULL;
        if (!vp_) return UIA_E_ELEMENTNOTAVAILABLE;
        SAFEARRAY *sa = SafeArrayCreateVector(VT_UNKNOWN, 0, 1);
        if (!sa) return E_OUTOFMEMORY;
        VpUiaTextRange *r = new VpUiaTextRange(vp_, this, 0, vp_->acc_text_len);
        if (!r) { SafeArrayDestroy(sa); return E_OUTOFMEMORY; }
        LONG idx = 0;
        SafeArrayPutElement(sa, &idx, static_cast<ITextRangeProvider *>(r));
        r->Release();
        *ret = sa;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE RangeFromChild(IRawElementProviderSimple *, ITextRangeProvider **ret) override {
        if (ret) *ret = NULL;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE RangeFromPoint(UiaPoint pt, ITextRangeProvider **ret) override {
        if (!ret) return E_POINTER;
        *ret = NULL;
        if (!vp_ || !vp_->hwnd) return UIA_E_ELEMENTNOTAVAILABLE;
        POINT c = { (LONG)pt.x, (LONG)pt.y };
        ScreenToClient(vp_->hwnd, &c);
        float scale = 96.0f / (vp_->dpi >= 48 ? (float)vp_->dpi : 96.0f);
        NpHitTest ht;
        uint32_t offset = 0;
        if (np_vp_hit_test(vp_, (float)c.x * scale, (float)c.y * scale, &ht)) {
            offset = ht.col_u16;
            if (offset > vp_->acc_text_len) offset = vp_->acc_text_len;
        }
        *ret = new VpUiaTextRange(vp_, this, offset, offset);
        return *ret ? S_OK : E_OUTOFMEMORY;
    }
    HRESULT STDMETHODCALLTYPE get_DocumentRange(ITextRangeProvider **ret) override {
        if (!ret) return E_POINTER;
        if (!vp_) return UIA_E_ELEMENTNOTAVAILABLE;
        *ret = new VpUiaTextRange(vp_, this, 0, vp_->acc_text_len);
        return *ret ? S_OK : E_OUTOFMEMORY;
    }
    HRESULT STDMETHODCALLTYPE get_SupportedTextSelection(SupportedTextSelection *ret) override {
        if (!ret) return E_POINTER;
        *ret = SupportedTextSelection_Single;
        return S_OK;
    }
};

VpUiaTextRange::VpUiaTextRange(NpViewport *vp, VpUiaProvider *owner, uint32_t s, uint32_t e)
    : refs_(1), vp_(vp), owner_(owner), doc_epoch_(vp ? vp->acc_doc_epoch : 0), start_(s), end_(e) {
    if (owner_) owner_->AddRef();
}

VpUiaTextRange::~VpUiaTextRange() {
    if (owner_) owner_->Release();
}

HRESULT STDMETHODCALLTYPE VpUiaTextRange::GetEnclosingElement(IRawElementProviderSimple **out) {
    if (!out) return E_POINTER;
    if (!owner_) { *out = NULL; return UIA_E_ELEMENTNOTAVAILABLE; }
    *out = static_cast<IRawElementProviderSimple *>(owner_);
    owner_->AddRef();
    return S_OK;
}

static IRawElementProviderSimple *vp_ensure_uia(NpViewport *vp) {
    if (!vp) return NULL;
    if (!vp->uia) {
        vp->uia = new VpUiaProvider(vp);
        if (vp->engine_hosted) {
            vp->needs_sync = 1;
            PostMessageW(vp->hwnd, WM_NULL, 0, 0);
        }
    }
    return static_cast<IRawElementProviderSimple *>(vp->uia);
}

static void vp_disconnect_uia(NpViewport *vp) {
    if (!vp || !vp->uia) return;
    vp->uia->Detach();
    UiaDisconnectProvider(static_cast<IRawElementProviderSimple *>(vp->uia));
    vp->uia->Release();
    vp->uia = NULL;
}

extern "C" {

void np_vp_set_input_callback(NpViewport *vp, NpInputCallback cb, void *user) {
    if (!vp) return;
    vp->input_cb = cb;
    vp->input_user = user;
}

int np_vp_has_input(const NpViewport *vp) {
    return (vp && vp->input_count > 0) ? 1 : 0;
}

int np_vp_poll_input(NpViewport *vp, NpInputEvent *out) {
    if (!vp || !out || vp->input_count == 0) return 0;
    free((void *)vp->last_input_text);
    *out = vp->input_q[vp->input_head];
    vp->last_input_text = out->extended_text;
    vp->input_head = (vp->input_head + 1) % VP_INPUT_QUEUE_CAP;
    vp->input_count--;
    return 1;
}

void np_vp_clear_input(NpViewport *vp) {
    if (!vp) return;
    free((void *)vp->last_input_text);
    vp->last_input_text = NULL;
    for (uint32_t i = 0; i < vp->input_count; ++i)
        free((void *)vp->input_q[(vp->input_head + i) % VP_INPUT_QUEUE_CAP].extended_text);
    vp->input_head = 0;
    vp->input_count = 0;
}

void np_vp_set_composition(NpViewport *vp, uint64_t line_index, uint32_t start_u16, uint32_t len_u16) {
    if (!vp) return;
    vp->comp_line_index = line_index;
    const ActiveLine *al = find_active_line(vp, line_index);
    if (al && al->base_u16) {
        uint64_t end = (uint64_t)start_u16 + len_u16;
        if (end <= al->base_u16) len_u16 = 0;
        else if (start_u16 < al->base_u16) len_u16 = (uint32_t)(end - al->base_u16);
        start_u16 = start_u16 < al->base_u16 ? 0 : start_u16 - (uint32_t)al->base_u16;
    }
    vp->comp_start_u16 = start_u16;
    vp->comp_len_u16 = len_u16;
    vp->back_dirty = 1;
    if (vp->hwnd) InvalidateRect(vp->hwnd, NULL, FALSE);
}

void np_vp_set_active_caret(NpViewport *vp, uint64_t line_index, uint32_t col_u16) {
    if (!vp) return;
    vp->active_caret_line = line_index;
    vp->active_caret_col_u16 = col_u16;
    if (vp->ime_composing) {
        vp_update_ime_window(vp);
    }
}

void np_vp_set_accessible_state(NpViewport *vp, const wchar_t *name,
                                const wchar_t *text, uint32_t text_len,
                                uint32_t sel_start_u16, uint32_t sel_end_u16,
                                int read_only) {
    if (!vp) return;
    int doc_switched = 0;
    if (!name || !*name) {
        // Explicit tab switch / reset invalidates any previously acquired text ranges.
        doc_switched = 1;
    } else {
        if (wcscmp(vp->acc_name, name) != 0) doc_switched = 1;
        wcsncpy_s(vp->acc_name, 256, name, _TRUNCATE);
    }
    if (vp->acc_read_only != (read_only ? 1 : 0)) doc_switched = 1;
    if (doc_switched) vp->acc_doc_epoch++;
    int text_changed = (vp->acc_text_len != text_len) ||
                       (text_len > 0 && text && vp->acc_text && memcmp(vp->acc_text, text, text_len * sizeof(wchar_t)) != 0);
    int sel_changed = (vp->acc_sel_start != sel_start_u16) || (vp->acc_sel_end != sel_end_u16);

    free(vp->acc_text);
    vp->acc_text = NULL;
    vp->acc_text_len = 0;
    if (text && text_len > 0) {
        vp->acc_text = (wchar_t *)malloc(sizeof(wchar_t) * ((size_t)text_len + 1));
        if (vp->acc_text) {
            memcpy(vp->acc_text, text, sizeof(wchar_t) * text_len);
            vp->acc_text[text_len] = 0;
            vp->acc_text_len = text_len;
        }
    }
    if (sel_start_u16 > vp->acc_text_len) sel_start_u16 = vp->acc_text_len;
    if (sel_end_u16 > vp->acc_text_len) sel_end_u16 = vp->acc_text_len;
    vp->acc_sel_start = sel_start_u16;
    vp->acc_sel_end = sel_end_u16;
    vp->acc_read_only = read_only ? 1 : 0;

    if (vp->uia && UiaClientsAreListening()) {
        IRawElementProviderSimple *prov = static_cast<IRawElementProviderSimple *>(vp->uia);
        if (text_changed) UiaRaiseAutomationEvent(prov, UIA_Text_TextChangedEventId);
        if (sel_changed) UiaRaiseAutomationEvent(prov, UIA_Text_TextSelectionChangedEventId);
    }
}

void *np_vp_get_uia_provider(NpViewport *vp) {
    IRawElementProviderSimple *prov = vp_ensure_uia(vp);
    if (prov) prov->AddRef();
    return (void *)prov;
}

int np_clipboard_set_utf16(HWND owner, const wchar_t *text, uint32_t len) {
    if (!OpenClipboard(owner)) return 0;
    int ok = 0;
    if (EmptyClipboard()) {
        size_t bytes = ((size_t)len + 1) * sizeof(wchar_t);
        HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
        if (mem) {
            wchar_t *dst = (wchar_t *)GlobalLock(mem);
            if (dst) {
                if (len > 0 && text) memcpy(dst, text, (size_t)len * sizeof(wchar_t));
                dst[len] = 0;
                GlobalUnlock(mem);
                if (SetClipboardData(CF_UNICODETEXT, mem)) {
                    ok = 1;
                    mem = NULL; // ownership transferred to clipboard
                }
            }
            if (mem) GlobalFree(mem);
        }
    }
    CloseClipboard();
    return ok;
}

uint32_t np_clipboard_get_utf16(HWND owner, wchar_t *buf, uint32_t cap) {
    if (!IsClipboardFormatAvailable(CF_UNICODETEXT)) return 0;
    if (!OpenClipboard(owner)) return 0;
    uint32_t len = 0;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h) {
        const wchar_t *src = (const wchar_t *)GlobalLock(h);
        if (src) {
            size_t slen = wcslen(src);
            len = (uint32_t)slen;
            if (buf && cap > 0) {
                uint32_t copy_n = len < (cap - 1) ? len : (cap - 1);
                if (copy_n > 0) memcpy(buf, src, copy_n * sizeof(wchar_t));
                buf[copy_n] = 0;
            }
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    return len;
}

int32_t np_vp_poll_event_ffi(uint64_t handle, uint64_t *out_u64, size_t u64_len,
                             uint16_t *out_text, size_t text_cap) {
    NpViewport *vp = (NpViewport *)(uintptr_t)handle;
    if (!vp || !out_u64 || u64_len < 7) return 0;
    NpInputEvent ev;
    if (vp->input_count && vp->input_q[vp->input_head].text_len > text_cap)
        return -(int32_t)vp->input_q[vp->input_head].text_len;
    if (!np_vp_poll_input(vp, &ev)) return 0;
    out_u64[0] = ev.kind;
    out_u64[1] = ev.motion;
    out_u64[2] = ev.modifiers;
    out_u64[3] = ev.click_count;
    out_u64[4] = ev.line_index;
    out_u64[5] = ev.col_u16;
    out_u64[6] = ev.cursor_u16;
    uint32_t n = ev.text_len;
    if (out_text && text_cap > 0) {
        uint32_t copy_n = n < (uint32_t)text_cap ? n : (uint32_t)text_cap;
        if (copy_n > 0) memcpy(out_text, ev.extended_text ? ev.extended_text : ev.text, copy_n * sizeof(uint16_t));
    }
    return (int32_t)(n + 1); // >= 1 indicates an event was returned; text len = ret - 1
}

void np_vp_set_composition_ffi(uint64_t handle, uint64_t line_index, uint32_t start_u16, uint32_t len_u16) {
    np_vp_set_composition((NpViewport *)(uintptr_t)handle, line_index, start_u16, len_u16);
}

void np_vp_set_caret_ffi(uint64_t handle, uint64_t line_index, uint32_t col_u16) {
    np_vp_set_active_caret((NpViewport *)(uintptr_t)handle, line_index, col_u16);
}

void np_vp_set_acc_ffi(uint64_t handle, const uint16_t *name, size_t name_len,
                       const uint16_t *text, size_t text_len,
                       uint32_t sel_start, uint32_t sel_end, int32_t read_only) {
    NpViewport *vp = (NpViewport *)(uintptr_t)handle;
    if (!vp) return;
    wchar_t nbuf[256];
    size_t n = name_len < 255 ? name_len : 255;
    if (name && n > 0) {
        memcpy(nbuf, name, n * sizeof(wchar_t));
        nbuf[n] = 0;
    } else {
        nbuf[0] = 0;
    }
    np_vp_set_accessible_state(vp, nbuf, (const wchar_t *)text, (uint32_t)text_len, sel_start, sel_end, read_only);
}

void np_vp_size_ffi(uint64_t handle, uint32_t *out_u32, size_t len) {
    NpViewport *vp = (NpViewport *)(uintptr_t)handle;
    if (!vp || !out_u32 || len < 3) return;
    out_u32[0] = vp->width_px;
    out_u32[1] = vp->height_px;
    out_u32[2] = vp->dpi;
}

int32_t np_vp_clip_set_ffi(uint64_t handle, const uint16_t *text, size_t len) {
    NpViewport *vp = (NpViewport *)(uintptr_t)handle;
    HWND owner = vp ? vp->hwnd : NULL;
    return np_clipboard_set_utf16(owner, (const wchar_t *)text, (uint32_t)len);
}

uint32_t np_vp_clip_get_ffi(uint64_t handle, uint16_t *buf, size_t cap) {
    NpViewport *vp = (NpViewport *)(uintptr_t)handle;
    HWND owner = vp ? vp->hwnd : NULL;
    return np_clipboard_get_utf16(owner, (wchar_t *)buf, (uint32_t)cap);
}

uint32_t np_vp_datetime_ffi(uint16_t *buf, size_t cap) {
    if (!buf || cap < 2) return 0;
    WCHAR stamp[96];
    int n = GetTimeFormatW(LOCALE_USER_DEFAULT, TIME_NOSECONDS, NULL, NULL, stamp, 48);
    if (n <= 0) return 0;
    stamp[n - 1] = L' ';
    if (!GetDateFormatW(LOCALE_USER_DEFAULT, DATE_SHORTDATE, NULL, NULL, stamp + n, 48)) return 0;
    size_t len = wcslen(stamp);
    if (len >= cap) len = cap - 1;
    memcpy(buf, stamp, len * sizeof(wchar_t));
    buf[len] = 0;
    return (uint32_t)len;
}

void np_vp_set_chrome_options(NpViewport *vp, int show_line_numbers, int highlight_current_line, uint64_t total_lines) {
    if (!vp) return;
    float old_gw = np_vp_gutter_width_dip(vp);
    int old_hl = vp->highlight_current_line;
    vp->show_line_numbers = show_line_numbers ? 1 : 0;
    vp->highlight_current_line = highlight_current_line ? 1 : 0;
    vp->total_lines = total_lines > 0 ? total_lines : 1;
    float new_gw = np_vp_gutter_width_dip(vp);
    int gutter_changed = fabsf(old_gw - new_gw) > 0.01f;
    if (gutter_changed || old_hl != vp->highlight_current_line) {
        if (gutter_changed && vp->word_wrap) relayout_active_lines(vp);
        vp->back_dirty = 1;
        if (vp->hwnd) InvalidateRect(vp->hwnd, NULL, FALSE);
    }
}

int np_vp_set_line_extras(NpViewport *vp, uint64_t line_index, int is_current_line,
                          const uint32_t *carets_u16, uint32_t caret_count,
                          const NpHighlightSpan *highlights, uint32_t highlight_count) {
    if (!vp || !vp->active) return 0;
    ActiveLine *al = NULL;
    for (uint32_t i = 0; i < vp->active_count; ++i) {
        if (vp->active[i].line_index == line_index) { al = &vp->active[i]; break; }
    }
    if (!al) return 0;
    al->is_current_line = is_current_line ? 1 : 0;

    free(al->extra_carets);
    al->extra_carets = NULL;
    al->extra_caret_count = 0;
    if (caret_count > 0 && carets_u16) {
        al->extra_carets = (uint32_t *)malloc(sizeof(uint32_t) * caret_count);
        if (!al->extra_carets) return 0;
        memcpy(al->extra_carets, carets_u16, sizeof(uint32_t) * caret_count);
        al->extra_caret_count = caret_count;
    }

    free(al->highlights);
    al->highlights = NULL;
    al->highlight_count = 0;
    if (highlight_count > 0 && highlights) {
        al->highlights = (NpHighlightSpan *)malloc(sizeof(NpHighlightSpan) * highlight_count);
        if (!al->highlights) return 0;
        memcpy(al->highlights, highlights, sizeof(NpHighlightSpan) * highlight_count);
        al->highlight_count = highlight_count;
    }
    vp->back_dirty = 1;
    return 1;
}

int np_vp_set_line_guides_fold(NpViewport *vp, uint64_t line_index, uint32_t indent_guides, int32_t fold_marker) {
    if (!vp || !vp->active) return 0;
    for (uint32_t i = 0; i < vp->active_count; ++i) {
        if (vp->active[i].line_index == line_index) {
            vp->active[i].indent_guides = indent_guides;
            vp->active[i].fold_marker = fold_marker;
            vp->back_dirty = 1;
            return 1;
        }
    }
    return 0;
}

void np_vp_set_completions(NpViewport *vp, const wchar_t *joined_items, uint32_t len, int32_t selected_idx) {
    if (!vp) return;
    vp->comp_item_count = 0;
    vp->comp_selected = 0;
    if (joined_items && len > 0) {
        uint32_t pos = 0;
        while (pos < len && vp->comp_item_count < 8) {
            uint32_t start = pos;
            while (pos < len && joined_items[pos] != L'\n') ++pos;
            uint32_t n = pos - start;
            if (n > 0) {
                if (n > 127) n = 127;
                memcpy(vp->comp_items[vp->comp_item_count], joined_items + start, sizeof(wchar_t) * n);
                vp->comp_items[vp->comp_item_count][n] = 0;
                vp->comp_item_count++;
            }
            if (pos < len && joined_items[pos] == L'\n') ++pos;
        }
        if (vp->comp_item_count > 0) {
            if (selected_idx < 0) selected_idx = 0;
            if ((uint32_t)selected_idx >= vp->comp_item_count) selected_idx = (int32_t)(vp->comp_item_count - 1);
            vp->comp_selected = selected_idx;
        }
    }
    vp->back_dirty = 1;
    if (vp->hwnd) InvalidateRect(vp->hwnd, NULL, FALSE);
}

int32_t np_vp_line_guides_fold_ffi(uint64_t handle, uint64_t line_index, uint32_t indent_guides, int32_t fold_marker) {
    return np_vp_set_line_guides_fold((NpViewport *)(uintptr_t)handle, line_index, indent_guides, fold_marker);
}

void np_vp_completions_ffi(uint64_t handle, const uint16_t *joined_items, size_t len, int32_t selected_idx) {
    np_vp_set_completions((NpViewport *)(uintptr_t)handle, (const wchar_t *)joined_items, (uint32_t)len, selected_idx);
}

void np_vp_chrome_ffi(uint64_t handle, int32_t show_line_numbers, int32_t highlight_current_line, uint64_t total_lines) {
    np_vp_set_chrome_options((NpViewport *)(uintptr_t)handle, show_line_numbers, highlight_current_line, total_lines);
}

void np_vp_set_hosted(NpViewport *vp, int hosted) {
    if (vp) vp->engine_hosted = hosted ? 1 : 0;
}

int np_vp_take_sync(NpViewport *vp) {
    if (!vp || !vp->needs_sync) return 0;
    vp->needs_sync = 0;
    return 1;
}

float np_vp_take_wheel_ffi(uint64_t handle) {
    NpViewport *vp = (NpViewport *)(uintptr_t)handle;
    if (!vp) return 0.0f;
    return take_whole_pixels(vp, &vp->pending_wheel_dip);
}

void np_vp_present_ffi(uint64_t handle) {
    NpViewport *vp = (NpViewport *)(uintptr_t)handle;
    if (vp && vp->hwnd && IsWindowVisible(vp->hwnd)) {
        UpdateWindow(vp->hwnd);
    }
}

int32_t np_vp_uia_active_ffi(uint64_t handle) {
    NpViewport *vp = (NpViewport *)(uintptr_t)handle;
    return (vp && vp->uia != NULL) ? 1 : 0;
}

int32_t np_vp_line_extras_ffi(uint64_t handle, uint64_t line_index, int32_t is_current_line,
                              const uint32_t *carets, size_t caret_len,
                              const uint32_t *hl_triples, size_t hl_u32_len) {
    uint32_t hcount = (uint32_t)(hl_u32_len / 3);
    NpHighlightSpan stack_hl[32];
    NpHighlightSpan *hl = stack_hl;
    if (hcount > 32) {
        hl = (NpHighlightSpan *)malloc(sizeof(NpHighlightSpan) * hcount);
        if (!hl) return 0;
    }
    for (uint32_t i = 0; i < hcount; ++i) {
        hl[i].start_u16 = hl_triples[i * 3];
        hl[i].len_u16   = hl_triples[i * 3 + 1];
        hl[i].kind      = hl_triples[i * 3 + 2];
    }
    int ok = np_vp_set_line_extras((NpViewport *)(uintptr_t)handle, line_index, is_current_line,
                                   carets, (uint32_t)caret_len, hl, hcount);
    if (hl != stack_hl) free(hl);
    return ok;
}

} // extern "C"
