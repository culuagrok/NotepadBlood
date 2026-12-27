// Native Phase 4 input verification:
// keyboard navigation, WM_CHAR Vietnamese & surrogate-pair assembly, WM_UNICHAR,
// mouse click/drag/double-click/triple-click hit testing, IME lifecycle & underline rendering,
// Windows UI Automation screen-reader access.
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objbase.h>
#include <oleauto.h>
#include <uiautomation.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "../viewport.h"

static void verify_keyboard_and_unicode_char_input(NpViewport *vp, HWND hwnd) {
    np_vp_clear_input(vp);

    // 1. Arrow / Home / End / Backspace / Delete / Enter / Escape.
    SendMessageW(hwnd, WM_KEYDOWN, VK_RIGHT, 0);
    SendMessageW(hwnd, WM_KEYDOWN, VK_HOME, 0);
    SendMessageW(hwnd, WM_KEYDOWN, VK_END, 0);
    SendMessageW(hwnd, WM_KEYDOWN, VK_BACK, 0);
    SendMessageW(hwnd, WM_KEYDOWN, VK_DELETE, 0);
    SendMessageW(hwnd, WM_KEYDOWN, VK_RETURN, 0);
    SendMessageW(hwnd, WM_KEYDOWN, VK_ESCAPE, 0);

    NpInputEvent ev;
    assert(np_vp_poll_input(vp, &ev) && ev.kind == NP_IN_KEY_MOTION && ev.motion == NP_MOTION_RIGHT);
    assert(np_vp_poll_input(vp, &ev) && ev.kind == NP_IN_KEY_MOTION && ev.motion == NP_MOTION_LINE_START);
    assert(np_vp_poll_input(vp, &ev) && ev.kind == NP_IN_KEY_MOTION && ev.motion == NP_MOTION_LINE_END);
    assert(np_vp_poll_input(vp, &ev) && ev.kind == NP_IN_BACKSPACE);
    assert(np_vp_poll_input(vp, &ev) && ev.kind == NP_IN_DELETE);
    assert(np_vp_poll_input(vp, &ev) && ev.kind == NP_IN_ENTER);
    assert(np_vp_poll_input(vp, &ev) && ev.kind == NP_IN_ESCAPE);

    // 2. Vietnamese Unicode BMP chars via WM_CHAR ("Hội").
    SendMessageW(hwnd, WM_CHAR, L'H', 0);
    SendMessageW(hwnd, WM_CHAR, 0x1ED9, 0); // 'ộ'
    SendMessageW(hwnd, WM_CHAR, L'i', 0);
    assert(np_vp_poll_input(vp, &ev) && ev.kind == NP_IN_TEXT && ev.text_len == 1 && ev.text[0] == L'H');
    assert(np_vp_poll_input(vp, &ev) && ev.kind == NP_IN_TEXT && ev.text_len == 1 && ev.text[0] == 0x1ED9);
    assert(np_vp_poll_input(vp, &ev) && ev.kind == NP_IN_TEXT && ev.text_len == 1 && ev.text[0] == L'i');

    // 3. UTF-16 surrogate pair assembly across two WM_CHAR messages ('📝' = 0xD83D 0xDCDD).
    SendMessageW(hwnd, WM_CHAR, 0xD83D, 0);
    assert(!np_vp_poll_input(vp, &ev)); // High surrogate buffered until low surrogate arrives!
    SendMessageW(hwnd, WM_CHAR, 0xDCDD, 0);
    assert(np_vp_poll_input(vp, &ev) && ev.kind == NP_IN_TEXT && ev.text_len == 2);
    assert(ev.text[0] == 0xD83D && ev.text[1] == 0xDCDD);

    // 4. WM_UNICHAR probe + supplementary code point (U+1F4DD).
    assert(SendMessageW(hwnd, WM_UNICHAR, UNICODE_NOCHAR, 0) == TRUE);
    SendMessageW(hwnd, WM_UNICHAR, 0x1F4DD, 0);
    assert(np_vp_poll_input(vp, &ev) && ev.kind == NP_IN_TEXT && ev.text_len == 2);
    assert(ev.text[0] == 0xD83D && ev.text[1] == 0xDCDD);
}

static void verify_mouse_clicks_and_drag(NpViewport *vp, HWND hwnd) {
    np_vp_clear_input(vp);

    NpCaretRect c2, c7;
    assert(np_vp_caret_rect(vp, 0, 2, &c2) && c2.valid);
    assert(np_vp_caret_rect(vp, 0, 7, &c7) && c7.valid);

    LPARAM lp2 = MAKELPARAM((int)(c2.x_dip + 0.5f), (int)(c2.y_dip + c2.height_dip * 0.5f));
    LPARAM lp7 = MAKELPARAM((int)(c7.x_dip + 0.5f), (int)(c7.y_dip + c7.height_dip * 0.5f));

    // Single click + drag + release.
    SendMessageW(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, lp2);
    SendMessageW(hwnd, WM_MOUSEMOVE, MK_LBUTTON, lp7);
    SendMessageW(hwnd, WM_LBUTTONUP, 0, lp7);

    NpInputEvent ev;
    assert(np_vp_poll_input(vp, &ev) && ev.kind == NP_IN_MOUSE_DOWN && ev.click_count == 1 && ev.col_u16 == 2);
    assert(np_vp_poll_input(vp, &ev) && ev.kind == NP_IN_MOUSE_DRAG && ev.col_u16 == 7);

    // Double-click (click_count == 2) followed immediately by triple-click (click_count == 3).
    SendMessageW(hwnd, WM_LBUTTONDBLCLK, MK_LBUTTON, lp2);
    SendMessageW(hwnd, WM_LBUTTONUP, 0, lp2);
    SendMessageW(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, lp2);
    SendMessageW(hwnd, WM_LBUTTONUP, 0, lp2);

    assert(np_vp_poll_input(vp, &ev) && ev.kind == NP_IN_MOUSE_DOWN && ev.click_count == 2);
    assert(np_vp_poll_input(vp, &ev) && ev.kind == NP_IN_MOUSE_DOWN && ev.click_count == 3);
}

static void verify_ime_lifecycle_and_underline(NpViewport *vp, HWND hwnd) {
    np_vp_clear_input(vp);
    np_vp_set_active_caret(vp, 0, 4);

    // Start composition -> cancel cleanly on WM_IME_ENDCOMPOSITION without commit.
    SendMessageW(hwnd, WM_IME_STARTCOMPOSITION, 0, 0);
    SendMessageW(hwnd, WM_IME_ENDCOMPOSITION, 0, 0);

    NpInputEvent ev;
    assert(np_vp_poll_input(vp, &ev) && ev.kind == NP_IN_IME_START);
    assert(np_vp_poll_input(vp, &ev) && ev.kind == NP_IN_IME_CANCEL);

    // Explicit lParam == 0 cancellation during WM_IME_COMPOSITION.
    SendMessageW(hwnd, WM_IME_STARTCOMPOSITION, 0, 0);
    SendMessageW(hwnd, WM_IME_COMPOSITION, 0, 0);
    SendMessageW(hwnd, WM_IME_ENDCOMPOSITION, 0, 0);
    assert(np_vp_poll_input(vp, &ev) && ev.kind == NP_IN_IME_START);
    assert(np_vp_poll_input(vp, &ev) && ev.kind == NP_IN_IME_CANCEL);
    assert(!np_vp_poll_input(vp, &ev)); // No duplicate cancel!

    // Verify composition underline actually draws purple pixels under the preedit span in Direct2D.
    uint32_t *before = (uint32_t *)calloc(420u * 100u, sizeof(uint32_t));
    uint32_t *after = (uint32_t *)calloc(420u * 100u, sizeof(uint32_t));
    assert(before && after);
    np_vp_set_composition(vp, 0, 0, 0);
    assert(np_vp_render_to_dib(vp, before, 420, 100));
    np_vp_set_composition(vp, 0, 0, 6);
    assert(np_vp_render_to_dib(vp, after, 420, 100));
    int diff = 0;
    for (size_t i = 0; i < 420u * 100u; ++i) {
        if (before[i] != after[i]) diff++;
    }
    assert(diff > 20);
    np_vp_set_composition(vp, 0, 0, 0);
    free(before);
    free(after);
}

static void verify_clipboard_unicode(HWND hwnd) {
    const wchar_t *sample = L"H\u1ed9i An \U0001f4dd\r\n\u4e2d\u6587";
    uint32_t slen = (uint32_t)wcslen(sample);
    if (np_clipboard_set_utf16(hwnd, sample, slen)) {
        wchar_t buf[128] = { 0 };
        uint32_t got = np_clipboard_get_utf16(hwnd, buf, 128);
        assert(got == slen);
        assert(wcscmp(buf, sample) == 0);
    }
}

static void verify_uia_screen_reader_access(NpViewport *vp, HWND hwnd) {
    const wchar_t *doc_text = L"H\u1ed9i An \U0001f4dd\nSecond line";
    uint32_t doc_len = (uint32_t)wcslen(doc_text);
    // Select '📝' (UTF-16 units 7..9).
    np_vp_set_accessible_state(vp, L"TestNote.txt", doc_text, doc_len, 7, 9, 0);

    // 1. WM_GETOBJECT with UiaRootObjectId returns a non-zero UIA handle.
    LRESULT lr = SendMessageW(hwnd, WM_GETOBJECT, 0, (LPARAM)UiaRootObjectId);
    assert(lr != 0);

    // 2. Direct COM verification of IRawElementProviderSimple, IValueProvider, and ITextProvider.
    IRawElementProviderSimple *prov = (IRawElementProviderSimple *)np_vp_get_uia_provider(vp);
    assert(prov != NULL);

    VARIANT v;
    VariantInit(&v);
    assert(SUCCEEDED(prov->lpVtbl->GetPropertyValue(prov, UIA_ControlTypePropertyId, &v)));
    assert(v.vt == VT_I4 && v.lVal == UIA_DocumentControlTypeId);
    VariantClear(&v);

    assert(SUCCEEDED(prov->lpVtbl->GetPropertyValue(prov, UIA_NamePropertyId, &v)));
    assert(v.vt == VT_BSTR && wcscmp(v.bstrVal, L"TestNote.txt") == 0);
    VariantClear(&v);

    // IValueProvider check.
    IUnknown *val_unk = NULL;
    assert(SUCCEEDED(prov->lpVtbl->GetPatternProvider(prov, UIA_ValuePatternId, &val_unk)) && val_unk);
    IValueProvider *vp_pat = NULL;
    assert(SUCCEEDED(val_unk->lpVtbl->QueryInterface(val_unk, &IID_IValueProvider, (void **)&vp_pat)) && vp_pat);
    BSTR got_val = NULL;
    assert(SUCCEEDED(vp_pat->lpVtbl->get_Value(vp_pat, &got_val)) && got_val);
    assert(wcscmp(got_val, doc_text) == 0);
    SysFreeString(got_val);
    BOOL ro = TRUE;
    assert(SUCCEEDED(vp_pat->lpVtbl->get_IsReadOnly(vp_pat, &ro)) && !ro);
    np_vp_clear_input(vp);
    wchar_t val[301];
    wmemset(val, L'z', 300);
    val[254] = 0xD83D;
    val[255] = 0xDCDD;
    val[300] = 0;
    assert(SUCCEEDED(vp_pat->lpVtbl->SetValue(vp_pat, val)));
    NpInputEvent ev;
    assert(np_vp_poll_input(vp, &ev) && ev.kind == NP_IN_SET_VALUE);
    assert(ev.text_len == 300 && ev.extended_text && !wmemcmp(ev.extended_text, val, 300));
    assert(SUCCEEDED(vp_pat->lpVtbl->SetValue(vp_pat, L"")));
    assert(np_vp_poll_input(vp, &ev) && ev.kind == NP_IN_SET_VALUE && ev.text_len == 0);
    assert(!np_vp_has_input(vp));
    vp_pat->lpVtbl->Release(vp_pat);
    val_unk->lpVtbl->Release(val_unk);

    // ITextProvider + ITextRangeProvider check.
    IUnknown *txt_unk = NULL;
    assert(SUCCEEDED(prov->lpVtbl->GetPatternProvider(prov, UIA_TextPatternId, &txt_unk)) && txt_unk);
    ITextProvider *tp = NULL;
    assert(SUCCEEDED(txt_unk->lpVtbl->QueryInterface(txt_unk, &IID_ITextProvider, (void **)&tp)) && tp);

    ITextRangeProvider *doc_range = NULL;
    assert(SUCCEEDED(tp->lpVtbl->get_DocumentRange(tp, &doc_range)) && doc_range);
    BSTR all_txt = NULL;
    assert(SUCCEEDED(doc_range->lpVtbl->GetText(doc_range, -1, &all_txt)) && all_txt);
    assert(wcscmp(all_txt, doc_text) == 0);
    SysFreeString(all_txt);
    doc_range->lpVtbl->Release(doc_range);

    // Selection range returns exact emoji "📝" and expands to line 0 cleanly!
    SAFEARRAY *sel_sa = NULL;
    assert(SUCCEEDED(tp->lpVtbl->GetSelection(tp, &sel_sa)) && sel_sa);
    IUnknown *sel_unk = NULL;
    LONG idx = 0;
    assert(SUCCEEDED(SafeArrayGetElement(sel_sa, &idx, &sel_unk)) && sel_unk);
    ITextRangeProvider *sel_range = NULL;
    assert(SUCCEEDED(sel_unk->lpVtbl->QueryInterface(sel_unk, &IID_ITextRangeProvider, (void **)&sel_range)) && sel_range);

    BSTR sel_txt = NULL;
    assert(SUCCEEDED(sel_range->lpVtbl->GetText(sel_range, -1, &sel_txt)) && sel_txt);
    assert(wcslen(sel_txt) == 2 && sel_txt[0] == 0xD83D && sel_txt[1] == 0xDCDD);
    SysFreeString(sel_txt);

    // Expand selection to line -> "Hội An 📝\n".
    assert(SUCCEEDED(sel_range->lpVtbl->ExpandToEnclosingUnit(sel_range, TextUnit_Line)));
    BSTR line_txt = NULL;
    assert(SUCCEEDED(sel_range->lpVtbl->GetText(sel_range, -1, &line_txt)) && line_txt);
    assert(wcscmp(line_txt, L"H\u1ed9i An \U0001f4dd\n") == 0);
    SysFreeString(line_txt);

    // Bounding rectangles succeed for screen readers.
    SAFEARRAY *rects = NULL;
    assert(SUCCEEDED(sel_range->lpVtbl->GetBoundingRectangles(sel_range, &rects)) && rects);
    SafeArrayDestroy(rects);

    // A copy reads the same text while the document is current.
    ITextRangeProvider *copy = NULL;
    BSTR copy_txt = NULL;
    assert(SUCCEEDED(sel_range->lpVtbl->Clone(sel_range, &copy)) && copy);
    assert(SUCCEEDED(copy->lpVtbl->GetText(copy, -1, &copy_txt)));
    assert(SysStringLen(copy_txt) == 10); // the whole first line
    SysFreeString(copy_txt);
    copy->lpVtbl->Release(copy);

    // A previously acquired range must not retain text after switching to a
    // document whose full UIA snapshot is unavailable or switching to another tab.
    np_vp_set_accessible_state(vp, L"Large.txt", L"bounded window text", 19, 0, 7, 1);
    BSTR stale = NULL;
    assert(SUCCEEDED(sel_range->lpVtbl->GetText(sel_range, -1, &stale)));
    assert(SysStringLen(stale) == 0);
    SysFreeString(stale);
    assert(sel_range->lpVtbl->Select(sel_range) == UIA_E_ELEMENTNOTAVAILABLE);
    // Copying the stale range must not make it readable again.
    assert(SUCCEEDED(sel_range->lpVtbl->Clone(sel_range, &copy)) && copy);
    assert(SUCCEEDED(copy->lpVtbl->GetText(copy, -1, &copy_txt)));
    assert(SysStringLen(copy_txt) == 0);
    SysFreeString(copy_txt);
    assert(copy->lpVtbl->Select(copy) == UIA_E_ELEMENTNOTAVAILABLE);
    copy->lpVtbl->Release(copy);

    // Newly acquired range reads the bounded window and refuses SetValue (read-only).
    ITextRangeProvider *large_range = NULL;
    assert(SUCCEEDED(tp->lpVtbl->get_DocumentRange(tp, &large_range)) && large_range);
    BSTR bounded = NULL;
    assert(SUCCEEDED(large_range->lpVtbl->GetText(large_range, -1, &bounded)) && bounded);
    assert(wcscmp(bounded, L"bounded window text") == 0);
    SysFreeString(bounded);

    IUnknown *ro_unk = NULL;
    assert(SUCCEEDED(prov->lpVtbl->GetPatternProvider(prov, UIA_ValuePatternId, &ro_unk)) && ro_unk);
    IValueProvider *ro_pat = NULL;
    assert(SUCCEEDED(ro_unk->lpVtbl->QueryInterface(ro_unk, &IID_IValueProvider, (void **)&ro_pat)) && ro_pat);
    BOOL ro_flag = FALSE;
    assert(SUCCEEDED(ro_pat->lpVtbl->get_IsReadOnly(ro_pat, &ro_flag)) && ro_flag);
    assert(ro_pat->lpVtbl->SetValue(ro_pat, L"overwrite") == E_ACCESSDENIED);
    ro_pat->lpVtbl->Release(ro_pat);
    ro_unk->lpVtbl->Release(ro_unk);

    // Explicit tab reset (empty name, e.g. switching between two Untitled tabs) invalidates old range.
    np_vp_set_accessible_state(vp, L"", NULL, 0, 0, 0, 1);
    np_vp_set_accessible_state(vp, L"Untitled", L"second untitled", 15, 0, 0, 0);
    BSTR stale2 = NULL;
    assert(SUCCEEDED(large_range->lpVtbl->GetText(large_range, -1, &stale2)));
    assert(SysStringLen(stale2) == 0);
    SysFreeString(stale2);
    large_range->lpVtbl->Release(large_range);

    sel_range->lpVtbl->Release(sel_range);
    sel_unk->lpVtbl->Release(sel_unk);
    SafeArrayDestroy(sel_sa);
    tp->lpVtbl->Release(tp);
    txt_unk->lpVtbl->Release(txt_unk);
    prov->lpVtbl->Release(prov);
}

static void verify_fold_click_and_completion_keys(NpViewport *vp, HWND hwnd) {
    np_vp_clear_input(vp);
    np_vp_set_chrome_options(vp, 1, 1, 10);
    assert(np_vp_set_line_guides_fold(vp, 0, 0, 1));
    // Click inside gutter on line 0 -> emits NP_IN_TOGGLE_FOLD for line 0!
    SendMessageW(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(8, 12));
    SendMessageW(hwnd, WM_LBUTTONUP, 0, MAKELPARAM(8, 12));
    NpInputEvent ev;
    assert(np_vp_poll_input(vp, &ev) && ev.kind == NP_IN_TOGGLE_FOLD && ev.line_index == 0);

    // Completion popup keyboard routing + IME suppression.
    const wchar_t *items = L"alpha\nbeta";
    np_vp_set_completions(vp, items, (uint32_t)wcslen(items), 0);
    SendMessageW(hwnd, WM_KEYDOWN, VK_DOWN, 0);
    SendMessageW(hwnd, WM_KEYDOWN, VK_UP, 0);
    SendMessageW(hwnd, WM_KEYDOWN, VK_TAB, 0);
    SendMessageW(hwnd, WM_KEYDOWN, VK_ESCAPE, 0);
    assert(np_vp_poll_input(vp, &ev) && ev.kind == NP_IN_COMPLETE_MOVE && ev.motion == 1);
    assert(np_vp_poll_input(vp, &ev) && ev.kind == NP_IN_COMPLETE_MOVE && ev.motion == 0);
    assert(np_vp_poll_input(vp, &ev) && ev.kind == NP_IN_COMPLETE_ACCEPT);
    assert(np_vp_poll_input(vp, &ev) && ev.kind == NP_IN_COMPLETE_DISMISS);

    // Starting IME composition automatically dismisses open completions!
    SendMessageW(hwnd, WM_IME_STARTCOMPOSITION, 0, 0);
    SendMessageW(hwnd, WM_IME_ENDCOMPOSITION, 0, 0);
    assert(np_vp_poll_input(vp, &ev) && ev.kind == NP_IN_COMPLETE_DISMISS);
    assert(np_vp_poll_input(vp, &ev) && ev.kind == NP_IN_IME_START);
    assert(np_vp_poll_input(vp, &ev) && ev.kind == NP_IN_IME_CANCEL);
    np_vp_set_completions(vp, NULL, 0, 0);
}

int main(void) {
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);

    NpViewport *vp = np_vp_create(1);
    assert(vp != NULL);
    np_vp_set_style(vp, L"Consolas", 12.0f, 100, 96, 0, 0);
    np_vp_set_viewport_size(vp, 420, 100);

    const wchar_t *l0 = L"H\u1ed9i An \U0001f4dd";
    const wchar_t *l1 = L"Second line";
    NpLineInput lines[2] = {
        { 0, l0, (uint32_t)wcslen(l0), NULL, 0, NULL, 0, 0 },
        { 1, l1, (uint32_t)wcslen(l1), NULL, 0, NULL, 0, -1 },
    };
    assert(np_vp_set_lines(vp, 1, lines, 2));

    HINSTANCE inst = GetModuleHandleW(NULL);
    HWND parent = CreateWindowW(L"STATIC", NULL, WS_POPUP, -3000, -3000, 440, 120, NULL, NULL, inst, NULL);
    assert(parent != NULL);
    HWND child = np_vp_create_window(vp, parent, 0, 0, 420, 100);
    assert(child != NULL);
    ShowWindow(parent, SW_SHOWNOACTIVATE);

    verify_keyboard_and_unicode_char_input(vp, child);
    verify_mouse_clicks_and_drag(vp, child);
    verify_ime_lifecycle_and_underline(vp, child);
    // Explicit opt-in only. This smoke check replaces the system clipboard.
    if (GetEnvironmentVariableW(L"NP_TEST_SYSTEM_CLIPBOARD", NULL, 0)) verify_clipboard_unicode(child);
    verify_uia_screen_reader_access(vp, child);
    verify_fold_click_and_completion_keys(vp, child);

    np_vp_destroy(vp);
    DestroyWindow(parent);
    CoUninitialize();
    puts("Phase 4 & 12 input, Vietnamese/surrogate WM_CHAR, mouse, IME, fold click, completion keys and UIA passed");
    return 0;
}
