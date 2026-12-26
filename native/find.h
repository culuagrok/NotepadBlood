#pragma once

// The Find and Replace panel, docked above the status bar. It keeps every
// match of the current query so it can count, highlight and step through them.
enum { FindRegex=900, FindScope=901, FindAll=902, FindPrevious=903, FindMore=904, FindStatus=905,
       FindLabel=906, FindReplaceLabel=907 };
static struct {
    CHARRANGE *hits;
    int n, cap, more, stale, replace, loading, note, bad;
    HWND edit, tips, hot;
    LONG origin;
    WCHAR text[96];
} find;

static HWND find_item(int id) { return search_window ? GetDlgItem(search_window,id) : NULL; }

// The text field of the panel that has the keyboard, if any.
static HWND find_focus(void) {
    HWND h = GetFocus();
    return h && search_window && (h == find_item(edt1) || h == find_item(edt2)) ? h : NULL;
}

static void find_collect(void) {
    find.n = find.more = find.stale = find.bad = 0;
    find.edit = editor;
    if (!search_window || !editor || !*search_query) return;
    Pattern p = {0};
    WCHAR *src = NULL;
    int ok = pattern_open(&p,search_query,search_regex,search_options) && (src=search_text(editor));
    if (ok) {
        CHARRANGE hit;
        ULONGLONG stop = GetTickCount64()+400;
        pattern_text(&p,src);
        while (pattern_next(&p,&hit)) {
            if (search_limited && (hit.cpMin<search_scope.cpMin || hit.cpMax>search_scope.cpMax)) continue;
            if (find.n >= 100000 || (!(find.n & 255) && GetTickCount64() > stop)) { find.more=1; break; }
            if (find.n == find.cap) {
                int cap = find.cap ? find.cap*2 : 64;
                CHARRANGE *grown = realloc(find.hits,cap*sizeof hit);
                if (!grown) { find.more=1; break; }
                find.hits = grown;
                find.cap = cap;
            }
            find.hits[find.n++] = hit;
        }
        ok = U_SUCCESS(p.status);
    }
    if (!ok) {
        find.bad = 1;
        find.n = 0;
        wcscpy_s(find.text,ARRAYSIZE(find.text),p.re ? L"Search timed out" : regex_available() ? L"Invalid regex" : L"Needs Windows ICU");
    }
    if (p.re) rx.close(p.re);
    free(src);
}

// The first match at or after a position.
static int find_at(LONG at) {
    int a = 0, b = find.n;
    while (a < b) {
        int middle = a+(b-a)/2;
        if (find.hits[middle].cpMin < at) a = middle+1;
        else b = middle;
    }
    return a;
}

static void find_show(void) {
    if (!search_window) return;
    WCHAR now[96] = L"";
    if (find.note || find.bad) wcscpy_s(now,ARRAYSIZE(now),find.text);
    else if (*search_query && editor) {
        CHARRANGE r;
        SendMessageW(editor,EM_EXGETSEL,0,(LPARAM)&r);
        int i = find_at(r.cpMin);
        const WCHAR *plus = find.more ? L"+" : L"";
        if (!find.n) wcscpy_s(now,ARRAYSIZE(now),L"No results");
        else if (i < find.n && find.hits[i].cpMin == r.cpMin && find.hits[i].cpMax == r.cpMax)
            swprintf(now,ARRAYSIZE(now),L"%d of %d%ls",i+1,find.n,plus);
        else swprintf(now,ARRAYSIZE(now),L"%d%ls match%ls",find.n,plus,find.n==1 ? L"" : L"es");
    }
    WCHAR old[96];
    GetDlgItemTextW(search_window,FindStatus,old,ARRAYSIZE(old));
    if (wcscmp(old,now)) SetDlgItemTextW(search_window,FindStatus,now);
}

static void find_update(void) {
    find_collect();
    find_show();
    if (editor) InvalidateRect(editor,NULL,FALSE);
}

static void find_changed(void) {
    if (!search_window) return;
    if (search_length(editor) < 200000) { find_update(); return; }
    // Large documents wait for a pause in typing.
    find.stale = 1;
    SetTimer(search_window,1,250,NULL);
}

static void find_tell(const WCHAR *message, const WCHAR *title, UINT type) {
    if (!search_window) { MessageBoxW(frame,message,title,type); return; }
    find_collect();
    wcsncpy_s(find.text,ARRAYSIZE(find.text),message,_TRUNCATE);
    find.note = 1;
    find_show();
    if (editor) InvalidateRect(editor,NULL,FALSE);
}

// Returns 0 when the list is incomplete and the caller has to search itself.
static int find_go(int down, int typing) {
    if (!search_window) return 0;
    if (find.stale || find.edit != editor) find_collect();
    if (find.more) return 0;
    if (!find.n) {
        if (!typing) MessageBeep(MB_ICONINFORMATION);
        find_show();
        return 1;
    }
    CHARRANGE r;
    SendMessageW(editor,EM_EXGETSEL,0,(LPARAM)&r);
    int i;
    if (typing) i = find_at(find.origin);
    else if (down) {
        i = find_at(r.cpMax);
        if (r.cpMin == r.cpMax && i < find.n && find.hits[i].cpMin == r.cpMin && find.hits[i].cpMax == r.cpMax) i++;
    } else {
        i = find_at(r.cpMin)-1;
        if (i < 0) i = find.n-1;
    }
    if (i >= find.n) i = 0;
    search_select(editor,find.hits[i]);
    search_last_edit = editor;
    search_last = find.hits[i];
    find_show();
    InvalidateRect(editor,NULL,FALSE);
    return 1;
}

static int find_active(HWND h) {
    return search_window && h == editor && find.edit == h && find.n && !find.stale;
}

// Recolor the page behind each visible match. The caller has just repainted
// the whole control, so the pixels hold plain text on the page color.
static void find_paint(HWND h, Colors c) {
    if (!find_active(h)) return;
    RECT area;
    GetClientRect(h,&area);
    int width = area.right, height = area.bottom;
    if (width <= 0 || height <= 0 || (int64_t)width*height > 16000000) return;
    LONG first = (LONG)SendMessageW(h,EM_LINEINDEX,SendMessageW(h,EM_GETFIRSTVISIBLELINE,0,0),0);
    CHARRANGE current;
    SendMessageW(h,EM_EXGETSEL,0,(LPARAM)&current);
    HDC dc = GetDC(h), mem = CreateCompatibleDC(dc);
    BITMAPINFO info = {.bmiHeader={sizeof(BITMAPINFOHEADER),width,-height,1,32,BI_RGB}};
    BYTE *bits = NULL;
    HBITMAP bitmap = CreateDIBSection(dc,&info,DIB_RGB_COLORS,(void**)&bits,NULL,0);
    if (mem && bitmap) {
        HGDIOBJ old = SelectObject(mem,bitmap);
        BOOL caret = GetFocus() == h && HideCaret(h);
        BitBlt(mem,0,0,width,height,dc,0,0,SRCCOPY);
        GdiFlush();
        COLORREF mark = bright(c.page) ? mix(HEX(ffc400),c.page,55) : mix(HEX(ffc400),c.page,32);
        int shift[] = {GetBValue(mark)-GetBValue(c.page),GetGValue(mark)-GetGValue(c.page),GetRValue(mark)-GetRValue(c.page)};
        int i = find_at(first);
        while (i > 0 && find.hits[i-1].cpMax > first) i--;
        for (; i < find.n; i++) {
            CHARRANGE r = find.hits[i];
            if (r.cpMin == current.cpMin && r.cpMax == current.cpMax && r.cpMax > r.cpMin) continue;
            LONG a = max(first,r.cpMin);
            POINTL pos, end;
            SendMessageW(h,EM_POSFROMCHAR,(WPARAM)&pos,a);
            if (pos.y >= height) break;
            do {
                LONG line = (LONG)SendMessageW(h,EM_EXLINEFROMCHAR,0,a);
                LONG next = (LONG)SendMessageW(h,EM_LINEINDEX,line+1,0);
                int last = next <= a, bottom;
                SendMessageW(h,EM_POSFROMCHAR,(WPARAM)&pos,a);
                if (!last) {
                    SendMessageW(h,EM_POSFROMCHAR,(WPARAM)&end,next);
                    bottom = end.y;
                } else {
                    // The last line has no neighbor below to measure against.
                    LONG above = line ? (LONG)SendMessageW(h,EM_LINEINDEX,line-1,0) : -1;
                    if (above >= 0) {
                        SendMessageW(h,EM_POSFROMCHAR,(WPARAM)&end,above);
                        bottom = pos.y+pos.y-end.y;
                    } else bottom = pos.y+MulDiv(px(20),zoom,100);
                }
                int right = width;
                if (last || next > r.cpMax) {
                    SendMessageW(h,EM_POSFROMCHAR,(WPARAM)&end,r.cpMax);
                    right = max(end.x,pos.x+2);
                }
                for (int y=max(0,(int)pos.y); y<min(height,bottom); y++) {
                    BYTE *p = bits+((size_t)y*width+max(0,(int)pos.x))*4;
                    for (int x=max(0,(int)pos.x); x<min(width,right); x++, p+=4)
                        for (int k=0; k<3; k++) p[k] = (BYTE)max(0,min(255,p[k]+shift[k]));
                }
                if (last) break;
                a = next;
            } while (a < r.cpMax);
        }
        BitBlt(dc,0,0,width,height,mem,0,0,SRCCOPY);
        if (caret) ShowCaret(h);
        SelectObject(mem,old);
    }
    if (bitmap) DeleteObject(bitmap);
    if (mem) DeleteDC(mem);
    ReleaseDC(h,dc);
}

// Four rows at most: a sticky note is too narrow for the one-line form.
static int find_wide(int width) { return width >= px(780); }
static int find_height(int width) {
    if (!search_window) return 0;
    return ((find_wide(width) ? 1 : 2) + find.replace)*px(36) + px(8);
}

static void find_move(int id, int x, int row, int w) {
    int field = id == edt1 || id == edt2, label = id >= FindStatus;
    int top = px(6)+row*px(36), h = px(28);
    if (field) {
        // The panel draws the frame around a borderless edit control.
        HDC dc = GetDC(search_window);
        HGDIOBJ old = SelectObject(dc,look_font());
        TEXTMETRICW m;
        GetTextMetricsW(dc,&m);
        SelectObject(dc,old);
        ReleaseDC(search_window,dc);
        top += (h-m.tmHeight)/2;
        h = m.tmHeight;
        x += px(8);
        w -= px(16);
    }
    HWND item = find_item(id);
    SetWindowPos(item,NULL,x,top,max(0,w),h,SWP_NOZORDER|SWP_NOACTIVATE|(label ? SWP_NOCOPYBITS : 0));
}

static void find_layout(int width) {
    static const int second[] = {FindReplaceLabel,edt2,psh1,psh2};
    int wide = find_wide(width), gap = px(6), x = px(10), toggles[] = {FindRegex,chx2,chx1,FindScope};
    for (int i=0; i<4; i++) ShowWindow(find_item(second[i]),find.replace ? SW_SHOWNA : SW_HIDE);
    ShowWindow(find_item(FindLabel),wide ? SW_SHOWNA : SW_HIDE);
    if (!wide) ShowWindow(find_item(FindReplaceLabel),SW_HIDE);
    int row = !wide;
    for (int i=0; i<4; i++, x+=px(34)) find_move(toggles[i],x,row,px(30));
    int right = width-px(10);
#define PLACE(id,w) (right -= px(w), find_move(id,right,row,px(w)), right -= gap)
    if (wide) {
        PLACE(IDCANCEL,30); PLACE(FindMore,30); PLACE(FindAll,72); PLACE(FindPrevious,78); PLACE(IDOK,56);
        int buttons = right+gap;
        PLACE(FindStatus,120);
        find_move(FindLabel,x+gap,0,px(56));
        x += gap+px(60);
        find_move(edt1,x,0,right-x);
        row = 1;
        find_move(FindReplaceLabel,x-px(60),1,px(56));
        find_move(edt2,x,1,buttons-gap-x);
        find_move(psh1,buttons,1,px(76));
        find_move(psh2,buttons+px(82),1,px(92));
    } else {
        PLACE(FindMore,30); PLACE(FindAll,40); PLACE(FindPrevious,48); PLACE(IDOK,48);
        row = 0;
        right = width-px(10);
        PLACE(IDCANCEL,30); PLACE(FindStatus,96);
        find_move(edt1,px(10),0,right-px(10));
        row = 2;
        right = width-px(10);
        PLACE(psh2,48); PLACE(psh1,68);
        find_move(edt2,px(10),2,right-px(10));
    }
#undef PLACE
    SetDlgItemTextW(search_window,FindPrevious,wide ? L"Find Prev" : L"Prev");
    SetDlgItemTextW(search_window,FindAll,wide ? L"Find All" : L"All");
    SetDlgItemTextW(search_window,psh2,wide ? L"Replace All" : L"All");
    InvalidateRect(search_window,NULL,TRUE);
}

static LRESULT CALLBACK find_child(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR data) {
    (void)data;
    if (msg == WM_NCDESTROY) RemoveWindowSubclass(h,find_child,id);
    if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS) InvalidateRect(GetParent(h),NULL,FALSE);
    if (msg == WM_MOUSEMOVE && find.hot != h) {
        HWND old = find.hot;
        TRACKMOUSEEVENT track = {sizeof track,TME_LEAVE,h,0};
        find.hot = h;
        TrackMouseEvent(&track);
        if (old) InvalidateRect(old,NULL,FALSE);
        InvalidateRect(h,NULL,FALSE);
    }
    if (msg == WM_MOUSELEAVE && find.hot == h) {
        find.hot = NULL;
        InvalidateRect(h,NULL,FALSE);
    }
    return DefSubclassProc(h,msg,wp,lp);
}

static void find_add(HWND h, const WCHAR *cls, const WCHAR *label, int id, DWORD style, WCHAR *tip) {
    HWND item = CreateWindowExW(0,cls,label,WS_CHILD|WS_VISIBLE|style,0,0,0,0,h,(HMENU)(INT_PTR)id,GetModuleHandleW(NULL),NULL);
    SendMessageW(item,WM_SETFONT,(WPARAM)look_font(),FALSE);
    if (style & WS_TABSTOP) SetWindowSubclass(item,find_child,1,0);
    if (tip && find.tips) {
        TTTOOLINFOW info = {.cbSize=TTTOOLINFOW_V1_SIZE,.uFlags=TTF_IDISHWND|TTF_SUBCLASS,.hwnd=h,.uId=(UINT_PTR)item,.lpszText=tip};
        SendMessageW(find.tips,TTM_ADDTOOLW,0,(LPARAM)&info);
    }
}

static void find_create(HWND h) {
    find.tips = CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,NULL,WS_POPUP|TTS_NOPREFIX,0,0,0,0,h,NULL,GetModuleHandleW(NULL),NULL);
    if (find.tips) look_control(find.tips);
    const DWORD button = WS_TABSTOP|BS_OWNERDRAW, field = WS_TABSTOP|ES_AUTOHSCROLL;
    // The first controls are the first Tab stops.
    find_add(h,L"STATIC",L"Find:",FindLabel,SS_RIGHT|SS_CENTERIMAGE,NULL);
    find_add(h,L"EDIT",search_query,edt1,field,NULL);
    find_add(h,L"STATIC",L"Replace:",FindReplaceLabel,SS_RIGHT|SS_CENTERIMAGE,NULL);
    find_add(h,L"EDIT",search_replacement,edt2,field,NULL);
    find_add(h,L"BUTTON",L".*",FindRegex,button,L"Regular expression (Alt+R)\nUse $1 or \\1 for groups when replacing");
    find_add(h,L"BUTTON",L"Aa",chx2,button,L"Match case (Alt+C)");
    find_add(h,L"BUTTON",L"\" \"",chx1,button,L"Whole word (Alt+W)");
    find_add(h,L"BUTTON",L"[ ]",FindScope,button,L"In selection");
    find_add(h,L"STATIC",L"",FindStatus,SS_CENTER|SS_CENTERIMAGE,NULL);
    find_add(h,L"BUTTON",L"Find",IDOK,button,L"Find next (Enter or F3)");
    find_add(h,L"BUTTON",L"Find Prev",FindPrevious,button,L"Find previous (Shift+Enter or Shift+F3)");
    find_add(h,L"BUTTON",L"Find All",FindAll,button,L"Select every match (Alt+Enter)");
    find_add(h,L"BUTTON",L"\x21C5",FindMore,button,L"Show or hide Replace");
    find_add(h,L"BUTTON",L"\x00D7",IDCANCEL,button,L"Close (Esc)");
    find_add(h,L"BUTTON",L"Replace",psh1,button,L"Replace this match and find the next");
    find_add(h,L"BUTTON",L"Replace All",psh2,button,L"Replace every match, as one undo");
    if (find.tips) SendMessageW(find.tips,TTM_SETMAXTIPWIDTH,0,px(360));
    SendDlgItemMessageW(h,edt1,EM_SETLIMITTEXT,ARRAYSIZE(search_query)-1,0);
    SendDlgItemMessageW(h,edt2,EM_SETLIMITTEXT,ARRAYSIZE(search_replacement)-1,0);
}

static int find_on(int id) {
    return id == FindRegex ? search_regex : id == FindScope ? search_limited :
           id == chx2 ? !!(search_options&FR_MATCHCASE) : id == chx1 ? !!(search_options&FR_WHOLEWORD) :
           id == FindMore ? find.replace : 0;
}

static void find_command(int id, int notice) {
    if (find.loading) return;
    if (id == edt1 && notice == EN_CHANGE) {
        GetDlgItemTextW(search_window,edt1,search_query,ARRAYSIZE(search_query));
        search_last_edit = NULL;
        find.note = 0;
        find_update();
        if (*search_query && !find.bad) find_go(1,1);
        return;
    }
    if (id == edt2 && notice == EN_CHANGE) {
        GetDlgItemTextW(search_window,edt2,search_replacement,ARRAYSIZE(search_replacement));
        return;
    }
    if (id == edt1 || id == edt2 || (notice > 1 && notice != BN_DOUBLECLICKED) || !editor) return;
    if (id == IDCANCEL) { SendMessageW(search_window,WM_CLOSE,0,0); return; }
    find.note = 0;
    switch (id) {
    case FindRegex: search_regex = !search_regex; break;
    case chx1: search_options ^= FR_WHOLEWORD; break;
    case chx2: search_options ^= FR_MATCHCASE; break;
    case FindScope: {
        CHARRANGE r;
        SendMessageW(editor,EM_EXGETSEL,0,(LPARAM)&r);
        int ours = search_last_edit == editor && r.cpMin == search_last.cpMin && r.cpMax == search_last.cpMax;
        if (search_limited) search_limited = 0;
        else if (r.cpMax > r.cpMin && !ours) {
            search_scope = r;
            search_origin = editor;
            search_limited = 1;
        } else if (search_origin == editor && search_scope.cpMax > search_scope.cpMin) search_limited = 1;
        else { find_tell(L"Select text first",L"Find",MB_ICONINFORMATION); return; }
        if (search_limited) find.origin = search_scope.cpMin;
        break;
    }
    case FindMore:
        find.replace = !find.replace;
        layout();
        SetFocus(find_item(find.replace ? edt2 : edt1));
        return;
    case IDOK: case FindPrevious: case psh1:
        if (*search_query) search_next(id != FindPrevious,id == psh1);
        if (id == psh1 && !find.note) find_update();
        return;
    case FindAll:
        if (*search_query) search_pattern(1,3);
        return;
    case psh2:
        if (!*search_query) return;
        if (search_regex || search_limited) search_pattern(1,2);
        else search_replace_all();
        return;
    default: return;
    }
    search_last_edit = NULL;
    InvalidateRect(find_item(id),NULL,FALSE);
    find_update();
}

static LRESULT CALLBACK find_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    Colors c = colors();
    switch (msg) {
    case WM_CREATE: find_create(h); return 0;
    case WM_SIZE: if (h == search_window) find_layout(LOWORD(lp)); return 0;
    case WM_COMMAND: find_command(LOWORD(wp),HIWORD(wp)); return 0;
    case WM_TIMER: KillTimer(h,1); find_update(); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h,&ps);
        RECT r;
        GetClientRect(h,&r);
        look_fill(dc,r,c.strip);
        r.bottom = r.top+1;
        look_fill(dc,r,mix(c.ink,c.strip,20));
        for (int id=edt1; id<=edt2; id++) {
            HWND field = GetDlgItem(h,id);
            if (id == edt2 && !find.replace) continue;
            GetWindowRect(field,&r);
            MapWindowPoints(NULL,h,(POINT*)&r,2);
            int middle = (r.top+r.bottom)/2;
            r = (RECT){r.left-px(8),middle-px(14),r.right+px(8),middle+px(14)};
            look_box(dc,r,c.page,GetFocus()==field ? c.accent : mix(c.ink,c.strip,28));
        }
        EndPaint(h,&ps);
        return 0;
    }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT *d = (DRAWITEMSTRUCT*)lp;
        WCHAR label[32];
        GetWindowTextW(d->hwndItem,label,ARRAYSIZE(label));
        int state = (d->itemState&ODS_SELECTED ? LookPressed : 0) | (d->itemState&ODS_FOCUS ? LookFocus : 0) |
                    (find.hot == d->hwndItem ? LookHot : 0) | (find_on(d->CtlID) ? LookOn : 0);
        HGDIOBJ old = SelectObject(d->hDC,look_font());
        look_button(d->hDC,d->rcItem,label,state,DT_NOPREFIX);
        SelectObject(d->hDC,old);
        return TRUE;
    }
    case WM_CTLCOLOREDIT: return look_brush((HDC)wp,c.ink,c.page);
    case WM_CTLCOLORSTATIC: {
        COLORREF ink = mix(c.ink,c.strip,68);
        if (GetDlgCtrlID((HWND)lp) == FindStatus && !find.note && *search_query && (find.bad || !find.n))
            ink = look_dark() ? HEX(ff9a8f) : HEX(b3261e);
        return look_brush((HDC)wp,ink,c.strip);
    }
    case WM_DESTROY: {
        HWND focus = GetFocus();
        int ours = focus && IsChild(h,focus);
        search_window = search_origin = NULL;
        search_limited = 0;
        free(find.hits);
        int replace = find.replace;
        memset(&find,0,sizeof find);
        find.replace = replace;
        layout();
        if (editor) {
            InvalidateRect(editor,NULL,FALSE);
            if (ours) SetFocus(editor);
        }
        return 0;
    }
    }
    return DefWindowProcW(h,msg,wp,lp);
}

static void search_open(int replace) {
    CHARRANGE r;
    SendMessageW(editor,EM_EXGETSEL,0,(LPARAM)&r);
    if (r.cpMax > r.cpMin && r.cpMax-r.cpMin < (LONG)ARRAYSIZE(search_query)) {
        WCHAR selected[ARRAYSIZE(search_query)];
        GETTEXTEX request = {sizeof selected,GT_SELECTION,1200,NULL,NULL};
        SendMessageW(editor,EM_GETTEXTEX,(WPARAM)&request,(LPARAM)selected);
        if (!wcspbrk(selected,L"\r\n") && !(search_window && search_regex)) lstrcpyW(search_query,selected);
    }
    find.replace = replace;
    find.origin = r.cpMin;
    find.note = 0;
    if (!search_window) {
        search_scope = r;
        search_origin = editor;
        search_limited = 0;
        WNDCLASSW cls = {.lpfnWndProc=find_proc,.hInstance=GetModuleHandleW(NULL),.lpszClassName=L"NotepadBlood.Find",
                         .hCursor=LoadCursorW(NULL,IDC_ARROW)};
        RegisterClassW(&cls);
        find.loading = 1;
        search_window = CreateWindowExW(WS_EX_CONTROLPARENT,cls.lpszClassName,L"Find and Replace",
            WS_CHILD|WS_CLIPCHILDREN,0,0,0,0,frame,NULL,cls.hInstance,NULL);
        find.loading = 0;
        if (!search_window) {
            MessageBoxW(frame,L"Unable to open the search panel.",L"Find",MB_ICONERROR);
            return;
        }
    } else {
        find.loading = 1;
        SetDlgItemTextW(search_window,edt1,search_query);
        find.loading = 0;
    }
    layout();
    ShowWindow(search_window,SW_SHOWNA);
    InvalidateRect(search_window,NULL,TRUE);
    find_update();
    SetFocus(find_item(edt1));
    SendDlgItemMessageW(search_window,edt1,EM_SETSEL,0,-1);
    SendMessageW(editor,EM_SCROLLCARET,0,0);
}

// Keys while the panel has the keyboard. Anything else stays an app shortcut.
static int search_translate(MSG *msg) {
    if (!search_window || (msg->hwnd != search_window && !IsChild(search_window,msg->hwnd))) return 0;
    int key = (int)msg->wParam, id = 0;
    if (msg->message == WM_SYSKEYDOWN)
        id = key==VK_RETURN ? FindAll : key=='R' ? FindRegex : key=='C' ? chx2 : key=='W' ? chx1 : 0;
    else if (msg->message == WM_KEYDOWN && GetKeyState(VK_CONTROL) >= 0) {
        int shift = GetKeyState(VK_SHIFT) < 0;
        if (key == VK_ESCAPE) id = IDCANCEL;
        else if (key == VK_RETURN) {
            if (!find_focus()) { SendMessageW(msg->hwnd,BM_CLICK,0,0); return 1; }
            id = msg->hwnd == find_item(edt2) ? psh1 : shift ? FindPrevious : IDOK;
        } else if (key == VK_TAB) {
            HWND next = GetNextDlgTabItem(search_window,msg->hwnd,shift);
            SetFocus(next);
            if (find_focus()) SendMessageW(next,EM_SETSEL,0,-1);
            return 1;
        }
    }
    if (!id) return 0;
    SendMessageW(search_window,WM_COMMAND,id,0);
    return 1;
}
