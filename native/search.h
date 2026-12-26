#pragma once
#include <commdlg.h>
#include <commctrl.h>
#include <richedit.h>
#include <wchar.h>
#include <stdlib.h>

// RichEdit character positions are UTF-16 offsets with one CR per hard break.
// Do not use WM_GETTEXT (CRLF) or display line numbers (word wrapping).
static LRESULT search_length(HWND edit) {
    GETTEXTLENGTHEX size = {GTL_NUMCHARS | GTL_PRECISE, 1200};
    return SendMessageW(edit, EM_GETTEXTLENGTHEX, (WPARAM)&size, 0);
}

static WCHAR *search_text(HWND edit) {
    LRESULT len = search_length(edit);
    if (len < 0 || len >= MAXDWORD / sizeof(WCHAR)) return NULL;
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

static FINDREPLACEW search_state;
static HWND search_window;
static UINT search_notify;
static WCHAR search_query[1024], search_replacement[1024];
static DWORD search_options = FR_DOWN;

static void search_open(int replace) {
    if (search_window) SendMessageW(search_window, WM_CLOSE, 0, 0);
    CHARRANGE r;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&r);
    if (r.cpMax > r.cpMin && r.cpMax-r.cpMin < ARRAYSIZE(search_query)) {
        WCHAR selected[ARRAYSIZE(search_query)];
        GETTEXTEX request = {sizeof(selected), GT_SELECTION, 1200, NULL, NULL};
        SendMessageW(editor, EM_GETTEXTEX, (WPARAM)&request, (LPARAM)selected);
        if (!wcspbrk(selected, L"\r\n")) lstrcpyW(search_query, selected);
    }
    search_notify = RegisterWindowMessageW(FINDMSGSTRINGW);
    search_state = (FINDREPLACEW){
        .lStructSize = sizeof(search_state), .hwndOwner = frame,
        .Flags = replace ? search_options | FR_DOWN : search_options,
        .lpstrFindWhat = search_query, .wFindWhatLen = ARRAYSIZE(search_query),
        .lpstrReplaceWith = search_replacement, .wReplaceWithLen = ARRAYSIZE(search_replacement)
    };
    search_window = replace ? ReplaceTextW(&search_state) : FindTextW(&search_state);
    if (!search_window) MessageBoxW(frame, L"Unable to open the search dialog.", L"Find", MB_ICONERROR);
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
    CHARRANGE r, hit;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&r);
    if (replace && r.cpMax > r.cpMin && search_range(r.cpMin, r.cpMax, 1, &hit)
        && hit.cpMin == r.cpMin && hit.cpMax == r.cpMax) {
        SendMessageW(editor, EM_REPLACESEL, TRUE, (LPARAM)search_replacement);
        SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&r);
    }
    if (search_range(down ? r.cpMax : r.cpMin, down ? -1 : 0, down, &hit)
        || search_range(down ? 0 : (LONG)search_length(editor), down ? -1 : 0, down, &hit))
        search_select(editor, hit);
    else MessageBeep(MB_ICONINFORMATION);
}

static int search_translate(MSG *msg) {
    return search_window && IsDialogMessageW(search_window, msg);
}

// Build one replacement so Ctrl+Z restores the entire document in one step.
static void search_replace_all(void) {
    HWND owner = search_window ? search_window : frame;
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
    swprintf(info, ARRAYSIZE(info), L"Replacements made: %d", n);
    MessageBoxW(owner, info, L"Replace All", MB_ICONINFORMATION);
    return;
failed:
    free(src);
    MessageBoxW(owner, L"Insufficient space for replacements.", L"Replace All", MB_ICONERROR);
}

static int search_message(UINT msg, WPARAM wp, LPARAM lp) {
    (void)wp;
    if (!search_notify || msg != search_notify || lp != (LPARAM)&search_state) return 0;
    DWORD flags = search_state.Flags;
    search_options = flags & (FR_MATCHCASE | FR_WHOLEWORD | FR_DOWN);
    if (flags & FR_DIALOGTERM) search_window = NULL;
    else if (*search_query && editor) {
        if (flags & FR_REPLACEALL) search_replace_all();
        else if (flags & (FR_FINDNEXT | FR_REPLACE)) search_next(flags & FR_DOWN, flags & FR_REPLACE);
    }
    return 1;
}

// Modal picker shared by Go to Line, Quick Open, commands, headings and matches.
typedef struct {
    int command;
    HWND edit;
    CHARRANGE range;
} SearchChoice;

typedef struct {
    int mode, used;
    HWND input, list;
    WCHAR filter[1024];
    SearchChoice choices[500], chosen;
} SearchPicker;

static void search_add(SearchPicker *p, WCHAR *title, int cmd, HWND edit, LONG begin, LONG end) {
    if (p->used >= ARRAYSIZE(p->choices)) return;
    if (p->mode != 108 && *p->filter && FindStringOrdinal(FIND_FROMSTART, title, -1, p->filter, -1, TRUE) < 0) return;
    if (SendMessageW(p->list, LB_ADDSTRING, 0, (LPARAM)title) >= 0)
        p->choices[p->used++] = (SearchChoice){cmd,edit,{begin,end}};
}

static void search_menu(SearchPicker *p, HMENU menu) {
    for (int i = 0; i < GetMenuItemCount(menu); ++i) {
        HMENU sub = GetSubMenu(menu, i);
        if (sub) { search_menu(p, sub); continue; }
        if (GetMenuState(menu, i, MF_BYPOSITION) & (MF_SEPARATOR | MF_DISABLED | MF_GRAYED)) continue;
        WCHAR title[512];
        if (!GetMenuStringW(menu, i, title, ARRAYSIZE(title), MF_BYPOSITION)) continue;
        WCHAR *to = title;
        for (WCHAR *s = title; *s; ++s) if (*s != '&') *to++ = *s == '\t' ? ' ' : *s;
        *to = 0;
        search_add(p, title, GetMenuItemID(menu, i), NULL, 0, 0);
    }
}

static void search_lines(SearchPicker *p, HWND edit, int cmd, WCHAR *label) {
    WCHAR *src = search_text(edit);
    if (!src) return;
    int line = 1, marker = 0, fence = 0;
    WCHAR title[768];
    for (WCHAR *s = src; *s && p->used < ARRAYSIZE(p->choices); line++) {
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
        } else {
            for (WCHAR *at = s; *at && p->used < ARRAYSIZE(p->choices); ) {
                int pos = FindStringOrdinal(FIND_FROMSTART, at, -1, p->filter, -1, TRUE);
                if (pos < 0) break;
                at += pos;
                LONG start = (LONG)(at-src);
                swprintf(title, ARRAYSIZE(title), L"%.120ls  (%d)    %.500ls", label, line, at-s > 35 ? at-35 : s);
                at += wcslen(p->filter);
                search_add(p, title, cmd, edit, start, (LONG)(at-src));
            }
        }
        s = next;
    }
    free(src);
}

static void search_refresh(SearchPicker *p) {
    p->used = 0;
    GetWindowTextW(p->input,p->filter,ARRAYSIZE(p->filter));
    SendMessageW(p->list,WM_SETREDRAW,FALSE,0);
    SendMessageW(p->list,LB_RESETCONTENT,0,0);
    if (p->mode == 106) search_menu(p,menu_bar);
    else if (p->mode == 107) search_lines(p,editor,0,NULL);
    else if (p->mode == 105 || *p->filter) {
        for (int i = 0; i < count && p->used < ARRAYSIZE(p->choices); ++i) {
            WCHAR label[512] = {0};
            TCITEMW item = {.mask=TCIF_TEXT,.pszText=label,.cchTextMax=ARRAYSIZE(label)};
            SendMessageW(tabs,TCM_GETITEMW,i,(LPARAM)&item);
            if (p->mode == 105) search_add(p,label,1000+i,NULL,0,0);
            else search_lines(p,edits[i],1000+i,label);
        }
    }
    if (p->used) SendMessageW(p->list,LB_SETCURSEL,0,0);
    else SendMessageW(p->list,LB_ADDSTRING,0,(LPARAM)(p->mode == 108 && !*p->filter ?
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
    HWND control = CreateWindowExW(0,cls,label,WS_CHILD|WS_VISIBLE|WS_TABSTOP|style,
        r.left,r.top,r.right-r.left,r.bottom-r.top,dlg,(HMENU)(INT_PTR)id,GetModuleHandleW(NULL),NULL);
    SendMessageW(control,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),FALSE);
    return control;
}

static INT_PTR CALLBACK search_dialog(HWND dlg, UINT m, WPARAM w, LPARAM l) {
    SearchPicker *p = (SearchPicker *)GetWindowLongPtrW(dlg,DWLP_USER);
    if (m == WM_INITDIALOG) {
        p = (SearchPicker *)l;
        SetWindowLongPtrW(dlg,DWLP_USER,l);
        const WCHAR *names[] = {L"Go to line",L"Quick Open - tabs",L"Command palette",L"Markdown outline",L"Search all tabs"};
        SetWindowTextW(dlg,names[p->mode-104]);
        int line = p->mode == 104;
        p->input = search_control(dlg,L"EDIT",L"",20,WS_BORDER|ES_AUTOHSCROLL|(line?ES_NUMBER:0),7,7,306,15);
        SendMessageW(p->input,EM_SETLIMITTEXT,ARRAYSIZE(p->filter)-1,0);
        if (!line) {
            p->list = search_control(dlg,L"LISTBOX",L"",21,WS_BORDER|WS_VSCROLL|LBS_NOTIFY|LBS_NOINTEGRALHEIGHT,7,26,306,134);
            SetWindowSubclass(p->input,search_keys,1,(DWORD_PTR)p);
            search_refresh(p);
        }
        search_control(dlg,L"BUTTON",line?L"Go":L"Open",IDOK,BS_DEFPUSHBUTTON,205,line?27:165,52,15);
        search_control(dlg,L"BUTTON",L"Cancel",IDCANCEL,0,261,line?27:165,52,15);
        SetFocus(p->input);
        return FALSE;
    }
    if (!p) return FALSE;
    if (m == WM_CLOSE || (m == WM_COMMAND && LOWORD(w) == IDCANCEL)) {
        EndDialog(dlg,IDCANCEL);
        return TRUE;
    }
    if (m != WM_COMMAND) return FALSE;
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
            p->chosen = (SearchChoice){0,editor,{pos,pos}};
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
    }
    EndDialog(dlg,IDOK);
    return TRUE;
}

static int search_command(int cmd) {
    if (cmd < 100 || cmd > 108) return 0;
    if (!editor) return 1;
    if (cmd < 102) search_open(cmd == 101);
    else if (cmd < 104) search_next(cmd == 102,0);
    else {
        SearchPicker picker = {.mode=cmd};
        struct { DLGTEMPLATE dialog; WORD menu, cls, title; } layout = {
            {WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME|DS_CENTER,0,0,0,0,320,cmd==104?49:187},0,0,0
        };
        if (DialogBoxIndirectParamW(GetModuleHandleW(NULL),&layout.dialog,frame,search_dialog,(LPARAM)&picker) == IDOK) {
            SearchChoice choice = picker.chosen;
            if (choice.edit) search_select(choice.edit,choice.range);
            if (choice.command) PostMessageW(frame,WM_COMMAND,choice.command,0);
        }
    }
    return 1;
}


