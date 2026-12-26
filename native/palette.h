#pragma once

// Phase 12: Command Palette (Ctrl+Shift+P) and Quick File Switcher (Ctrl+P).
// Compact top-anchored filterable overlay owned by the frame window.
enum { PaletteCommands = 1, PaletteTabs = 2 };
enum { PaletteEdit = 950, PaletteList = 951 };

typedef struct {
    int id;         // command ID (PaletteCommands) or tab index (PaletteTabs)
    int enabled;    // 1 when actionable, 0 when disabled/grayed
    int score;      // match rank (higher = better)
    WCHAR label[160];
    WCHAR detail[320]; // shortcut text or disambiguating path
} PaletteEntry;

static struct {
    HWND win, edit, list;
    int mode;
    PaletteEntry *all;
    int all_count, all_cap;
    int *filtered;
    int filtered_count;
    WCHAR query[128];
} palette;

static WCHAR **tab_paths;
static int tab_paths_cap;

static void tab_path_reserve(int idx) {
    if (idx < tab_paths_cap) return;
    int next = tab_paths_cap ? tab_paths_cap * 2 : 16;
    while (next <= idx) next *= 2;
    WCHAR **grown = (WCHAR **)realloc(tab_paths, (size_t)next * sizeof(*tab_paths));
    if (!grown) return;
    for (int i = tab_paths_cap; i < next; ++i) grown[i] = NULL;
    tab_paths = grown;
    tab_paths_cap = next;
}

static void tab_path_set(int idx, const WCHAR *path) {
    if (idx < 0 || idx >= 64000) return;
    tab_path_reserve(idx);
    if (idx >= tab_paths_cap) return;
    free(tab_paths[idx]);
    tab_paths[idx] = (path && *path) ? _wcsdup(path) : NULL;
}

static void tab_path_remove(int idx, int total_after) {
    if (idx < 0 || idx >= tab_paths_cap) return;
    free(tab_paths[idx]);
    int move_n = min(total_after, tab_paths_cap - 1) - idx;
    if (move_n > 0) memmove(tab_paths + idx, tab_paths + idx + 1, (size_t)move_n * sizeof(*tab_paths));
    if (total_after < tab_paths_cap) tab_paths[total_after] = NULL;
}

static void tab_paths_free(void) {
    for (int i = 0; i < tab_paths_cap; ++i) free(tab_paths[i]);
    free(tab_paths);
    tab_paths = NULL;
    tab_paths_cap = 0;
}

static void palette_clear_entries(void) {
    free(palette.all);
    free(palette.filtered);
    palette.all = NULL;
    palette.filtered = NULL;
    palette.all_count = palette.all_cap = palette.filtered_count = 0;
}

static void palette_push(int id, int enabled, const WCHAR *label, const WCHAR *detail) {
    if (palette.all_count == palette.all_cap) {
        int cap = palette.all_cap ? palette.all_cap * 2 : 64;
        PaletteEntry *grown = (PaletteEntry *)realloc(palette.all, (size_t)cap * sizeof(*palette.all));
        if (!grown) return;
        palette.all = grown;
        palette.all_cap = cap;
    }
    PaletteEntry *e = &palette.all[palette.all_count++];
    e->id = id;
    e->enabled = enabled ? 1 : 0;
    e->score = 0;
    wcsncpy_s(e->label, ARRAYSIZE(e->label), label ? label : L"", _TRUNCATE);
    wcsncpy_s(e->detail, ARRAYSIZE(e->detail), detail ? detail : L"", _TRUNCATE);
}

static void palette_strip_amp(const WCHAR *src, WCHAR *dst, size_t cap) {
    size_t out = 0;
    for (; *src && out + 1 < cap; ++src) {
        if (*src == L'&') {
            if (src[1] == L'&') { dst[out++] = L'&'; ++src; }
            continue;
        }
        dst[out++] = *src;
    }
    dst[out] = 0;
}

static void palette_collect_menu(HMENU menu, const WCHAR *prefix) {
    if (!menu) return;
    int n = GetMenuItemCount(menu);
    for (int i = 0; i < n; ++i) {
        UINT state = GetMenuState(menu, (UINT)i, MF_BYPOSITION);
        if (state == (UINT)-1 || (state & MF_SEPARATOR)) continue;
        WCHAR raw[160] = L"";
        GetMenuStringW(menu, (UINT)i, raw, ARRAYSIZE(raw), MF_BYPOSITION);
        if (!*raw) continue;
        WCHAR *tab = wcschr(raw, L'\t');
        WCHAR shortcut[64] = L"";
        if (tab) {
            *tab = 0;
            wcsncpy_s(shortcut, ARRAYSIZE(shortcut), tab + 1, _TRUNCATE);
        }
        WCHAR clean[128];
        palette_strip_amp(raw, clean, ARRAYSIZE(clean));
        WCHAR full[160];
        if (prefix && *prefix) swprintf_s(full, ARRAYSIZE(full), L"%ls: %ls", prefix, clean);
        else wcsncpy_s(full, ARRAYSIZE(full), clean, _TRUNCATE);

        HMENU sub = GetSubMenu(menu, i);
        if (sub) {
            palette_collect_menu(sub, full);
            continue;
        }
        UINT id = GetMenuItemID(menu, i);
        if (!id || id == (UINT)-1 || id == 148 || id == 149) continue;
        int enabled = !(state & (MF_GRAYED | MF_DISABLED));
        palette_push((int)id, enabled, full, shortcut);
    }
}

static void palette_collect_tabs(void) {
    if (!tabs || count <= 0) return;
    WCHAR names[256][128];
    int capped = count < 256 ? count : 256;
    for (int i = 0; i < capped; ++i) {
        WCHAR title[256] = L"";
        TCITEMW ti = { .mask = TCIF_TEXT, .pszText = title, .cchTextMax = ARRAYSIZE(title) };
        TabCtrl_GetItem(tabs, i, &ti);
        const WCHAR *base = title[0] == L'*' ? title + 1 : title;
        wcsncpy_s(names[i], ARRAYSIZE(names[i]), base, _TRUNCATE);
    }
    int active = TabCtrl_GetCurSel(tabs);
    for (int i = 0; i < count; ++i) {
        WCHAR title[256] = L"";
        TCITEMW ti = { .mask = TCIF_TEXT, .pszText = title, .cchTextMax = ARRAYSIZE(title) };
        TabCtrl_GetItem(tabs, i, &ti);
        const WCHAR *base = title[0] == L'*' ? title + 1 : title;
        int dup = 0;
        for (int j = 0; j < capped; ++j) {
            if (j != i && !_wcsicmp(names[j], base)) { dup = 1; break; }
        }
        const WCHAR *full_path = (i < tab_paths_cap && tab_paths[i]) ? tab_paths[i] : L"";
        WCHAR detail[320] = L"";
        if (*full_path) {
            if (dup) {
                wcsncpy_s(detail, ARRAYSIZE(detail), full_path, _TRUNCATE);
            } else {
                const WCHAR *slash = wcsrchr(full_path, L'\\');
                if (slash && slash > full_path) {
                    size_t dir_len = (size_t)(slash - full_path);
                    if (dir_len >= ARRAYSIZE(detail)) dir_len = ARRAYSIZE(detail) - 1;
                    wmemcpy(detail, full_path, dir_len);
                    detail[dir_len] = 0;
                } else {
                    wcsncpy_s(detail, ARRAYSIZE(detail), full_path, _TRUNCATE);
                }
            }
        } else {
            if (dup) swprintf_s(detail, ARRAYSIZE(detail), L"Untitled draft (Tab %d)", i + 1);
            else wcscpy_s(detail, ARRAYSIZE(detail), L"Untitled draft");
        }
        if (i == active) {
            size_t dl = wcslen(detail);
            if (dl + 12 < ARRAYSIZE(detail)) wcscat_s(detail, ARRAYSIZE(detail), L"  [active]");
        }
        palette_push(i, 1, title, detail);
    }
}

static int palette_score_text(const WCHAR *hay, const WCHAR *needle) {
    if (!needle || !*needle) return 100;
    if (!hay || !*hay) return 0;
    size_t hlen = wcslen(hay), nlen = wcslen(needle);
    // 1. Exact prefix match (highest score).
    if (hlen >= nlen && !_wcsnicmp(hay, needle, nlen)) return 1000 - (int)min(hlen, (size_t)200);
    // 2. Contiguous substring match.
    for (size_t i = 0; i + nlen <= hlen; ++i) {
        if (!_wcsnicmp(hay + i, needle, nlen)) return 500 - (int)min(i, (size_t)200);
    }
    // 3. Ordered subsequence match.
    size_t ni = 0;
    for (size_t hi = 0; hi < hlen && ni < nlen; ++hi) {
        if (towlower(hay[hi]) == towlower(needle[ni])) ++ni;
    }
    return ni == nlen ? 100 : 0;
}

static void palette_filter(const WCHAR *query) {
    wcsncpy_s(palette.query, ARRAYSIZE(palette.query), query ? query : L"", _TRUNCATE);
    free(palette.filtered);
    palette.filtered = NULL;
    palette.filtered_count = 0;
    if (palette.all_count <= 0) return;
    palette.filtered = (int *)malloc((size_t)palette.all_count * sizeof(int));
    if (!palette.filtered) return;

    for (int i = 0; i < palette.all_count; ++i) {
        int s1 = palette_score_text(palette.all[i].label, palette.query);
        int s2 = palette_score_text(palette.all[i].detail, palette.query);
        int score = s1 >= s2 ? s1 : (s2 > 0 ? s2 / 2 : 0);
        if (score > 0) {
            palette.all[i].score = score + (palette.all[i].enabled ? 10 : 0);
            palette.filtered[palette.filtered_count++] = i;
        }
    }
    // Stable insertion sort by descending score when filtering.
    if (*palette.query) {
        for (int i = 1; i < palette.filtered_count; ++i) {
            int key = palette.filtered[i];
            int ks = palette.all[key].score;
            int j = i - 1;
            while (j >= 0 && palette.all[palette.filtered[j]].score < ks) {
                palette.filtered[j + 1] = palette.filtered[j];
                --j;
            }
            palette.filtered[j + 1] = key;
        }
    }
    if (palette.list) {
        SendMessageW(palette.list, LB_RESETCONTENT, 0, 0);
        for (int i = 0; i < palette.filtered_count; ++i) {
            SendMessageW(palette.list, LB_ADDSTRING, 0, (LPARAM)palette.all[palette.filtered[i]].label);
        }
        // Select first enabled match when available.
        int first_sel = 0;
        for (int i = 0; i < palette.filtered_count; ++i) {
            if (palette.all[palette.filtered[i]].enabled) { first_sel = i; break; }
        }
        if (palette.filtered_count > 0) SendMessageW(palette.list, LB_SETCURSEL, (WPARAM)first_sel, 0);
    }
}

static void palette_layout(void) {
    if (!palette.win || !frame) return;
    RECT fr;
    GetClientRect(frame, &fr);
    int pw = min(px(520), max(px(280), (int)(fr.right - px(32))));
    int rows = min(10, max(1, palette.filtered_count));
    int item_h = px(26);
    int ph = px(44) + rows * item_h + px(8);
    if (ph > fr.bottom - chrome_top() - chrome_bottom() - px(16)) {
        ph = max(px(120), fr.bottom - chrome_top() - chrome_bottom() - px(16));
    }
    int x = (fr.right - pw) / 2;
    int y = chrome_top() + px(8);
    SetWindowPos(palette.win, HWND_TOP, x, y, pw, ph, SWP_NOACTIVATE);
    if (palette.edit) SetWindowPos(palette.edit, NULL, px(10), px(10), pw - px(20), px(24), SWP_NOZORDER | SWP_NOACTIVATE);
    if (palette.list) SetWindowPos(palette.list, NULL, px(6), px(40), pw - px(12), ph - px(46), SWP_NOZORDER | SWP_NOACTIVATE);
    InvalidateRect(palette.win, NULL, TRUE);
}

static void palette_close(int restore_focus) {
    if (palette.win) {
        DestroyWindow(palette.win);
        palette.win = palette.edit = palette.list = NULL;
    }
    palette.mode = 0;
    palette_clear_entries();
    if (restore_focus && editor && !hidden) SetFocus(editor);
}

static int palette_accept(int row) {
    if (row < 0 || row >= palette.filtered_count) return 0;
    PaletteEntry chosen_item = palette.all[palette.filtered[row]];
    if (!chosen_item.enabled) {
        if (!hidden) MessageBeep(MB_OK);
        return 0;
    }
    int mode = palette.mode;
    palette_close(1);
    if (mode == PaletteCommands) {
        dispatch_command(chosen_item.id);
    } else if (mode == PaletteTabs) {
        if (chosen_item.id >= 0 && chosen_item.id < count && chosen_item.id != TabCtrl_GetCurSel(tabs)) {
            pending = 1000 + chosen_item.id;
        }
    }
    return 1;
}

static LRESULT CALLBACK palette_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    Colors c = colors();
    switch (msg) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT r;
        GetClientRect(h, &r);
        look_box(dc, r, c.strip, mix(c.ink, c.strip, 32));
        RECT eb = { px(8), px(8), r.right - px(8), px(36) };
        look_box(dc, eb, c.page, c.accent);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_CTLCOLOREDIT:
        return look_brush((HDC)wp, c.ink, c.page);
    case WM_CTLCOLORLISTBOX:
        return look_brush((HDC)wp, c.ink, c.strip);
    case WM_MEASUREITEM: {
        MEASUREITEMSTRUCT *m = (MEASUREITEMSTRUCT *)lp;
        m->itemHeight = (UINT)px(26);
        return TRUE;
    }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT *d = (DRAWITEMSTRUCT *)lp;
        if ((int)d->itemID < 0 || (int)d->itemID >= palette.filtered_count) return TRUE;
        const PaletteEntry *e = &palette.all[palette.filtered[d->itemID]];
        int sel = (d->itemState & ODS_SELECTED) != 0;
        COLORREF bg = sel ? mix(c.accent, c.strip, 22) : c.strip;
        COLORREF fg = !e->enabled ? mix(c.ink, c.strip, 38) : c.ink;
        COLORREF dim = !e->enabled ? mix(c.ink, c.strip, 30) : mix(c.ink, c.strip, 62);
        look_fill(d->hDC, d->rcItem, bg);
        RECT lr = d->rcItem;
        lr.left += px(10);
        lr.right -= px(10);
        HGDIOBJ old = SelectObject(d->hDC, look_font());
        SetBkMode(d->hDC, TRANSPARENT);
        if (*e->detail) {
            SetTextColor(d->hDC, dim);
            RECT dr = lr;
            DrawTextW(d->hDC, e->detail, -1, &dr, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
            SIZE ds = { 0 };
            GetTextExtentPoint32W(d->hDC, e->detail, (int)wcslen(e->detail), &ds);
            lr.right = max(lr.left + px(80), lr.right - min(ds.cx + px(12), (lr.right - lr.left) / 2));
        }
        SetTextColor(d->hDC, fg);
        DrawTextW(d->hDC, e->label, -1, &lr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        SelectObject(d->hDC, old);
        return TRUE;
    }
    case WM_COMMAND: {
        int id = LOWORD(wp), code = HIWORD(wp);
        if (id == PaletteEdit && code == EN_CHANGE) {
            WCHAR q[128] = L"";
            GetWindowTextW(palette.edit, q, ARRAYSIZE(q));
            palette_filter(q);
            palette_layout();
            return 0;
        }
        if (id == PaletteList && (code == LBN_DBLCLK || code == LBN_SELCHANGE)) {
            if (code == LBN_DBLCLK) {
                int sel = (int)SendMessageW(palette.list, LB_GETCURSEL, 0, 0);
                palette_accept(sel);
            }
            return 0;
        }
        break;
    }
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static void palette_open(int mode) {
    if (!frame) return;
    if (palette.win) palette_close(0);
    palette.mode = mode;
    palette_clear_entries();
    if (mode == PaletteCommands) palette_collect_menu(menu_bar, L"");
    else palette_collect_tabs();

    WNDCLASSW cls = { .lpfnWndProc = palette_proc, .hInstance = instance,
                      .lpszClassName = L"NotepadBlood.Palette", .hCursor = LoadCursorW(NULL, IDC_ARROW) };
    RegisterClassW(&cls);
    palette.win = CreateWindowExW(WS_EX_CONTROLPARENT, cls.lpszClassName,
        mode == PaletteCommands ? L"Command Palette" : L"Quick File Switcher",
        WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, 100, 100, frame, NULL, instance, NULL);
    if (!palette.win) { palette_clear_entries(); palette.mode = 0; return; }
    palette.edit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
        0, 0, 100, 24, palette.win, (HMENU)(INT_PTR)PaletteEdit, instance, NULL);
    palette.list = CreateWindowExW(0, L"LISTBOX", L"",
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
        0, 0, 100, 100, palette.win, (HMENU)(INT_PTR)PaletteList, instance, NULL);
    SendMessageW(palette.edit, WM_SETFONT, (WPARAM)look_font(), FALSE);
    SendMessageW(palette.list, WM_SETFONT, (WPARAM)look_font(), FALSE);
    SendMessageW(palette.edit, EM_SETCUEBANNER, TRUE,
        (LPARAM)(mode == PaletteCommands ? L"Type a command\x2026" : L"Switch to open tab\x2026"));

    palette_filter(L"");
    palette_layout();
    ShowWindow(palette.win, SW_SHOW);
    if (!hidden) SetFocus(palette.edit);
}

static int palette_translate(MSG *msg) {
    if (!palette.win) return 0;
    if (msg->message == WM_LBUTTONDOWN && msg->hwnd != palette.win && !IsChild(palette.win, msg->hwnd)) {
        palette_close(1);
        return 0;
    }
    if (msg->hwnd != palette.win && !IsChild(palette.win, msg->hwnd)) return 0;
    if (msg->message == WM_KEYDOWN) {
        int key = (int)msg->wParam;
        if (key == VK_ESCAPE) {
            palette_close(1);
            return 1;
        }
        if (key == VK_RETURN) {
            int sel = (int)SendMessageW(palette.list, LB_GETCURSEL, 0, 0);
            palette_accept(sel);
            return 1;
        }
        if (key == VK_UP || key == VK_DOWN) {
            if (palette.filtered_count > 0) {
                int sel = (int)SendMessageW(palette.list, LB_GETCURSEL, 0, 0);
                if (sel < 0) sel = 0;
                sel = key == VK_DOWN ? (sel + 1) % palette.filtered_count
                                     : (sel + palette.filtered_count - 1) % palette.filtered_count;
                SendMessageW(palette.list, LB_SETCURSEL, (WPARAM)sel, 0);
            }
            return 1;
        }
    }
    return 0;
}
