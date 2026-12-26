#pragma once

// Formatting applies to the preview alone. The editable control remains plain text.
static HWND preview_source;

void preview_finish(void) {
    if (preview) DestroyWindow(preview);
    preview = preview_source = NULL;
}

static void preview_format(unsigned style, Colors c, WPARAM target) {
    unsigned base = style / 16, kind = style % 16;
    if (!base) base = kind;
    CHARFORMAT2W f = {
        .cbSize = sizeof f,
        .dwMask = CFM_COLOR | CFM_BACKCOLOR | CFM_SIZE | CFM_FACE |
                  CFM_BOLD | CFM_ITALIC | CFM_STRIKEOUT,
        .crTextColor = c.ink, .crBackColor = c.page, .yHeight = 240
    };
    wcscpy_s(f.szFaceName, LF_FACESIZE, L"Segoe UI");
    if (base >= 1 && base <= 6) {
        static const int heading[] = {0, 480, 390, 330, 300, 270, 240};
        f.yHeight = heading[base];
        f.dwEffects |= CFE_BOLD;
        if (base <= 2) f.crTextColor = c.accent;
    }
    if (base == 8) f.dwEffects |= CFE_ITALIC;
    if (base == 8 || base == 9) f.crTextColor = c.accent;
    if (kind == 7) {
        wcscpy_s(f.szFaceName, LF_FACESIZE, L"Consolas");
        f.crBackColor = c.strip;
        f.yHeight = 225;
    }
    if (kind == 10) f.dwEffects |= CFE_BOLD;
    if (kind == 11) f.dwEffects |= CFE_ITALIC;
    if (kind == 12) f.dwEffects |= CFE_STRIKEOUT;
    SendMessageW(preview, EM_SETCHARFORMAT, target, (LPARAM)&f);
}

void np_preview(int enabled, const WCHAR *text, size_t length, const uint64_t *spans, size_t n, const WCHAR *raw, size_t raw_len) {
    if (!enabled || !length) {
        web_bounds(NULL);
        web_render(frame,NULL,0,0,100);
        if (preview) {
            if (GetFocus() == preview && editor) SetFocus(editor);
            preview_finish();
            layout();
        }
        return;
    }
    if (!preview) {
        preview = CreateWindowExW(0, MSFTEDIT_CLASS, L"",
            WS_CHILD | WS_VSCROLL | ES_MULTILINE | ES_READONLY,
            0, 0, 0, 0, frame, NULL, instance, NULL);
        if (!preview) return;
        look_control(preview);
        SendMessageW(preview, EM_EXLIMITTEXT, 0, INT_MAX - 1);
        SendMessageW(preview, EM_SETUNDOLIMIT, 0, 0);
        SendMessageW(preview, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN,
                     MAKELPARAM(px(20), px(16)));
        layout();
    }
    POINT scroll = {0};
    CHARRANGE selection = {0};
    if (preview_source == editor) {
        SendMessageW(preview, EM_GETSCROLLPOS, 0, (LPARAM)&scroll);
        SendMessageW(preview, EM_EXGETSEL, 0, (LPARAM)&selection);
    }
    preview_source = editor;
    Colors c = colors();
    SendMessageW(preview, WM_SETREDRAW, FALSE, 0);
    SendMessageW(preview, EM_SETBKGNDCOLOR, 0, c.page);
    SendMessageW(preview, EM_SETZOOM, zoom, 100);
    // Insert literal UTF-16, even for notes that look like RTF.
    SendMessageW(preview, EM_SETREADONLY, FALSE, 0);
    SendMessageW(preview, EM_SETSEL, 0, -1);
    SendMessageW(preview, EM_REPLACESEL, FALSE, (LPARAM)text);
    preview_format(0, c, SCF_ALL);
    PARAFORMAT2 para = {.cbSize=sizeof para, .dwMask=PFM_TABSTOPS|PFM_SPACEAFTER,
                        .cTabCount=MAX_TAB_STOPS, .dySpaceAfter=65};
    for (int i=0; i<para.cTabCount; i++) para.rgxTabs[i] = 2160 + 1450*i;
    SendMessageW(preview, EM_SETSEL, 0, -1);
    SendMessageW(preview, EM_SETPARAFORMAT, 0, (LPARAM)&para);
    for (size_t i = 0; i + 2 < n; i += 3) {
        if (spans[i] >= spans[i+1] || spans[i+1] >= length) continue;
        SendMessageW(preview, EM_SETSEL, (WPARAM)spans[i], (LPARAM)spans[i+1]);
        preview_format((unsigned)spans[i+2], c, SCF_SELECTION);
    }
    SendMessageW(preview, EM_SETREADONLY, TRUE, 0);
    SendMessageW(preview, EM_EXSETSEL, 0, (LPARAM)&selection);
    SendMessageW(preview, EM_SETSCROLLPOS, 0, (LPARAM)&scroll);
    SendMessageW(preview, WM_SETREDRAW, TRUE, 0);
    if (flags & 8) ShowWindow(preview, SW_HIDE);
    InvalidateRect(preview, NULL, TRUE);
    web_render(frame,raw_len>1?raw:NULL,c.page,c.ink,zoom);
}
