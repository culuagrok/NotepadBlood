#pragma once

// The top strip, the optional menu bar and the status bar are painted on the
// frame itself. One list of items drives painting, hit tests and tooltips.
enum { ChromeRule=-1, ChromeText, ChromeIcon, ChromeMenu, ChromeAdd, ChromeFind, ChromeMinimize, ChromeMaximize,
       ChromeClose, ChromeWrap, ChromeEncoding, ChromeEol, ChromeZoom, ChromeBar };
enum { ChromeMenus=3 };
typedef struct { int id; RECT r; WCHAR label[64]; } ChromeItem;
static struct {
    ChromeItem items[ChromeBar+ChromeMenus+8];
    int n, strip, hot, down, bar, pad, clicked;
    int open, next, top, sub;
    POINT at;
    HWND tips;
    HICON icon;
    WCHAR info[3][64];
} chrome;
static void dispatch_command(int cmd);

static int chrome_top(void) { return px(chrome.bar ? 62 : 36); }
static int chrome_bottom(void) { return px(24); }

static int chrome_width(HDC dc, const WCHAR *s) {
    SIZE size = {0};
    GetTextExtentPoint32W(dc,s,(int)wcslen(s),&size);
    return size.cx;
}
static void chrome_put(int id, int left, int top, int right, int bottom, const WCHAR *label) {
    if (chrome.n >= ARRAYSIZE(chrome.items)) return;
    ChromeItem *it = &chrome.items[chrome.n++];
    *it = (ChromeItem){.id=id,.r={left,top,right,bottom}};
    wcsncpy_s(it->label,ARRAYSIZE(it->label),label,_TRUNCATE);
}
static ChromeItem *chrome_item(int id) {
    for (int i=0; i<chrome.n; i++) if (chrome.items[i].id == id) return &chrome.items[i];
    return NULL;
}
static int chrome_hit(POINT p) {
    for (int i=0; i<chrome.n; i++)
        if (chrome.items[i].id > 0 && PtInRect(&chrome.items[i].r,p)) return chrome.items[i].id;
    return 0;
}
static void chrome_redraw(int id) {
    ChromeItem *it = id > 0 ? chrome_item(id) : NULL;
    if (it) InvalidateRect(frame,&it->r,FALSE);
}

static void chrome_tips(void) {
    static const struct { int id; const WCHAR *text; } tips[] = {
        {ChromeMenu,L"Menu (Alt)"},{ChromeAdd,L"New tab"},{ChromeFind,L"Find and replace"},{ChromeWrap,L"Word wrap"},
        {ChromeEncoding,L"Encoding"},{ChromeEol,L"Line endings"},{ChromeZoom,L"Zoom"}
    };
    int fresh = !chrome.tips;
    if (fresh) {
        chrome.tips = CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,NULL,WS_POPUP|TTS_NOPREFIX,0,0,0,0,frame,NULL,instance,NULL);
        if (!chrome.tips) return;
        look_control(chrome.tips);
    }
    for (int i=0; i<ARRAYSIZE(tips); i++) {
        ChromeItem *it = chrome_item(tips[i].id);
        TTTOOLINFOW info = {.cbSize=TTTOOLINFOW_V1_SIZE,.uFlags=TTF_SUBCLASS,.hwnd=frame,.uId=tips[i].id,
                            .lpszText=(WCHAR*)tips[i].text};
        if (it) info.rect = it->r;
        SendMessageW(chrome.tips,fresh ? TTM_ADDTOOLW : TTM_NEWTOOLRECTW,0,(LPARAM)&info);
    }
}

// Items of the status bar. The text on the left gives way when space runs out.
static void chrome_status(void) {
    chrome.n = chrome.strip;
    RECT r;
    GetClientRect(frame,&r);
    int top = r.bottom-px(24), right = r.right-px(6), x = px(10);
    HDC dc = GetDC(frame);
    HGDIOBJ old = SelectObject(dc,look_font());
    for (int i=2; i>=0; i--) {
        if (!*chrome.info[i]) continue;
        int w = chrome_width(dc,chrome.info[i])+px(12);
        chrome_put(ChromeEncoding+i,right-w,top,right,r.bottom,chrome.info[i]);
        right -= w+px(4);
    }
    if (editor) {
        WCHAR text[3][64];
        if (engine_mode) {
            if (engine_status_cursors > 1) swprintf_s(text[0],64,L"%llu cursors",(unsigned long long)engine_status_cursors);
            else swprintf_s(text[0],64,L"Ln %llu, Col %llu",(unsigned long long)engine_status_line,(unsigned long long)engine_status_col);
        } else {
            CHARRANGE sel;
            SendMessageW(editor,EM_EXGETSEL,0,(LPARAM)&sel);
            int line = (int)SendMessageW(editor,EM_EXLINEFROMCHAR,0,sel.cpMin);
            int start = (int)SendMessageW(editor,EM_LINEINDEX,line,0);
            if (multi_count() > 1) swprintf_s(text[0],64,L"%d cursors",multi_count());
            else swprintf_s(text[0],64,L"Ln %d, Col %ld",line+1,sel.cpMin-start+1);
        }
        swprintf_s(text[1],64,L"%d / %d tabs",TabCtrl_GetCurSel(tabs)+1,count);
        wcscpy_s(text[2],64,flags&1 ? L"Wrap" : L"No wrap");
        for (int i=0; i<3; i++) {
            int pill = i==2 ? px(12) : 0, w = chrome_width(dc,text[i])+pill;
            if (x+px(14)+w > right) break;
            if (i) {
                chrome_put(ChromeRule,x+px(7),top,x+px(8),r.bottom,L"");
                x += px(pill ? 9 : 15);
            }
            chrome_put(pill ? ChromeWrap : ChromeText,x,top,x+w,r.bottom,text[i]);
            x += w-(pill ? px(6) : 0);
        }
    }
    SelectObject(dc,old);
    ReleaseDC(frame,dc);
    chrome_tips();
}

// Place the strip and return the room the tabs may take.
static RECT chrome_strip(void) {
    RECT r, room = {0};
    chrome.n = chrome.strip = 0;
    GetClientRect(frame,&r);
    HDC dc = GetDC(frame);
    HGDIOBJ old = SelectObject(dc,look_font());
    int wide = r.right >= px(640), top = px(4), bottom = px(32), x = px(6), right = r.right;
    chrome_put(ChromeIcon,x,top,x+px(24),bottom,L"");
    x += px(28);
    int w = px(30)+(wide ? chrome_width(dc,L"Menu")+px(4) : 0);
    chrome_put(ChromeMenu,x,top,x+w,bottom,wide ? L"Menu" : L"");
    x += w+px(4);
    chrome_put(ChromeRule,x,0,x+px(1),px(36),L"");
    room.left = x+px(5);
    for (int id=ChromeClose; id>=ChromeMinimize; id--, right-=px(38))
        chrome_put(id,right-px(38),0,right,px(36),L"");
    right -= px(6);
    w = px(28)+(wide ? chrome_width(dc,L"Find")+px(6) : 0);
    chrome_put(ChromeFind,right-w,top,right,bottom,wide ? L"Find" : L"");
    // Always leave some bare strip after the New tab button to drag the window by.
    room.right = max(room.left,right-w-px(28+44));
    room.bottom = px(36);
    if (chrome.bar) {
        x = px(6);
        for (int i=0; i<ChromeMenus; i++) {
            WCHAR label[64], *to = label;
            GetMenuStringW(menu_bar,i,label,ARRAYSIZE(label),MF_BYPOSITION);
            for (WCHAR *s=label; *s; s++) if (*s != '&') *to++ = *s;
            *to = 0;
            w = chrome_width(dc,label)+px(16);
            chrome_put(ChromeBar+i,x,px(38),x+w,px(60),label);
            x += w;
        }
    }
    SelectObject(dc,old);
    ReleaseDC(frame,dc);
    chrome.strip = chrome.n;
    return room;
}

static void chrome_draw(HDC dc, const ChromeItem *it, Colors c) {
    RECT r = it->r;
    int hot = chrome.hot == it->id && it->id > 0, down = chrome.down == it->id && it->id > 0, on = 0;
    COLORREF ink = hot || down ? c.ink : mix(c.ink,c.strip,72);
    if (it->id == ChromeRule) {
        int middle = (r.top+r.bottom)/2;
        r.top = middle-px(7);
        r.bottom = middle+px(7);
        look_fill(dc,r,mix(c.ink,c.strip,20));
        return;
    }
    if (it->id == ChromeIcon) {
        if (chrome.icon) DrawIconEx(dc,r.left+px(4),r.top+px(6),chrome.icon,px(16),px(16),0,NULL,DI_NORMAL);
        return;
    }
    if (it->id == ChromeFind && search_window) { on = 1; ink = c.accent; }
    if (hot || down || on) {
        COLORREF back = on ? mix(c.accent,c.strip,hot ? 24 : 16) : mix(c.ink,c.strip,down ? 16 : 9);
        if (it->id == ChromeClose) { back = down ? HEX(b80d1c) : HEX(e81123); ink = HEX(ffffff); }
        if (it->id >= ChromeMinimize && it->id <= ChromeClose) look_fill(dc,r,back);
        else {
            RECT box = r;
            if (it->id >= ChromeWrap && it->id < ChromeBar) InflateRect(&box,0,-px(3));
            look_box(dc,box,back,back);
        }
    }
    static const WCHAR glyphs[] = {[ChromeMenu]=0xE700,[ChromeAdd]=0xE710,[ChromeFind]=0xE721,
        [ChromeMinimize]=0xE921,[ChromeMaximize]=0xE922,[ChromeClose]=0xE8BB};
    if (it->id > 0 && it->id < ARRAYSIZE(glyphs)) {
        WCHAR glyph = it->id == ChromeMaximize && IsZoomed(frame) ? 0xE923 : glyphs[it->id];
        RECT box = r;
        if (*it->label) box.right = box.left+px(30);
        // Thin strokes need more contrast than text to look equally strong.
        look_glyph(dc,box,glyph,it->id >= ChromeMinimize ? 10 : 12,on || (it->id == ChromeClose && (hot || down)) ? ink : c.ink);
        r.left += px(28);
    }
    if (!*it->label) return;
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,ink);
    SelectObject(dc,look_font());
    UINT align = it->id == ChromeText || it->id == ChromeMenu || it->id == ChromeFind ? DT_LEFT : DT_CENTER;
    DrawTextW(dc,it->label,-1,&r,align|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX|DT_NOCLIP);
}

static void chrome_paint(HDC dc, RECT r, Colors c) {
    COLORREF rule = mix(c.ink,c.strip,14);
    chrome_status();
    RECT line = {0,px(36)-1,r.right,px(36)};
    look_fill(dc,line,rule);
    if (chrome.bar) {
        line = (RECT){0,px(62)-1,r.right,px(62)};
        look_fill(dc,line,rule);
    }
    // Breathing room above the first line of text.
    line = (RECT){0,chrome_top(),r.right,chrome_top()+chrome.pad};
    look_fill(dc,line,c.page);
    line = (RECT){0,r.bottom-px(24),r.right,r.bottom-px(24)+1};
    look_fill(dc,line,rule);
    for (int i=0; i<chrome.n; i++) chrome_draw(dc,&chrome.items[i],c);
}

static void chrome_popup(HMENU menu, int id, int up) {
    ChromeItem *it = chrome_item(id);
    if (!it || !menu) return;
    RECT r = it->r;
    MapWindowPoints(frame,NULL,(POINT*)&r,2);
    chrome.down = id;
    chrome_redraw(id);
    TrackPopupMenu(menu,TPM_LEFTBUTTON|(up ? TPM_BOTTOMALIGN : TPM_TOPALIGN),r.left,up ? r.top : r.bottom,0,frame,NULL);
    chrome.down = 0;
    chrome_redraw(id);
    // The click that dismissed the menu must not open it again.
    POINT p;
    MSG msg;
    if (GetCursorPos(&p) && PtInRect(&r,p)) PeekMessageW(&msg,frame,WM_LBUTTONDOWN,WM_LBUTTONDOWN,PM_REMOVE);
}

// Copy a command into a status bar menu and mark the setting in use.
static void chrome_copy(HMENU to, int id, const WCHAR *current) {
    WCHAR label[160], tail[80];
    if (!GetMenuStringW(menu_bar,id,label,ARRAYSIZE(label),MF_BYCOMMAND)) return;
    swprintf_s(tail,ARRAYSIZE(tail),L"(%ls)",current);
    AppendMenuW(to,MF_STRING|(!wcscmp(label,current) || wcsstr(label,tail) ? MF_CHECKED : 0),id,label);
}
static void chrome_pick(int id) {
    HMENU menu = CreatePopupMenu(), format = format_menu;
    const WCHAR *current = chrome.info[id-ChromeEncoding];
    int first = id == ChromeEncoding ? 63 : id == ChromeEol ? 60 : 30;
    int last = id == ChromeEncoding ? 66 : first+2;
    for (int cmd=first; cmd<=last; cmd++) chrome_copy(menu,cmd,current);
    if (id == ChromeEncoding) {
        AppendMenuW(menu,MF_SEPARATOR,0,NULL);
        for (int i=2; i<=3; i++) {
            WCHAR label[80];
            GetMenuStringW(format,i,label,ARRAYSIZE(label),MF_BYPOSITION);
            AppendMenuW(menu,MF_POPUP,(UINT_PTR)GetSubMenu(format,i),label);
        }
    }
    chrome_popup(menu,id,1);
    // The legacy lists belong to the Format menu, so detach them first.
    for (int i=GetMenuItemCount(menu)-1; i>=0; i--) if (GetSubMenu(menu,i)) RemoveMenu(menu,i,MF_BYPOSITION);
    DestroyMenu(menu);
}

// While a menu of the bar is open, its neighbors open on hover and arrow keys.
static LRESULT CALLBACK chrome_filter(int code, WPARAM wp, LPARAM lp) {
    MSG *m = (MSG*)lp;
    int next = -1;
    if (code == MSGF_MENU && m->message == WM_MOUSEMOVE && (m->pt.x != chrome.at.x || m->pt.y != chrome.at.y)) {
        POINT p = m->pt;
        ScreenToClient(frame,&p);
        int id = chrome_hit(p);
        if (id >= ChromeBar && id != ChromeBar+chrome.open) next = id-ChromeBar;
    } else if (code == MSGF_MENU && m->message == WM_KEYDOWN) {
        if (m->wParam == VK_LEFT && chrome.top) next = (chrome.open+ChromeMenus-1)%ChromeMenus;
        if (m->wParam == VK_RIGHT && !chrome.sub) next = (chrome.open+1)%ChromeMenus;
    }
    if (next >= 0) {
        chrome.next = next;
        EndMenu();
        return 1;
    }
    return CallNextHookEx(NULL,code,wp,lp);
}
static void chrome_menu(int index, int keyboard) {
    if (keyboard) PostMessageW(frame,WM_KEYDOWN,VK_DOWN,0);
    if (!chrome.bar) {
        chrome_popup(index < 0 ? menu_bar : GetSubMenu(menu_bar,index),ChromeMenu,0);
        return;
    }
    HHOOK hook = SetWindowsHookExW(WH_MSGFILTER,chrome_filter,NULL,GetCurrentThreadId());
    for (index=max(0,index); index>=0; index=chrome.next) {
        chrome.open = index;
        chrome.next = -1;
        chrome.top = 1;
        chrome.sub = 0;
        GetCursorPos(&chrome.at);
        chrome_popup(GetSubMenu(menu_bar,index),ChromeBar+index,0);
    }
    if (hook) UnhookWindowsHookEx(hook);
}
static int chrome_mnemonic(WCHAR key) {
    for (int i=0; i<ChromeMenus; i++) {
        WCHAR label[64];
        GetMenuStringW(menu_bar,i,label,ARRAYSIZE(label),MF_BYPOSITION);
        WCHAR *mark = wcschr(label,'&');
        if (mark && towupper(mark[1]) == towupper(key)) return i;
    }
    return -1;
}

static void chrome_click(int id) {
    if (id >= ChromeBar) chrome_menu(id-ChromeBar,0);
    else if (id >= ChromeEncoding) chrome_pick(id);
    else if (id == ChromeMenu) chrome_popup(menu_bar,ChromeMenu,0);
    else if (id == ChromeAdd) dispatch_command(1);
    else if (id == ChromeWrap) dispatch_command(28);
    else if (id == ChromeFind) {
        if (search_window) SendMessageW(search_window,WM_CLOSE,0,0);
        else dispatch_command(100);
    }
}

static void chrome_hover(int id) {
    if (id == chrome.hot) return;
    chrome_redraw(chrome.hot);
    chrome.hot = id;
    chrome_redraw(id);
}
static void chrome_size(HWND h, RECT *r, LONG top) {
    // Keep the resize borders Windows reserved and take back its caption.
    r->top = top;
    if (!IsZoomed(h)) return;
    r->top += GetSystemMetrics(SM_CYSIZEFRAME)+GetSystemMetrics(SM_CXPADDEDBORDER);
    APPBARDATA bar = {.cbSize=sizeof bar};
    if (!(SHAppBarMessage(ABM_GETSTATE,&bar) & ABS_AUTOHIDE)) return;
    // A window over every pixel of the screen would keep a hidden taskbar from returning.
    MONITORINFO monitor = {.cbSize=sizeof monitor};
    GetMonitorInfoW(MonitorFromRect(r,MONITOR_DEFAULTTONEAREST),&monitor);
    for (UINT edge=ABE_LEFT; edge<=ABE_BOTTOM; edge++) {
        bar.uEdge = edge;
        bar.rc = monitor.rcMonitor;
        if (!SHAppBarMessage(ABM_GETAUTOHIDEBAREX,&bar)) continue;
        if (edge == ABE_LEFT) r->left += 2;
        else if (edge == ABE_TOP) r->top += 2;
        else if (edge == ABE_RIGHT) r->right -= 2;
        else r->bottom -= 2;
    }
}
static int chrome_button(WPARAM hit) {
    return hit == HTMINBUTTON ? ChromeMinimize : hit == HTMAXBUTTON ? ChromeMaximize : hit == HTCLOSE ? ChromeClose : 0;
}

// Frame messages for the compact strip and status bar.
static int chrome_message(HWND h, UINT msg, WPARAM wp, LPARAM lp, LRESULT *result) {
    *result = 0;
    if (msg == WM_NCCALCSIZE) {
        RECT *r = (RECT*)lp;
        LONG top = r->top;
        *result = DefWindowProcW(h,msg,wp,lp);
        chrome_size(h,r,top);
        return 1;
    }
    if (!frame || !menu_bar) return 0;
    POINT p = {(short)LOWORD(lp),(short)HIWORD(lp)};
    switch (msg) {
    case WM_NCHITTEST: {
        *result = DefWindowProcW(h,msg,wp,lp);
        if (*result != HTCLIENT) return 1;
        RECT r;
        GetClientRect(h,&r);
        ScreenToClient(h,&p);
        if (p.y < px(4) && !IsZoomed(h)) {
            *result = p.x < px(8) ? HTTOPLEFT : p.x >= r.right-px(8) ? HTTOPRIGHT : HTTOP;
            return 1;
        }
        int id = chrome_hit(p);
        *result = id == ChromeIcon ? HTSYSMENU : id == ChromeMinimize ? HTMINBUTTON : id == ChromeMaximize ? HTMAXBUTTON :
                  id == ChromeClose ? HTCLOSE : !id && p.y < px(36) ? HTCAPTION : HTCLIENT;
        return 1;
    }
    case WM_NCMOUSEMOVE: case WM_MOUSEMOVE: {
        if (msg == WM_NCMOUSEMOVE) ScreenToClient(h,&p);
        if (GetKeyState(VK_LBUTTON) >= 0 && chrome.down) {
            chrome_redraw(chrome.down);
            chrome.down = 0;
        }
        TRACKMOUSEEVENT track = {sizeof track,TME_LEAVE|(msg==WM_NCMOUSEMOVE ? TME_NONCLIENT : 0),h,0};
        TrackMouseEvent(&track);
        chrome_hover(chrome_hit(p));
        return msg == WM_MOUSEMOVE || chrome_button(wp);
    }
    case WM_NCMOUSELEAVE: case WM_MOUSELEAVE:
        // Crossing from a caption button into the client area reports a leave late.
        GetCursorPos(&p);
        HWND over = WindowFromPoint(p);
        ScreenToClient(h,&p);
        chrome_hover(over == h ? chrome_hit(p) : 0);
        return msg == WM_MOUSELEAVE;
    case WM_NCLBUTTONDOWN: case WM_NCLBUTTONDBLCLK:
        if (!chrome_button(wp)) return 0;
        chrome.down = chrome_button(wp);
        chrome_redraw(chrome.down);
        return 1;
    case WM_NCLBUTTONUP: {
        int id = chrome_button(wp), pressed = chrome.down;
        if (!id) return 0;
        chrome.down = 0;
        chrome_redraw(pressed);
        if (id != pressed) return 1;
        if (id == ChromeClose) PostMessageW(h,WM_CLOSE,0,0);
        else PostMessageW(h,WM_SYSCOMMAND,id == ChromeMinimize ? SC_MINIMIZE : IsZoomed(h) ? SC_RESTORE : SC_MAXIMIZE,0);
        return 1;
    }
    case WM_LBUTTONDOWN: {
        int id = chrome_hit(p);
        if (id) chrome_click(id);
        return 1;
    }
    case WM_SYSCOMMAND: {
        // Alt or F10 opens the menu, Alt with a letter one part of it.
        if ((wp&0xfff0) != SC_KEYMENU || lp == ' ') return 0;
        int index = lp ? chrome_mnemonic((WCHAR)lp) : -1;
        if (lp && index < 0) return 0;
        if (lp || !chrome.clicked) chrome_menu(index,1);
        return 1;
    }
    case WM_MENUSELECT:
        chrome.top = !lp || (chrome.open < ChromeMenus && (HMENU)lp == GetSubMenu(menu_bar,chrome.open));
        chrome.sub = HIWORD(wp) != 0xffff && (HIWORD(wp)&MF_POPUP);
        return 0;
    case WM_GETMINMAXINFO:
        ((MINMAXINFO*)lp)->ptMinTrackSize = (POINT){px(420),px(220)};
        return 1;
    }
    return 0;
}
