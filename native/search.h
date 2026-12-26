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
static uint64_t engine_goto_line;
static WCHAR search_query[1024], search_replacement[1024];
static DWORD search_options = FR_DOWN;

#include "multi.h"

static int search_wrap = 1;
static int search_regex = 0;
static void search_next(int down, int replace);
static void search_replace_all(void);
static int search_range(LONG start, LONG end, int down, CHARRANGE *result);

#include "find.h"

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

static INT_PTR CALLBACK line_dialog(HWND dlg,UINT msg,WPARAM wp,LPARAM lp) {
    if (msg==WM_INITDIALOG) {
        SetWindowTextW(dlg,L"Go to line");
        HWND input=search_control(dlg,L"EDIT",L"",20,WS_BORDER|ES_NUMBER,7,7,186,15);
        search_control(dlg,L"BUTTON",L"Go",IDOK,BS_DEFPUSHBUTTON,85,27,52,15);
        search_control(dlg,L"BUTTON",L"Cancel",IDCANCEL,0,141,27,52,15);
        SetFocus(input);
        return FALSE;
    }
    if (msg!=WM_COMMAND) return FALSE;
    if (LOWORD(wp)==IDCANCEL) { EndDialog(dlg,-1); return TRUE; }
    if (LOWORD(wp)!=IDOK) return FALSE;
    UINT line=GetDlgItemInt(dlg,20,NULL,FALSE);
    if (engine_mode) {
        if (line >= 1) EndDialog(dlg,(INT_PTR)line);
        else MessageBoxW(dlg,L"Enter a line number within the document.",L"Go to line",MB_ICONWARNING);
        return TRUE;
    }
    // Count hard breaks, independent of word wrapping.
    WCHAR *src=search_text(editor), *at=src;
    while (at && line>1) {
        at=wcschr(at,'\r');
        if (at) { ++at; --line; }
    }
    LONG pos=at && line==1 ? (LONG)(at-src) : -1;
    free(src);
    if (pos>=0) EndDialog(dlg,pos);
    else MessageBoxW(dlg,L"Enter a line number within the document.",L"Go to line",MB_ICONWARNING);
    return TRUE;
}

static void search_command(int cmd) {
    if (!editor) return;
    if (cmd==109 || (cmd>=112 && cmd<=116)) multi_command(cmd);
    else if (cmd==100 || cmd==101) search_open(cmd==101);
    else if (cmd==102 || cmd==103) search_next(cmd==102,0);
    else if (cmd==104) {
        struct { DLGTEMPLATE dialog; WORD menu, cls, title; } layout = {
            {WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME|DS_CENTER,0,0,0,0,200,49},0,0,0
        };
        LONG pos=(LONG)DialogBoxIndirectW(GetModuleHandleW(NULL),&layout.dialog,frame,line_dialog);
        if (pos>=0) {
            if (engine_mode) {
                engine_goto_line = (uint64_t)pos;
                pending = 124;
            } else {
                multi_clear();
                search_select(editor,(CHARRANGE){pos,pos});
            }
            SetFocus(editor);
        }
    }
}
