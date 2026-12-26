#pragma once
#include <commdlg.h>
#include <dlgs.h>
#include <commctrl.h>
#include <richedit.h>
#include <wchar.h>
#include <stdlib.h>
#include <stdint.h>
#include "look.h"

// RichEdit character positions are UTF-16 offsets with one CR per hard break.
// Do not use WM_GETTEXT (CRLF) or display line numbers (word wrapping).
static LRESULT search_length(HWND edit) {
    GETTEXTLENGTHEX size = {GTL_NUMCHARS | GTL_PRECISE, 1200};
    return SendMessageW(edit, EM_GETTEXTLENGTHEX, (WPARAM)&size, 0);
}

static WCHAR *search_text(HWND edit) {
    LRESULT len = search_length(edit);
    if (len < 0 || len >= (LRESULT)(MAXDWORD / sizeof(WCHAR))) return NULL;
    GETTEXTEX request = {(DWORD)((len+1)*sizeof(WCHAR)), GT_DEFAULT, 1200, NULL, NULL};
    WCHAR *s = calloc(len+1, sizeof(WCHAR));
    if (s && SendMessageW(edit, EM_GETTEXTEX, (WPARAM)&request, (LPARAM)s) != len) {
        free(s);
        return NULL;
    }
    return s;
}

static void search_select(HWND edit, CHARRANGE range) {
    SendMessageW(edit, EM_EXSETSEL, 0, (LPARAM)&range);
    SendMessageW(edit, EM_SCROLLCARET, 0, 0);
}

static HWND search_window;
static void layout(void);
static WCHAR search_query[1024], search_replacement[1024];
static DWORD search_options = FR_DOWN;

#include "regex.h"
#include "multi.h"

static const WCHAR *search_path(int tab);
static int search_regex, search_limited, search_replacing, search_wrap = 1;
static HWND search_origin;
static CHARRANGE search_scope;
static void search_pattern(int down, int op);
static void search_next(int down, int replace);
static void search_replace_all(void);
static CHARRANGE search_last = {-1,-1};
static HWND search_last_edit;

#include "find.h"

// Typing over a limited search invalidates its range, so drop the limit.
static void search_changed(HWND edit) {
    if (!search_replacing && edit==search_origin) {
        search_origin=NULL;
        if (search_limited) {
            search_limited=0;
            if (search_window) InvalidateRect(find_item(FindScope),NULL,FALSE);
        }
    }
    if (!search_replacing && edit==editor) find_changed();
}

static const WCHAR *pattern_error(Pattern *p) {
    if (!regex_available()) return L"Windows ICU is unavailable.";
    if (!p->re) return L"Invalid regular expression.";
    if (p->status == U_INDEX_OUTOFBOUNDS_ERROR) return L"Unknown replacement group.";
    if (U_FAILURE(p->status)) return L"Search failed or exceeded the regex time limit.";
    return L"Insufficient space for replacements.";
}

// op 0: navigate, 1: replace the selected match, 2: replace all, 3: select all matches.
static void search_pattern(int down, int op) {
    if (search_limited && search_origin!=editor) search_limited=0;
    Pattern pattern = {0};
    WCHAR *src = search_text(editor);
    EditBuffer out = {0};
    CHARRANGE r, hit, wrap = {-1,-1}, next = {-1,-1};
    SendMessageW(editor,EM_EXGETSEL,0,(LPARAM)&r);
    int previous = search_last_edit == editor && search_last.cpMin == r.cpMin && search_last.cpMax == r.cpMax;
    LONG from = 0, n = 0;
    if (!src || !pattern_open(&pattern,search_query,search_regex,search_options)) goto error;
    pattern_text(&pattern,src);
    if (op==3) multi_clear();
    while (pattern_next(&pattern,&hit)) {
        if (search_limited && (hit.cpMin<search_scope.cpMin || hit.cpMax>search_scope.cpMax)) continue;
        if (op==3) {
            if (!multi_add(hit,0)) goto error;
            continue;
        }
        int same = hit.cpMin == r.cpMin && hit.cpMax == r.cpMax && (previous || r.cpMax > r.cpMin);
        if (op == 2 || (op == 1 && same)) {
            if (op==2 && !edit_append(&out,src+from,hit.cpMin-from)) goto error;
            if (!pattern_expand(&pattern,&out,src,search_replacement)) goto error;
            from = hit.cpMax;
            ++n;
            if (op == 1) break;
            continue;
        }
        if (!down || wrap.cpMin < 0) wrap = hit;
        if (!same && (down ? hit.cpMin>=r.cpMax : hit.cpMax<=r.cpMin)) {
            next = hit;
            if (down && !op) break;
        }
    }
    if (U_FAILURE(pattern.status)) goto error;
    if (op==3) {
        if (!multi.n) MessageBeep(MB_ICONINFORMATION);
        else {
            multi.active=0;
            multi_show();
            if (search_window) PostMessageW(search_window,WM_CLOSE,0,0);
            SetFocus(editor);
        }
        goto done;
    }
    if (n) {
        if (op == 2 && !edit_append(&out,src+from,wcslen(src+from))) goto error;
        size_t kept = op==2 ? 0 : wcslen(src)-(r.cpMax-r.cpMin);
        if (out.len+kept > (size_t)SendMessageW(editor,EM_GETLIMITTEXT,0,0)) goto error;
        if (op == 2) SendMessageW(editor,EM_SETSEL,0,-1);
        for (size_t i=0; i<out.len; ++i) if (out.text[i]=='\n') out.text[i]='\r';
        LONG old_length=(LONG)search_length(editor);
        search_replacing=1;
        SendMessageW(editor,EM_REPLACESEL,TRUE,(LPARAM)(out.text?out.text:L""));
        search_replacing=0;
        if (search_limited) search_scope.cpMax+=(LONG)search_length(editor)-old_length;
        else search_origin=NULL;
        search_last_edit = NULL;
        if (op == 1 && r.cpMin == r.cpMax) {
            SendMessageW(editor,EM_EXGETSEL,0,(LPARAM)&search_last);
            search_last_edit = editor;
        }
    } else if (op != 2) {
        if (next.cpMin < 0 && search_wrap) next = wrap;
        if (next.cpMin >= 0) {
            search_select(editor,next);
            search_last_edit = editor;
            search_last = next;
        } else MessageBeep(MB_ICONINFORMATION);
    }
    if (op==2) {
        WCHAR info[64];
        swprintf(info,ARRAYSIZE(info),L"%ld replaced",n);
        find_tell(info,L"Replace All",MB_ICONINFORMATION);
    }
    goto done;
error:
    if (op==3) multi_clear();
    find_tell(pattern_error(&pattern),L"Regular expression",MB_ICONWARNING);
    n = 0;
done:
    if (pattern.re) rx.close(pattern.re);
    free(src);
    free(out.text);
    if (op==1 && n) search_pattern(down,0);
}

static int search_range(LONG start, LONG end, int down, CHARRANGE *result) {
    FINDTEXTEXW find = {{start,end}, search_query, {0,0}};
    DWORD flags = (search_options & (FR_MATCHCASE | FR_WHOLEWORD)) | (down ? FR_DOWN : 0);
    if (SendMessageW(editor, EM_FINDTEXTEXW, flags, (LPARAM)&find) < 0 ||
        find.chrgText.cpMax <= find.chrgText.cpMin) return 0;
    *result = find.chrgText;
    return 1;
}

static void search_next(int down, int replace) {
    if (!*search_query) { search_open(0); return; }
    if (!replace && find_go(down,0)) return;
    if (search_regex || search_limited) { search_pattern(down,replace ? 1 : 0); return; }
    CHARRANGE r, hit;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&r);
    if (replace && r.cpMax > r.cpMin && search_range(r.cpMin, r.cpMax, 1, &hit)
        && hit.cpMin == r.cpMin && hit.cpMax == r.cpMax) {
        SendMessageW(editor, EM_REPLACESEL, TRUE, (LPARAM)search_replacement);
        SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&r);
    }
    if (search_range(down ? r.cpMax : r.cpMin, down ? -1 : 0, down, &hit)
        || (search_wrap && search_range(down ? 0 : (LONG)search_length(editor), down ? -1 : 0, down, &hit)))
        search_select(editor, hit);
    else MessageBeep(MB_ICONINFORMATION);
}

// Build one replacement so Ctrl+Z restores the entire document in one step.
static void search_replace_all(void) {
    WCHAR *src = search_text(editor), *out = NULL;
    CHARRANGE hit;
    int n = 0;
    if (!src) goto failed;
    size_t length = wcslen(src), repl = wcslen(search_replacement);
    LONG from = 0;
    while (search_range(from, -1, 1, &hit)) {
        length = length - (hit.cpMax-hit.cpMin) + repl;
        from = hit.cpMax;
        n++;
    }
    if (n) {
        if (length > (size_t)SendMessageW(editor, EM_GETLIMITTEXT, 0, 0)) goto failed;
        out = calloc(length+1, sizeof(WCHAR));
        if (!out) goto failed;
        from = 0;
        WCHAR *next = out;
        while (search_range(from, -1, 1, &hit)) {
            size_t copy = hit.cpMin-from;
            wmemcpy(next, src+from, copy);
            wmemcpy(next+copy, search_replacement, repl);
            next += copy + repl;
            from = hit.cpMax;
        }
        wmemcpy(next, src+from, wcslen(src+from)+1);
        SendMessageW(editor, EM_SETSEL, 0, -1);
        SendMessageW(editor, EM_REPLACESEL, TRUE, (LPARAM)out);
        free(out);
    }
    free(src);
    WCHAR info[64];
    swprintf(info, ARRAYSIZE(info), L"%d replaced", n);
    find_tell(info, L"Replace All", MB_ICONINFORMATION);
    return;
failed:
    free(src);
    find_tell(L"Insufficient space for replacements.", L"Replace All", MB_ICONERROR);
}

// Modal picker shared by Go to Line, Quick Open, commands, headings and matches.
typedef struct {
    int command;
    HWND edit;
    CHARRANGE range;
    WCHAR *path;
} SearchChoice;

typedef struct {
    int mode, used;
    HWND input, list, folder;
    Pattern pattern;
    struct SearchDir *dir;
    size_t prefix;
    WCHAR filter[1024];
    SearchChoice choices[500], chosen;
} SearchPicker;

// Commands chosen last, most recent first. windows.c saves them.
static int search_recent[3], search_recent_changed;
static HWND search_palette;

static void search_add(SearchPicker *p, WCHAR *title, int cmd, HWND edit, LONG begin, LONG end) {
    if (p->used >= (int)ARRAYSIZE(p->choices)) return;
    if (p->mode != 108 && p->mode != 111 && *p->filter) {
        // Palette entries hold tabs between the name, its keys and its menu.
        WCHAR plain[768];
        wcsncpy_s(plain,ARRAYSIZE(plain),title,_TRUNCATE);
        for (WCHAR *s=plain; *s; s++) if (*s=='\t') *s=' ';
        if (FindStringOrdinal(FIND_FROMSTART, plain, -1, p->filter, -1, TRUE) < 0) return;
    }
    if (SendMessageW(p->list, LB_ADDSTRING, 0, (LPARAM)title) >= 0)
        p->choices[p->used++] = (SearchChoice){cmd,edit,{begin,end},NULL};
}

// Incremental depth-first scan. A dialog timer yields between batches so
// typing another query or closing the picker cancels outstanding work.
typedef struct SearchDir {
    struct SearchDir *parent;
    HANDLE handle;
    WCHAR path[1024];
    int depth;
} SearchDir;
static void search_push(SearchPicker *p, const WCHAR *folder) {
    if ((p->dir && p->dir->depth>=32) || wcslen(folder)>=1021) return;
    SearchDir *dir = calloc(1,sizeof *dir);
    if (!dir) return;
    wcscpy_s(dir->path,ARRAYSIZE(dir->path),folder);
    dir->handle = INVALID_HANDLE_VALUE;
    dir->parent = p->dir;
    dir->depth = p->dir ? p->dir->depth+1 : 1;
    p->dir = dir;
}

static void search_pop(SearchPicker *p) {
    SearchDir *dir = p->dir;
    p->dir = dir->parent;
    if (dir->handle != INVALID_HANDLE_VALUE) FindClose(dir->handle);
    free(dir);
}

static void search_reset(SearchPicker *p) {
    while (p->dir) search_pop(p);
    if (p->pattern.re) rx.close(p->pattern.re);
    p->pattern = (Pattern){0};
    for (int i=0; i<p->used; i++) free(p->choices[i].path);
    p->used = 0;
}

static WCHAR *search_read(const WCHAR *path) {
    HANDLE file = CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                              NULL,OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN,NULL);
    if (file == INVALID_HANDLE_VALUE) return NULL;
    LARGE_INTEGER size;
    DWORD n = 0;
    BYTE *data = NULL;
    WCHAR *text = NULL;
    if (!GetFileSizeEx(file,&size) || size.QuadPart < 1 || size.QuadPart > 4194304) goto done;
    data = malloc(size.LowPart);
    if (!data || !ReadFile(file,data,size.LowPart,&n,NULL) || n != size.LowPart) goto done;
    text = calloc(n+1,sizeof(WCHAR));
    if (!text) goto done;
    int len;
    if (!(n%2) && ((data[0]==255 && data[1]==254) || (data[0]==254 && data[1]==255))) {
        len = n/2-1;
        for (int i=0; i<len; i++) {
            BYTE *s=data+2+i*2;
            text[i]=data[0]==255 ? s[0]+256*s[1] : s[1]+256*s[0];
        }
    } else {
        int skip = n>=3 && !memcmp(data,"\xef\xbb\xbf",3) ? 3 : 0;
        len = MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,(char *)data+skip,n-skip,text,n);
    }
    if (!len || wmemchr(text,0,len)) { free(text); text=NULL; goto done; }
    WCHAR *dst = text;
    for (WCHAR *s=text; *s; s++) {
        *dst++ = *s=='\r'?'\n':*s;
        if (*s=='\r' && s[1]=='\n') ++s;
    }
    *dst=0;
done:
    free(data);
    CloseHandle(file);
    return text;
}

static void search_matches(SearchPicker *p, WCHAR *src, const WCHAR *label, const WCHAR *path, HWND edit, int cmd) {
    if (!src) return;
    pattern_text(&p->pattern,src);
    CHARRANGE hit;
    int line = 1;
    WCHAR title[768], *start = src, *scan = src;
    while (p->used<(int)ARRAYSIZE(p->choices) && pattern_next(&p->pattern,&hit)) {
        WCHAR *at = src+hit.cpMin;
        while (scan<at) if (*scan++=='\n') { line++; start=scan; }
        WCHAR *snippet = at-start>35 ? at-35 : start;
        int length = 0;
        while (length<500 && snippet[length] && snippet[length]!='\n') ++length;
        swprintf(title,ARRAYSIZE(title),L"%.180ls  (%d)    %.*ls",label,line,length,snippet);
        int i = p->used;
        search_add(p,title,cmd,edit,hit.cpMin,hit.cpMax);
        if (path && i<p->used) p->choices[i].path = _wcsdup(path);
    }
    UErrorCode status = U_ZERO_ERROR;
    rx.setText(p->pattern.re,(const UChar *)L"",0,&status);
    free(src);
}

static int search_scan(SearchPicker *p) {
    ULONGLONG stop = GetTickCount64()+12;
    while (p->dir && p->used<(int)ARRAYSIZE(p->choices) && U_SUCCESS(p->pattern.status)) {
        if (GetTickCount64()>=stop) return 1;
        SearchDir *d = p->dir;
        WCHAR path[1320];
        WIN32_FIND_DATAW file;
        const WCHAR *sep = d->path[wcslen(d->path)-1]=='\\' ? L"" : L"\\";
        if (d->handle == INVALID_HANDLE_VALUE) {
            swprintf(path,ARRAYSIZE(path),L"%ls%ls*",d->path,sep);
            d->handle = FindFirstFileW(path,&file);
            if (d->handle == INVALID_HANDLE_VALUE) { search_pop(p); continue; }
        } else if (!FindNextFileW(d->handle,&file)) { search_pop(p); continue; }
        if (file.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_OFFLINE|
            FILE_ATTRIBUTE_SYSTEM|FILE_ATTRIBUTE_HIDDEN|FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS|
            FILE_ATTRIBUTE_RECALL_ON_OPEN)) continue;
        const WCHAR *name = file.cFileName;
        swprintf(path,ARRAYSIZE(path),L"%ls%ls%ls",d->path,sep,name);
        if (file.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (*name!='.' && _wcsicmp(name,L"node_modules") && _wcsicmp(name,L"target"))
                search_push(p,path);
        } else if (!file.nFileSizeHigh && file.nFileSizeLow<=4194304) {
            HWND edit = NULL;
            int cmd = 0;
            for (int i=0; i<count; i++) {
                const WCHAR *open = search_path(i);
                if (open && !_wcsicmp(path,open)) { edit=edits[i]; cmd=1000+i; break; }
            }
            search_matches(p,edit?search_text(edit):search_read(path),path+p->prefix,edit?NULL:path,edit,cmd);
        }
    }
    return 0;
}

static void search_batch(HWND dlg, SearchPicker *p) {
    int initial = !p->used;
    int more = search_scan(p);
    if (initial && p->used) SendMessageW(p->list,LB_SETCURSEL,0,0);
    if (!more) KillTimer(dlg,2);
    WCHAR status[128];
    swprintf(status,ARRAYSIZE(status),L"%d matches%ls",p->used,
             U_FAILURE(p->pattern.status)?L" (regex time limit)":more?L" ...":p->used==500?L" (limit)":L"");
    SetDlgItemTextW(dlg,26,status);
}

static CHARRANGE search_destination;
static int search_waiting;
static void search_arrived(void) {
    if (multi.edit && multi.edit!=editor) multi_clear();
    if (!search_waiting) return;
    search_waiting=0;
    const WCHAR *path=search_path(TabCtrl_GetCurSel(tabs));
    if (editor && path && !_wcsicmp(path,chosen) && search_destination.cpMax <= search_length(editor))
        search_select(editor,search_destination);
}

// only: 0 lists everything except the recent commands, else just that one.
static void search_menu(SearchPicker *p, HMENU menu, const WCHAR *group, int only) {
    for (int i = 0; i < GetMenuItemCount(menu); ++i) {
        WCHAR label[256], title[512], *to = label;
        if (GetMenuState(menu, i, MF_BYPOSITION) & (MF_SEPARATOR | MF_DISABLED | MF_GRAYED) && !GetSubMenu(menu,i)) continue;
        if (!GetMenuStringW(menu, i, label, ARRAYSIZE(label), MF_BYPOSITION)) continue;
        for (WCHAR *s = label; *s; ++s) if (*s != '&') *to++ = *s;
        *to = 0;
        HMENU sub = GetSubMenu(menu, i);
        if (sub) {
            if (*group) swprintf(title,ARRAYSIZE(title),L"%ls \x203A %ls",group,label);
            else wcscpy_s(title,ARRAYSIZE(title),label);
            search_menu(p, sub, title, only);
            continue;
        }
        int id = (int)GetMenuItemID(menu, i), recent = 0;
        for (int j=0; j<ARRAYSIZE(search_recent); j++) recent |= search_recent[j] == id;
        if (only ? id != only : recent && !*p->filter) continue;
        WCHAR *keys = wcschr(label,'\t');
        if (keys) *keys++ = 0;
        swprintf(title,ARRAYSIZE(title),L"%ls\t%ls\t%ls%ls",label,keys ? keys : L"",only ? L"Recent \xB7 " : L"",group);
        search_add(p, title, id, NULL, 0, 0);
    }
}

static void search_remember(int id) {
    int last = ARRAYSIZE(search_recent)-1, i = 0;
    while (i < last && search_recent[i] != id) i++;
    for (; i > 0; i--) search_recent[i] = search_recent[i-1];
    search_recent[0] = id;
    search_recent_changed = 1;
}

static void search_draw(SearchPicker *p, DRAWITEMSTRUCT *d) {
    if (d->itemID == (UINT)-1) return;
    WCHAR text[1024] = L"";
    if (SendMessageW(p->list,LB_GETTEXTLEN,d->itemID,0) < (LRESULT)ARRAYSIZE(text))
        SendMessageW(p->list,LB_GETTEXT,d->itemID,(LPARAM)text);
    Colors c = colors();
    int on = (d->itemState & ODS_SELECTED) && p->used;
    COLORREF back = on ? c.accent : c.page, ink = !on ? c.ink : bright(back) ? HEX(10161f) : HEX(ffffff);
    COLORREF soft = p->used ? mix(ink,back,on ? 78 : 60) : mix(c.ink,c.page,60);
    look_fill(d->hDC,d->rcItem,back);
    SetBkMode(d->hDC,TRANSPARENT);
    RECT r = d->rcItem;
    InflateRect(&r,-px(10),0);
    UINT format = DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS;
    WCHAR *keys = p->mode == 106 ? wcschr(text,'\t') : NULL, *group = NULL;
    if (keys) {
        *keys++ = 0;
        group = wcschr(keys,'\t');
        if (group) *group++ = 0;
        RECT size = r;
        SetTextColor(d->hDC,soft);
        DrawTextW(d->hDC,keys,-1,&r,format|DT_RIGHT);
        DrawTextW(d->hDC,keys,-1,&size,format|DT_CALCRECT);
        r.right -= size.right-size.left+px(12);
    }
    SetTextColor(d->hDC,p->used ? ink : soft);
    DrawTextW(d->hDC,text,-1,&r,format|DT_EXPANDTABS);
    if (group) {
        RECT size = r;
        DrawTextW(d->hDC,text,-1,&size,format|DT_CALCRECT);
        r.left += size.right-size.left+px(12);
        SetTextColor(d->hDC,soft);
        if (r.left < r.right) DrawTextW(d->hDC,group,-1,&r,format);
    }
}

static void search_lines(SearchPicker *p, HWND edit, int cmd) {
    WCHAR *src = search_text(edit);
    if (!src) return;
    int line = 1, marker = 0, fence = 0;
    WCHAR title[768];
    for (WCHAR *s = src; *s && p->used < (int)ARRAYSIZE(p->choices); line++) {
        WCHAR *end = s + wcscspn(s, L"\r\n");
        WCHAR *next = end + (*end != 0);
        if (*end == '\r' && *next == '\n') next++;
        *end = 0;
        if (p->mode == 107) {
            WCHAR *start = s;
            while (*start == ' ' && start-s < 3) start++;
            if (*start == '~' || *start == 96) {
                int width = 1;
                while (start[width] == *start) width++;
                if (!fence && width >= 3) { marker = *start; fence = width; }
                else if (*start == marker && width >= fence) fence = 0;
            }
            int level = 0;
            while (start[level] == '#') level++;
            if (!fence && level >= 1 && level <= 6 && (start[level] == ' ' || start[level] == '\t')) {
                swprintf(title, ARRAYSIZE(title), L"%5d   %*ls%.500ls", line, 2*level, L"", start+level+1);
                search_add(p, title, cmd, edit, (LONG)(s-src), (LONG)(s-src));
            }
        }
        s = next;
    }
    free(src);
}

static void search_refresh(SearchPicker *p) {
    HWND dlg=GetParent(p->input);
    KillTimer(dlg,1);
    KillTimer(dlg,2);
    search_reset(p);
    if (p->mode==108 || p->mode==111) SetDlgItemTextW(dlg,26,L"");
    GetWindowTextW(p->input,p->filter,ARRAYSIZE(p->filter));
    SendMessageW(p->list,WM_SETREDRAW,FALSE,0);
    SendMessageW(p->list,LB_RESETCONTENT,0,0);
    if (p->mode == 106) {
        if (!*p->filter) for (int i=0; i<ARRAYSIZE(search_recent); i++)
            if (search_recent[i]) search_menu(p,menu_bar,L"",search_recent[i]);
        search_menu(p,menu_bar,L"",0);
    }
    else if (p->mode == 107) search_lines(p,editor,0);
    else if ((p->mode==108 || p->mode==111) && *p->filter &&
        !pattern_open(&p->pattern,p->filter,IsDlgButtonChecked(dlg,23),
            (IsDlgButtonChecked(dlg,24)?FR_MATCHCASE:0)|(IsDlgButtonChecked(dlg,25)?FR_WHOLEWORD:0))) {
        SendMessageW(p->list,LB_ADDSTRING,0,(LPARAM)pattern_error(&p->pattern));
    } else if (p->mode==111) {
        WCHAR folder[1024], full[1024];
        GetWindowTextW(p->folder,folder,ARRAYSIZE(folder));
        DWORD n=GetFullPathNameW(folder,ARRAYSIZE(full),full,NULL);
        DWORD attr=(n && n<ARRAYSIZE(full)) ? GetFileAttributesW(full) : INVALID_FILE_ATTRIBUTES;
        if (attr==INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY)) {
            SetDlgItemTextW(dlg,26,L"Enter a valid folder");
        } else if (*p->filter) {
            p->prefix=n+(full[n-1]!=92);
            search_push(p,full);
            SetTimer(dlg,2,15,NULL);
            search_batch(dlg,p);
        } else SetDlgItemTextW(dlg,26,L"Type to search");
    } else if (p->mode == 105 || *p->filter) {
        for (int i = 0; i < count && p->used < (int)ARRAYSIZE(p->choices); ++i) {
            WCHAR label[512] = {0};
            TCITEMW item = {.mask=TCIF_TEXT,.pszText=label,.cchTextMax=ARRAYSIZE(label)};
            SendMessageW(tabs,TCM_GETITEMW,i,(LPARAM)&item);
            if (p->mode == 105) search_add(p,label,1000+i,NULL,0,0);
            else search_matches(p,search_text(edits[i]),label,NULL,edits[i],1000+i);
        }
    }
    if (p->mode==108 && U_FAILURE(p->pattern.status))
        SetDlgItemTextW(dlg,26,pattern_error(&p->pattern));
    if (p->used) SendMessageW(p->list,LB_SETCURSEL,0,0);
    else if (p->mode !=111 && !SendMessageW(p->list,LB_GETCOUNT,0,0)) SendMessageW(p->list,LB_ADDSTRING,0,(LPARAM)(p->mode == 108 && !*p->filter ?
        L"Type to search open tabs (up to 500 matches)" : L"No matches"));
    SendMessageW(p->list,WM_SETREDRAW,TRUE,0);
    InvalidateRect(p->list,NULL,TRUE);
}

static LRESULT CALLBACK search_keys(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR data) {
    SearchPicker *p = (SearchPicker *)data;
    if (m == WM_KEYDOWN && (w == VK_UP || w == VK_DOWN)) {
        int i = (int)SendMessageW(p->list,LB_GETCURSEL,0,0);
        if (p->used) SendMessageW(p->list,LB_SETCURSEL,(i+p->used+(w==VK_UP?-1:1))%p->used,0);
        return 0;
    }
    if (m == WM_NCDESTROY) RemoveWindowSubclass(h,search_keys,id);
    return DefSubclassProc(h,m,w,l);
}

static HWND search_control(HWND dlg, WCHAR *cls, WCHAR *label, int id, DWORD style,
                           int x, int y, int width, int height) {
    RECT r = {x,y,x+width,y+height};
    MapDialogRect(dlg,&r);
    if (!wcscmp(cls,L"EDIT")) {
        // Single-line fields put text at the top, so fit the box to the font.
        int spare = r.bottom-r.top-px(24);
        if (spare > 0) { r.top += spare/2; r.bottom = r.top+px(24); }
    }
    HWND control = CreateWindowExW(0,cls,label,WS_CHILD|WS_VISIBLE|WS_TABSTOP|style,
        r.left,r.top,r.right-r.left,r.bottom-r.top,dlg,(HMENU)(INT_PTR)id,GetModuleHandleW(NULL),NULL);
    SendMessageW(control,WM_SETFONT,(WPARAM)look_font(),FALSE);
    if (!wcscmp(cls,L"EDIT")) SendMessageW(control,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(px(6),px(6)));
    return control;
}

static INT_PTR CALLBACK search_dialog(HWND dlg, UINT m, WPARAM w, LPARAM l) {
    SearchPicker *p = (SearchPicker *)GetWindowLongPtrW(dlg,DWLP_USER);
    if (m == WM_INITDIALOG) {
        p = (SearchPicker *)l;
        SetWindowLongPtrW(dlg,DWLP_USER,l);
        const WCHAR *names[] = {L"Go to line",L"Quick Open - tabs",L"Command palette",L"Markdown outline",L"Search all tabs"};
        SetWindowTextW(dlg,p->mode==111?L"Search folder and subfolders":names[p->mode-104]);
        int line = p->mode == 104, plain = p->mode >= 105 && p->mode <= 107;
        p->input = search_control(dlg,L"EDIT",L"",20,WS_BORDER|ES_AUTOHSCROLL|(line?ES_NUMBER:0),7,7,306,15);
        SendMessageW(p->input,EM_SETLIMITTEXT,ARRAYSIZE(p->filter)-1,0);
        int extra=0;
        if (p->mode==111) {
            p->folder=search_control(dlg,L"EDIT",L"",22,WS_BORDER|ES_AUTOHSCROLL,7,26,306,15);
            SendMessageW(p->folder,EM_SETLIMITTEXT,1023,0);
            WCHAR folder[1024]={0};
            const WCHAR *path=search_path(TabCtrl_GetCurSel(tabs));
            if (path && *path && wcslen(path)<ARRAYSIZE(folder)) {
                wcscpy_s(folder,ARRAYSIZE(folder),path);
                WCHAR *slash=wcsrchr(folder,92);
                if (slash) slash[1]=0;
            } else GetCurrentDirectoryW(ARRAYSIZE(folder),folder);
            SetWindowTextW(p->folder,folder);
            extra=19;
        }
        if (p->mode==108 || p->mode==111) {
            search_control(dlg,L"BUTTON",L"&Regex",23,BS_AUTOCHECKBOX,7,26+extra,65,13);
            search_control(dlg,L"BUTTON",L"Match &case",24,BS_AUTOCHECKBOX,78,26+extra,74,13);
            search_control(dlg,L"BUTTON",L"&Whole word",25,BS_AUTOCHECKBOX,156,26+extra,80,13);
            CheckDlgButton(dlg,23,search_regex);
            CheckDlgButton(dlg,24,!!(search_options&FR_MATCHCASE));
            CheckDlgButton(dlg,25,!!(search_options&FR_WHOLEWORD));
            search_control(dlg,L"STATIC",L"",26,0,7,166,190,14);
            extra+=17;
            WCHAR selected[1024]={0};
            GETTEXTEX request = {sizeof(selected),GT_SELECTION,1200,NULL,NULL};
            SendMessageW(editor,EM_GETTEXTEX,(WPARAM)&request,(LPARAM)selected);
            if (!wcspbrk(selected,L"\r\n")) SetWindowTextW(p->input,selected);
            SendMessageW(p->input,EM_SETSEL,0,-1);
        }
        if (!line) {
            p->list = search_control(dlg,L"LISTBOX",L"",21,(plain ? 0 : WS_BORDER)|WS_VSCROLL|LBS_NOTIFY|LBS_NOINTEGRALHEIGHT|
                LBS_OWNERDRAWFIXED|LBS_HASSTRINGS,7,26+extra,306,(plain ? 154 : 134)-extra);
            SendMessageW(p->list,LB_SETITEMHEIGHT,0,px(26));
            SetWindowSubclass(p->input,search_keys,1,(DWORD_PTR)p);
            search_refresh(p);
        }
        if (plain) {
            // Quick pickers float under the tabs: Enter chooses, Esc closes.
            const WCHAR *hints[] = {L"Search open tabs",L"Search commands",L"Search headings"};
            SendMessageW(p->input,EM_SETCUEBANNER,TRUE,(LPARAM)hints[p->mode-105]);
            RECT box, around;
            GetWindowRect(dlg,&box);
            GetClientRect(frame,&around);
            MapWindowPoints(frame,NULL,(POINT*)&around,2);
            int width = box.right-box.left;
            SetWindowPos(dlg,NULL,(around.left+around.right-width)/2,around.top+px(44),0,0,SWP_NOSIZE|SWP_NOZORDER);
            DWORD round = 2;
            if (look.attribute) look.attribute(dlg,33,&round,sizeof round);
            search_palette = dlg;
            SetFocus(p->input);
            return FALSE;
        }
        search_control(dlg,L"BUTTON",line?L"Go":L"Open",IDOK,BS_DEFPUSHBUTTON,205,line?27:165,52,15);
        search_control(dlg,L"BUTTON",L"Cancel",IDCANCEL,0,261,line?27:165,52,15);
        SetFocus(p->input);
        return FALSE;
    }
    if (!p) return FALSE;
    if (m == WM_DRAWITEM && w == 21) { search_draw(p,(DRAWITEMSTRUCT*)l); return TRUE; }
    if (m == WM_DESTROY) search_palette = NULL;
    if (m == WM_CLOSE || (m == WM_COMMAND && LOWORD(w) == IDCANCEL)) {
        EndDialog(dlg,IDCANCEL);
        return TRUE;
    }
    if (m==WM_TIMER && w==1) { search_refresh(p); return TRUE; }
    if (m==WM_TIMER && w==2) { search_batch(dlg,p); return TRUE; }
    if (m != WM_COMMAND) return FALSE;
    if (p->list && ((LOWORD(w)>=23 && LOWORD(w)<=25 && HIWORD(w)==BN_CLICKED) ||
        (p->mode==111 && (LOWORD(w)==20 || LOWORD(w)==22) && HIWORD(w)==EN_CHANGE))) {
        KillTimer(dlg,2);
        search_reset(p);
        SendMessageW(p->list,LB_RESETCONTENT,0,0);
        SetTimer(dlg,1,180,NULL);
        return TRUE;
    }
    if (LOWORD(w) == 20 && HIWORD(w) == EN_CHANGE && p->list) {
        search_refresh(p);
        return TRUE;
    }
    if (LOWORD(w) != IDOK && !(LOWORD(w) == 21 && HIWORD(w) == LBN_DBLCLK)) return FALSE;
    if (p->mode == 104) {
        UINT line = GetDlgItemInt(dlg,20,NULL,FALSE);
        WCHAR *src = search_text(editor), *s = src;
        while (s && line > 1) {
            s = wcschr(s,'\r');
            if (s) { ++s; --line; }
        }
        if (s && line) {
            LONG pos = (LONG)(s-src);
            p->chosen = (SearchChoice){0,editor,{pos,pos},NULL};
        }
        free(src);
        if (!p->chosen.edit) {
            MessageBoxW(dlg,L"Enter a line number within the document.",L"Go to line",MB_ICONWARNING);
            SetFocus(p->input);
            return TRUE;
        }
    } else {
        int i = (int)SendMessageW(p->list,LB_GETCURSEL,0,0);
        if (i < 0 || i >= p->used) { MessageBeep(0); return TRUE; }
        p->chosen = p->choices[i];
        if (p->mode == 106) search_remember(p->chosen.command);
        if (p->mode==108 || p->mode==111) {
            wcscpy_s(search_query,ARRAYSIZE(search_query),p->filter);
            search_regex=IsDlgButtonChecked(dlg,23);
            search_options=FR_DOWN|(IsDlgButtonChecked(dlg,24)?FR_MATCHCASE:0)|
                (IsDlgButtonChecked(dlg,25)?FR_WHOLEWORD:0);
        }
    }
    EndDialog(dlg,IDOK);
    return TRUE;
}

static int search_command(int cmd) {
    if (cmd < 100 || cmd > 116) return 0;
    if (!editor) return 1;
    if (cmd==109 || cmd>=112) multi_command(cmd);
    else if (cmd==110) { search_regex=1; search_open(1); }
    else if (cmd < 102) search_open(cmd == 101);
    else if (cmd < 104) search_next(cmd == 102,0);
    else {
        SearchPicker picker = {.mode=cmd};
        struct { DLGTEMPLATE dialog; WORD menu, cls, title; } layout = {
            {WS_POPUP|(cmd>=105 && cmd<=107 ? WS_BORDER : WS_CAPTION|WS_SYSMENU|DS_MODALFRAME|DS_CENTER),0,0,0,0,320,cmd==104?49:187},0,0,0
        };
        if (DialogBoxIndirectParamW(GetModuleHandleW(NULL),&layout.dialog,frame,search_dialog,(LPARAM)&picker) == IDOK) {
            SearchChoice choice = picker.chosen;
            if (picker.mode==108 || picker.mode==111) search_last_edit=NULL;
            if (choice.path) {
                wcscpy_s(chosen,ARRAYSIZE(chosen),choice.path);
                search_destination=choice.range;
                search_waiting=1;
                pending=11;
            }
            if (choice.edit) search_select(choice.edit,choice.range);
            if (choice.command) PostMessageW(frame,WM_COMMAND,choice.command,0);
        }
        search_reset(&picker);
    }
    return 1;
}
