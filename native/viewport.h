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

// Synchronous benchmark observations on the editor HWND. Values change only
// after a frame was prepared or a successful WM_PAINT has completed.
#define NP_OBSERVE_FRAME (WM_APP + 0x231)
enum {
    NP_EDIT_REVISION = 0,
    NP_PAINT_REVISION = 1,
    NP_SCROLL_PAINT = 2,
    NP_PAINT_COUNT = 3,
    NP_TIME_WINDOW_US = 4,
    NP_TIME_GFX_US = 5,
    NP_TIME_FIRST_PAINT_US = 6
};

// Lifecycle
NpViewport *np_vp_create(int software_only);
void np_vp_destroy(NpViewport *vp);
void np_vp_record_window_us(NpViewport *vp, uint64_t us);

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
int np_vp_copy_back_buffer(NpViewport *vp, uint32_t *bgra_pixels, uint32_t width_px, uint32_t height_px);

// Unified measurements (use the exact same cached IDWriteTextLayout instances as drawing)
int np_vp_hit_test(NpViewport *vp, float x_dip, float y_dip, NpHitTest *out);
int np_vp_caret_rect(NpViewport *vp, uint64_t line_index, uint32_t col_u16, NpCaretRect *out);
uint32_t np_vp_selection_rects(NpViewport *vp, uint64_t line_index, uint32_t start_u16,
                               uint32_t len_u16, NpRectF *out, uint32_t max_rects);
uint32_t np_vp_line_visual_rows(NpViewport *vp, uint64_t line_index);
float np_vp_line_height_dip(NpViewport *vp, uint64_t line_index);
void np_vp_metrics(const NpViewport *vp, NpViewportMetrics *out);

// ---------------------------------------------------------------------------
// Phase 4: Keyboard, Mouse, Clipboard, IME Composition, and UI Automation
// ---------------------------------------------------------------------------

enum NpInputKind {
    NP_IN_NONE           = 0,
    NP_IN_KEY_MOTION     = 1,
    NP_IN_TEXT           = 2,
    NP_IN_BACKSPACE      = 3,
    NP_IN_DELETE         = 4,
    NP_IN_WORD_BACKSPACE = 5,
    NP_IN_WORD_DELETE    = 6,
    NP_IN_ENTER          = 7,
    NP_IN_TAB            = 8,
    NP_IN_ESCAPE         = 9,
    NP_IN_UNDO           = 10,
    NP_IN_REDO           = 11,
    NP_IN_CUT            = 12,
    NP_IN_COPY           = 13,
    NP_IN_PASTE          = 14,
    NP_IN_SELECT_ALL     = 15,
    NP_IN_MOUSE_DOWN     = 16,
    NP_IN_MOUSE_DRAG     = 17,
    NP_IN_IME_START      = 18,
    NP_IN_IME_UPDATE     = 19,
    NP_IN_IME_COMMIT     = 20,
    NP_IN_IME_CANCEL     = 21,
    NP_IN_SET_VALUE      = 22,
    NP_IN_TOGGLE_FOLD    = 23,
    NP_IN_COMPLETE_MOVE  = 24,
    NP_IN_COMPLETE_ACCEPT = 25,
    NP_IN_COMPLETE_DISMISS = 26
};

enum NpMotionKind {
    NP_MOTION_LEFT       = 0,
    NP_MOTION_RIGHT      = 1,
    NP_MOTION_WORD_LEFT  = 2,
    NP_MOTION_WORD_RIGHT = 3,
    NP_MOTION_UP         = 4,
    NP_MOTION_DOWN       = 5,
    NP_MOTION_LINE_START = 6,
    NP_MOTION_LINE_END   = 7,
    NP_MOTION_DOC_START  = 8,
    NP_MOTION_DOC_END    = 9,
    NP_MOTION_PAGE_UP    = 10,
    NP_MOTION_PAGE_DOWN  = 11
};

enum NpInputModifiers {
    NP_MOD_SHIFT = 1,
    NP_MOD_CTRL  = 2,
    NP_MOD_ALT   = 4
};

typedef struct NpInputEvent {
    uint32_t kind;
    uint32_t motion;
    uint32_t modifiers;
    uint32_t click_count;
    uint64_t line_index;
    uint32_t col_u16;
    uint32_t cursor_u16;
    uint32_t text_len;
    wchar_t text[256];
    // Borrowed until the next poll/clear or until the callback returns.
    const wchar_t *extended_text;
} NpInputEvent;

typedef void (*NpInputCallback)(void *user, const NpInputEvent *ev);

void np_vp_set_input_callback(NpViewport *vp, NpInputCallback cb, void *user);
int np_vp_has_input(const NpViewport *vp);
int np_vp_poll_input(NpViewport *vp, NpInputEvent *out);
void np_vp_clear_input(NpViewport *vp);

// Active IME composition underline span (pass len_u16 == 0 to clear).
void np_vp_set_composition(NpViewport *vp, uint64_t line_index, uint32_t start_u16, uint32_t len_u16);

// Active caret location (used to position IME candidate windows).
void np_vp_set_active_caret(NpViewport *vp, uint64_t line_index, uint32_t col_u16);

// Accessible text & selection state exposed to Windows UI Automation screen readers.
void np_vp_set_accessible_state(NpViewport *vp, const wchar_t *name,
                                const wchar_t *text, uint32_t text_len,
                                uint32_t sel_start_u16, uint32_t sel_end_u16,
                                int read_only);

// Retrieve the viewport's UI Automation provider (AddRef'd IRawElementProviderSimple*).
void *np_vp_get_uia_provider(NpViewport *vp);

// Win32 Unicode clipboard helpers.
int np_clipboard_set_utf16(HWND owner, const wchar_t *text, uint32_t len);
// Returns number of UTF-16 code units needed (excluding NUL); writes into `buf` when `buf && cap > 0`.
uint32_t np_clipboard_get_utf16(HWND owner, wchar_t *buf, uint32_t cap);

// ---------------------------------------------------------------------------
// Phase 7 & 8: Line numbers gutter, current-line highlight, multi-carets,
// bracket match boxes, and search match highlights
// ---------------------------------------------------------------------------

enum NpHighlightKind {
    NP_HL_BRACKET = 1,
    NP_HL_MATCH   = 2,
    NP_HL_ACTIVE_MATCH = 3
};

typedef struct NpHighlightSpan {
    uint32_t start_u16;
    uint32_t len_u16;
    uint32_t kind;
} NpHighlightSpan;

void np_vp_set_chrome_options(NpViewport *vp, int show_line_numbers, int highlight_current_line, uint64_t total_lines);
float np_vp_gutter_width_dip(const NpViewport *vp);
int np_vp_set_line_extras(NpViewport *vp, uint64_t line_index, int is_current_line,
                          const uint32_t *carets_u16, uint32_t caret_count,
                          const NpHighlightSpan *highlights, uint32_t highlight_count);
int np_vp_set_line_guides_fold(NpViewport *vp, uint64_t line_index, uint32_t indent_guides, int32_t fold_marker);
void np_vp_set_completions(NpViewport *vp, const wchar_t *joined_items, uint32_t len, int32_t selected_idx);
int np_vp_take_sync(NpViewport *vp);
void np_vp_set_hosted(NpViewport *vp, int hosted);

#ifdef __cplusplus
}
#endif
