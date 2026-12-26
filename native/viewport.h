#pragma once
#include <windows.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Matches engine.StyleKind in engine/layout.blood.
enum NpStyleKind {
    NP_STYLE_PLAIN   = 0,
    NP_STYLE_KEYWORD = 1,
    NP_STYLE_STRING  = 2,
    NP_STYLE_NUMBER  = 3,
    NP_STYLE_COMMENT = 4,
    NP_STYLE_KEY     = 5,
    NP_STYLE_COUNT   = 6
};

typedef struct NpStyleSpan {
    uint32_t start_u16;
    uint32_t len_u16;
    uint32_t kind;
} NpStyleSpan;

typedef struct NpSelectionSpan {
    uint32_t start_u16;
    uint32_t len_u16;
} NpSelectionSpan;

typedef struct NpLineInput {
    uint64_t line_index;
    const wchar_t *text;
    uint32_t text_len;
    const NpStyleSpan *styles;
    uint32_t style_count;
    const NpSelectionSpan *selections;
    uint32_t selection_count;
    int32_t caret_u16; // -1 when no caret sits on this line
} NpLineInput;

typedef struct NpViewportMetrics {
    float line_height_dip;
    float char_width_dip;
    float content_height_dip;
    float max_line_width_dip;
    uint32_t cached_layouts;
    uint64_t cache_hits;
    uint64_t cache_misses;
    int32_t using_software;
} NpViewportMetrics;

typedef struct NpHitTest {
    uint64_t line_index;
    uint32_t col_u16;
    uint32_t visual_row;
    float caret_x_dip;
    float caret_y_dip;
    float caret_height_dip;
    int32_t is_trailing;
    int32_t is_inside;
} NpHitTest;

typedef struct NpCaretRect {
    float x_dip;
    float y_dip;
    float height_dip;
    uint32_t visual_row;
    int32_t valid;
} NpCaretRect;

typedef struct NpRectF {
    float left;
    float top;
    float right;
    float bottom;
} NpRectF;

typedef struct NpViewport NpViewport;

// Lifecycle
NpViewport *np_vp_create(int software_only);
void np_vp_destroy(NpViewport *vp);

// Create a read-only child HWND backed by Direct2D/DirectWrite.
HWND np_vp_create_window(NpViewport *vp, HWND parent, int x, int y, int w, int h);
HWND np_vp_hwnd(const NpViewport *vp);

// Configuration & layout state
void np_vp_set_style(NpViewport *vp, const wchar_t *font_face, float font_points,
                     uint32_t zoom_pct, uint32_t dpi, int dark_theme, int word_wrap);
void np_vp_set_padding(NpViewport *vp, float padding_x_dip, float padding_y_dip);
void np_vp_set_viewport_size(NpViewport *vp, uint32_t width_px, uint32_t height_px);
void np_vp_set_scroll(NpViewport *vp, float scroll_y_dip, float scroll_x_dip);
void np_vp_get_scroll(const NpViewport *vp, float *scroll_y_dip, float *scroll_x_dip);

// Supply the visible logical lines for a given document revision.
// Returns 1 on success, 0 on failure.
int np_vp_set_lines(NpViewport *vp, uint64_t revision, const NpLineInput *lines, uint32_t line_count);

// Rendering (live HWND or deterministic software DIB for pixel verification)
int np_vp_render_hwnd(NpViewport *vp);
int np_vp_render_to_dc(NpViewport *vp, HDC dc, uint32_t width_px, uint32_t height_px);
int np_vp_render_to_dib(NpViewport *vp, uint32_t *bgra_pixels, uint32_t width_px, uint32_t height_px);

// Unified measurements (use the exact same cached IDWriteTextLayout instances as drawing)
int np_vp_hit_test(NpViewport *vp, float x_dip, float y_dip, NpHitTest *out);
int np_vp_caret_rect(NpViewport *vp, uint64_t line_index, uint32_t col_u16, NpCaretRect *out);
uint32_t np_vp_selection_rects(NpViewport *vp, uint64_t line_index, uint32_t start_u16,
                               uint32_t len_u16, NpRectF *out, uint32_t max_rects);
uint32_t np_vp_line_visual_rows(NpViewport *vp, uint64_t line_index);
float np_vp_line_height_dip(NpViewport *vp, uint64_t line_index);
void np_vp_metrics(const NpViewport *vp, NpViewportMetrics *out);

#ifdef __cplusplus
}
#endif
