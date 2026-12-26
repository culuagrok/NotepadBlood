#pragma once

typedef struct { WCHAR *text; size_t len, capacity; } EditBuffer;
static int edit_append(EditBuffer *b, const WCHAR *src, size_t n) {
    if (n > INT_MAX-1-b->len) return 0;
    size_t need = b->len+n+1;
    if (need > b->capacity) {
        size_t grow = max(need,b->capacity*2+128);
        WCHAR *tmp = realloc(b->text,grow*sizeof(WCHAR));
        if (!tmp) return 0;
        b->text = tmp;
        b->capacity = grow;
    }
    wmemcpy(b->text+b->len,src,n);
    b->len += n;
    b->text[b->len] = 0;
    return 1;
}


// RichEdit owns one selection. Keep the additional ranges in document order,
// drawing only the extra selections and committing each edit in one undo unit.
static struct {
    HWND edit;
    CHARRANGE *range;
    int n, cap, active, updating, dragging;
    POINTL origin;
    WCHAR high;
} multi;
static int multi_count(void) { return multi.edit == editor && multi.n ? multi.n : 1; }

static void multi_clear(void) {
    if (multi.dragging) { multi.dragging = 0; ReleaseCapture(); }
    if (multi.edit) {
        InvalidateRect(multi.edit,NULL,FALSE);
        if (frame) InvalidateRect(frame,NULL,FALSE);
    }
    free(multi.range);
    memset(&multi,0,sizeof multi);
}
static int multi_add(CHARRANGE r, int toggle) {
    int i = 0, end = multi.n;
    while (i < end) {
        int middle = i+(end-i)/2;
        if (multi.range[middle].cpMin < r.cpMin) i=middle+1;
        else end=middle;
    }
    int j = (i && multi.range[i-1].cpMax > r.cpMin) ? i-1 : i;
    if (j < multi.n && (multi.range[j].cpMin <= r.cpMin || multi.range[j].cpMin < r.cpMax)) {
        if (toggle && multi.n > 1) {
            multi.n--;
            memmove(multi.range+j,multi.range+j+1,(multi.n-j)*sizeof r);
            multi.active = min(j,multi.n-1);
        }
        return 0;
    }
    if (multi.n == multi.cap) {
        if (multi.cap >= 65536) return 0;
        int cap = multi.cap ? multi.cap*2 : 16;
        CHARRANGE *tmp = realloc(multi.range,cap*sizeof r);
        if (!tmp) return 0;
        multi.range = tmp;
        multi.cap = cap;
    }
    memmove(multi.range+i+1,multi.range+i,(multi.n-i)*sizeof r);
    multi.range[i] = r;
    multi.active = i;
    multi.edit = editor;
    multi.n++;
    return 1;
}
static void multi_show(void) {
    if (!multi.n) return;
    multi.updating++;
    search_select(editor,multi.range[multi.active]);
    multi.updating--;
    InvalidateRect(editor,NULL,FALSE);
    if (frame) InvalidateRect(frame,NULL,FALSE);
    if (multi.n == 1 && !multi.dragging) multi_clear();
}

static LONG multi_offset(LONG line, LONG column) {
    LONG start = (LONG)SendMessageW(editor,EM_LINEINDEX,line,0);
    if (start < 0) return -1;
    LONG length = (LONG)SendMessageW(editor,EM_LINELENGTH,start,0);
    return start + min(length,column);
}
static void multi_command(int cmd) {
    CHARRANGE r;
    SendMessageW(editor,EM_EXGETSEL,0,(LPARAM)&r);
    if (cmd >= 113) {
        LONG line = (LONG)SendMessageW(editor,EM_EXLINEFROMCHAR,0,r.cpMin);
        LONG last = (LONG)SendMessageW(editor,EM_EXLINEFROMCHAR,0,max(r.cpMin,r.cpMax-1));
        LONG start = multi_offset(line,0);
        if (cmd == 114) {
            LONG end = multi_offset(last+1,0);
            multi_clear();
            search_select(editor,(CHARRANGE){start,end < 0 ? (LONG)search_length(editor) : end});
        } else if (cmd == 113) {
            multi_clear();
            for (LONG i = line; i <= last; ++i) {
                LONG a = multi_offset(i,0), b = multi_offset(i,LONG_MAX);
                if (!multi_add((CHARRANGE){max(a,r.cpMin),min(b,r.cpMax)},0)) break;
            }
        } else {
            LONG next = line + (cmd == 115 ? -1 : 1);
            if (next < 0 || next >= SendMessageW(editor,EM_GETLINECOUNT,0,0)) return;
            if (!multi.n) multi_add(r,0);
            multi_add((CHARRANGE){multi_offset(next,r.cpMin-start),multi_offset(next,r.cpMax-start)},0);
        }
        multi_show();
        return;
    }
    WCHAR *src = search_text(editor);
    if (!src) return;
    int empty = r.cpMin == r.cpMax;
    if (empty) {
        while (r.cpMin && (iswalnum(src[r.cpMin-1]) || src[r.cpMin-1]=='_')) --r.cpMin;
        while (iswalnum(src[r.cpMax]) || src[r.cpMax]=='_') ++r.cpMax;
        multi_clear();
    }
    if (r.cpMax > r.cpMin) {
        if (cmd == 112) multi_clear();
        if (!multi.n) multi_add(r,0);
        LONG len = r.cpMax-r.cpMin, n = (LONG)wcslen(src);
        if (cmd == 112 || !empty) {
            for (int pass=0; pass<2; pass++) {
                LONG i = pass ? 0 : r.cpMax, end = pass ? r.cpMin : n;
                while (i+len <= end && multi.n < 65536) {
                    int at = FindStringOrdinal(FIND_FROMSTART,src+i,end-i,src+r.cpMin,len,FALSE);
                    if (at < 0) break;
                    i += at;
                    if (multi_add((CHARRANGE){i,i+len},0) && cmd == 109) goto done;
                    i += len;
                }
            }
        }
    }
done:
    free(src);
    multi_show();
}

static void multi_paint(HWND h) {
    if (h != multi.edit || multi.n < 2) return;
    HDC dc = GetDC(h);
    RECT area;
    SendMessageW(h,EM_GETRECT,0,(LPARAM)&area);
    IntersectClipRect(dc,area.left,area.top,area.right,area.bottom);
    POINTL pos, end;
    LONG first = (LONG)SendMessageW(h,EM_GETFIRSTVISIBLELINE,0,0);
    LONG start = multi_offset(first,0);
    int height = GetSystemMetrics(SM_CYMENU);
    GUITHREADINFO info = {.cbSize=sizeof info};
    if (GetGUIThreadInfo(GetCurrentThreadId(),&info) && info.hwndCaret == h &&
        info.rcCaret.bottom > info.rcCaret.top) height = info.rcCaret.bottom-info.rcCaret.top;
    for (int i=0; i<multi.n; i++) {
        CHARRANGE r = multi.range[i];
        if (multi.active == i || r.cpMax < start) continue;
        LONG a = max(start,r.cpMin);
        do {
            SendMessageW(h,EM_POSFROMCHAR,(WPARAM)&pos,a);
            if (pos.y > area.bottom) goto done;
            LONG line = (LONG)SendMessageW(h,EM_EXLINEFROMCHAR,0,a);
            LONG next = multi_offset(line+1,0);
            if (next <= a || next > r.cpMax) {
                SendMessageW(h,EM_POSFROMCHAR,(WPARAM)&end,r.cpMax);
                InvertRect(dc,&(RECT){pos.x,pos.y,max(pos.x+2,end.x),pos.y+height});
                break;
            }
            InvertRect(dc,&(RECT){pos.x,pos.y,area.right,pos.y+height});
            a = next;
        } while (a < r.cpMax);
    }
done:
    ReleaseDC(h,dc);
}

static int multi_copy(void) {
    EditBuffer b = {0};
    WCHAR *src = search_text(editor);
    int ok = 0;
    if (!src) return 0;
    if (multi.range[multi.n-1].cpMax > (LONG)wcslen(src)) goto done;
    for (int i=0; i<multi.n; i++) {
        CHARRANGE r = multi.range[i];
        if (i && !edit_append(&b,L"\r\n",2)) goto done;
        for (LONG j=r.cpMin; j<r.cpMax; j++)
            if (!edit_append(&b,src[j]=='\r'?L"\r\n":src+j,src[j]=='\r'?2:1)) goto done;
    }
    if (b.len && OpenClipboard(editor)) {
        HGLOBAL block = GlobalAlloc(GMEM_MOVEABLE,(b.len+1)*sizeof(WCHAR));
        WCHAR *dst = block ? GlobalLock(block) : NULL;
        if (dst) {
            wmemcpy(dst,b.text,b.len+1);
            GlobalUnlock(block);
            if (EmptyClipboard() && SetClipboardData(CF_UNICODETEXT,block)) ok = 1;
        }
        if (!ok && block) GlobalFree(block);
        CloseClipboard();
    }
done:
    free(src);
    free(b.text);
    return ok;
}

static void multi_replace(const WCHAR *text, int direction, int paste) {
    WCHAR *src = NULL;
    EditBuffer b = {0};
    size_t length = wcslen(text);
    int lines = 1;
    if (paste) for (const WCHAR *s=text; *s; s++) lines += *s=='\r';
    // Read only the edited span plus surrogate-pair context for deletes.
    LONG n = (LONG)search_length(editor), begin = multi.range[0].cpMin;
    LONG last = multi.range[multi.n-1].cpMax;
    if (begin<0 || last>n || last<begin) goto fail;
    LONG base = max(0,begin-2), end = last+min(2,n-last);
    src = calloc((size_t)(end-base)+1,sizeof *src);
    TEXTRANGEW span = {{base,end},src};
    if (!src || (end>base && SendMessageW(editor,EM_GETTEXTRANGE,0,(LPARAM)&span)!=end-base)) goto fail;
    LONG from = begin;
    int used = 0;
    for (int i=0; i<multi.n; ++i) {
        CHARRANGE r = multi.range[i];
        if (r.cpMin == r.cpMax) {
            if (direction < 0 && r.cpMin) {
                --r.cpMin;
                if (IS_LOW_SURROGATE(src[r.cpMin-base]) && r.cpMin) --r.cpMin;
            } else if (direction > 0 && r.cpMax < n) {
                ++r.cpMax;
                if (IS_HIGH_SURROGATE(src[r.cpMax-1-base]) && r.cpMax<n) ++r.cpMax;
            }
        }
        if (!i) from = begin = r.cpMin;
        if (r.cpMin > from && !edit_append(&b,src+(from-base),r.cpMin-from)) goto fail;
        if (lines == multi.n) length = wcscspn(text,L"\r");
        if (!edit_append(&b,text,length)) goto fail;
        if (lines == multi.n && text[length]) text += length+1;
        if (b.len > (size_t)(INT_MAX-1-begin)) goto fail;
        LONG caret = begin+(LONG)b.len;
        if (!used || multi.range[used-1].cpMin != caret)
            multi.range[used++] = (CHARRANGE){caret,caret};
        if (i == multi.active) multi.active = used-1;
        from = max(from,r.cpMax);
    }
    if (n-(from-begin)+b.len > (size_t)SendMessageW(editor,EM_GETLIMITTEXT,0,0)) goto fail;
    multi.n = used;
    multi.updating++;
    SendMessageW(editor,WM_SETREDRAW,FALSE,0);
    SendMessageW(editor,EM_SETSEL,begin,from);
    SendMessageW(editor,EM_REPLACESEL,TRUE,(LPARAM)b.text);
    SendMessageW(editor,WM_SETREDRAW,TRUE,0);
    multi.updating--;
    multi_show();
    free(src);
    free(b.text);
    return;
fail:
    free(src);
    free(b.text);
    multi_clear();
    MessageBeep(MB_ICONWARNING);
}

static void multi_paste(void) {
    if (!OpenClipboard(editor)) return;
    HANDLE block = GetClipboardData(CF_UNICODETEXT);
    const WCHAR *src = block ? GlobalLock(block) : NULL;
    WCHAR *text = src && wmemchr(src,0,GlobalSize(block)/sizeof(WCHAR)) ? _wcsdup(src) : NULL;
    if (src) GlobalUnlock(block);
    CloseClipboard();
    if (!text) return;
    WCHAR *dst = text;
    for (WCHAR *s=text; *s; s++) {
        *dst++ = *s=='\n'?'\r':*s;
        if (*s=='\r' && s[1]=='\n') ++s;
    }
    *dst = 0;
    multi_replace(text,0,1);
    free(text);
}

static int multi_message(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (multi.updating) return 0;
    if (multi.edit == h && (msg == WM_NCDESTROY || (msg == WM_SHOWWINDOW && !wp))) multi_clear();
    if (h != editor) return 0;
    POINTL p = {(short)LOWORD(lp),(short)HIWORD(lp)};
    if (msg == WM_LBUTTONDOWN && GetKeyState(VK_MENU)<0) {
        SetFocus(h);
        if (wp & MK_SHIFT) {
            multi_clear();
            multi.origin = p;
            multi.dragging = 1;
            SetCapture(h);
        } else {
            CHARRANGE r;
            SendMessageW(h,EM_EXGETSEL,0,(LPARAM)&r);
            if (!multi.n) multi_add(r,0);
            LONG at = (LONG)SendMessageW(h,EM_CHARFROMPOS,0,(LPARAM)&p);
            if (at >= 0) multi_add((CHARRANGE){at,at},1);
            multi_show();
            return 1;
        }
    }
    if (multi.dragging && (msg == WM_LBUTTONDOWN || msg == WM_MOUSEMOVE || msg == WM_LBUTTONUP)) {
        LONG a = (LONG)SendMessageW(h,EM_CHARFROMPOS,0,(LPARAM)&multi.origin);
        LONG b = (LONG)SendMessageW(h,EM_CHARFROMPOS,0,(LPARAM)&p);
        LONG first = (LONG)SendMessageW(h,EM_EXLINEFROMCHAR,0,a);
        LONG last = (LONG)SendMessageW(h,EM_EXLINEFROMCHAR,0,b);
        a -= multi_offset(first,0);
        b -= multi_offset(last,0);
        multi.n = 0;
        for (LONG line=min(first,last); line<=max(first,last); line++)
            if (!multi_add((CHARRANGE){multi_offset(line,min(a,b)),multi_offset(line,max(a,b))},0)) break;
        if (first > last) multi.active = 0;
        if (msg == WM_LBUTTONUP) { multi.dragging = 0; ReleaseCapture(); }
        multi_show();
        return 1;
    }
    if (multi.dragging && msg == WM_CAPTURECHANGED) multi.dragging = 0;
    if (!multi.n) return 0;
    switch (msg) {
    case WM_CHAR:
        if (wp == 8) { multi_replace(L"",-1,0); return 1; }
        if (wp == 22) { multi_paste(); return 1; }
        if (wp == 3 || wp == 24) {
            if (multi_copy() && wp == 24) multi_replace(L"",0,0);
            return 1;
        }
        if (wp >= 32 || wp == '\r' || wp == '\t') {
            if (IS_HIGH_SURROGATE(wp)) { multi.high = (WCHAR)wp; return 1; }
            WCHAR pair[] = {multi.high,(WCHAR)wp,0};
            multi.high = 0;
            if (!IS_LOW_SURROGATE(wp) || pair[0]) multi_replace(pair+(!IS_LOW_SURROGATE(wp)),0,0);
            return 1;
        }
        break;
    case WM_COPY: case WM_CUT:
        if (multi_copy() && msg==WM_CUT) multi_replace(L"",0,0);
        return 1;
    case WM_PASTE: multi_paste(); return 1;
    case WM_CLEAR: multi_replace(L"",1,0); return 1;
    case WM_KEYDOWN:
        // TranslateMessage already queued the control character. Do not
        // also let RichEdit perform the shortcut on the primary range.
        if (GetKeyState(VK_CONTROL)<0 && (wp=='C' || wp=='X' || wp=='V')) return 1;
        if (wp == VK_DELETE) { multi_replace(L"",1,0); return 1; }
        if (wp == VK_ESCAPE) { multi_clear(); return 1; }
        if ((wp >= VK_PRIOR && wp <= VK_DOWN) || wp == VK_INSERT) multi_clear();
        break;
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: case WM_RBUTTONDOWN:
    case EM_UNDO: case EM_REDO: case WM_UNDO: case EM_SETSEL: case EM_EXSETSEL:
    case EM_REPLACESEL: case WM_SETTEXT: case WM_IME_STARTCOMPOSITION: case EM_STREAMIN:
        multi_clear();
    }
    return 0;
}
