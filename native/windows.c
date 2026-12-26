#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <richedit.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

static HWND frame, tabs, editor, preview, *edits;
static HMENU menu_bar;
static WINDOWPLACEMENT normal_position;
void preview_finish(void);
void web_bounds(HWND pane);
void web_render(HWND host,const WCHAR *text,COLORREF bg,COLORREF fg,int zoom);
void web_finish(void);
static void tracker_finish(void);
static void search_arrived(void);
static int count;

static HINSTANCE instance;
static HMODULE rich;
static HANDLE session_lock;
static HFONT ui_font;
static int hidden, pending, changed, suppress_change, dpi;
static int zoom = 100, flags, theme, theme_choice;
static int tab_hot = -1, tab_hot_close;
static HWND last_focus;
static wchar_t chosen[32768];
static HDROP drop;
static UINT drop_index;
static const WCHAR frame_class[] = L"NotepadBlood.Frame";

#include "workspace.h"
#include "search.h"

static HMENU submenu(HMENU parent, const WCHAR *label) {
    HMENU menu = CreatePopupMenu();
    AppendMenuW(parent, MF_POPUP, (UINT_PTR)menu, label);
    return menu;
}
static void item(HMENU m, int id, const WCHAR *s) {
    AppendMenuW(m, s ? MF_STRING : MF_SEPARATOR, id, s);
}
#include "encodings.h"
#include "preferences.h"
#include "updates.h"
#include "background.h"
#include "chrome.h"
static HMENU build_menu(void) {
    // Never attached to the window: the Menu button and the painted bar open its parts.
    HMENU bar = CreatePopupMenu(), m = submenu(bar,L"&File");
    item(m,1,L"&New tab\tCtrl+N");
    item(m,14,L"New &window\tCtrl+Shift+N");
    item(m,15,L"New sticky note\tCtrl+Alt+Shift+N");
    item(m,17,L"Move tab to new window\tCtrl+Shift+M");
    item(m,16,L"Move tab to sticky note");
    item(m,2,L"&Open...\tCtrl+O");
    item(m,12,L"&Import NotepadGo session...");
    item(m,0,NULL);
    item(m,130,L"&Preferences...\tCtrl+,");
    item(m,131,L"&Keyboard shortcuts...");
    item(m,0,NULL);
    item(m,3,L"&Save\tCtrl+S");
    item(m,4,L"Save &as...\tCtrl+Shift+S");
    item(m,5,L"Save a&ll\tCtrl+Alt+S");
    item(m,0,NULL);
    item(m,6,L"&Close tab\tCtrl+W");
    item(m,7,L"&Reopen closed tab\tCtrl+Shift+T");
    item(m,10,L"E&xit\tAlt+F4");
    m = submenu(bar,L"&Edit");
    item(m,70,L"&Undo\tCtrl+Z");
    item(m,71,L"&Redo\tCtrl+Y");
    item(m,0,NULL);
    item(m,72,L"Cu&t\tCtrl+X");
    item(m,73,L"&Copy\tCtrl+C");
    item(m,74,L"&Paste\tCtrl+V");
    item(m,75,L"&Delete\tDel");
    item(m,76,L"Select &all\tCtrl+A");
    item(m,109,L"Select next occurrence\tCtrl+D");
    item(m,112,L"Select all occurrences\tAlt+F3");
    item(m,113,L"Split selection into lines\tCtrl+Shift+L");
    item(m,114,L"Expand selection to line\tCtrl+L");
    item(m,115,L"Add caret above\tCtrl+Alt+Up");
    item(m,116,L"Add caret below\tCtrl+Alt+Down");
    item(m,77,L"Time and date\tF5");
    m = submenu(bar,L"&Search");
    item(m,100,L"&Find...\tCtrl+F");
    item(m,101,L"&Replace...\tCtrl+H");
    item(m,110,L"Regular expression search...\tCtrl+Alt+F");
    item(m,111,L"Search folder...");
    item(m,102,L"Find &next\tF3");
    item(m,103,L"Find &previous\tShift+F3");
    item(m,108,L"Search all &tabs...\tCtrl+Shift+F");
    item(m,104,L"&Go to line...\tCtrl+G");
    item(m,0,NULL);
    item(m,105,L"&Quick open...\tCtrl+P");
    item(m,106,L"&Command palette...\tCtrl+Shift+P");
    item(m,107,L"Markdown &outline...\tCtrl+Shift+O");
    m = submenu(bar,L"&View");
    HMENU t = submenu(m,L"T&heme");
    item(t,36,L"System");
    const WCHAR *names[] = { L"Light", L"Dark", L"Paper", L"Mint", L"Gray", L"Midnight", L"Coffee" };
    for (int i=0; i<7; i++) item(t,20+i,names[i]);
    item(m,133,L"Menu &bar");
    item(m,132,L"Background image...");
    item(m,27,L"Toggle light / dark\tCtrl+Shift+D");
    item(m,28,L"&Word wrap\tAlt+Z");
    item(m,29,L"Always on &top\tCtrl+Alt+T");
    item(m,33,L"&Paper mode\tCtrl+Alt+P");
    item(m,34,L"&Sticky note\tCtrl+Alt+N");
    item(m,35,L"&Markdown preview\tCtrl+Shift+V");
    item(m,0,NULL);
    item(m,30,L"Zoom &in\tCtrl++");
    item(m,31,L"Zoom &out\tCtrl+-");
    item(m,32,L"Reset zoom\tCtrl+0");
    item(m,0,NULL);
    item(m,8,L"Next tab\tCtrl+Tab");
    item(m,9,L"Previous tab\tCtrl+Shift+Tab");
    m = submenu(bar,L"F&ormat");
    t = submenu(m,L"Line endings");
    item(t,60,L"Windows (CRLF)");
    item(t,61,L"Unix (LF)");
    item(t,62,L"Classic Mac (CR)");
    t = submenu(m,L"Encoding");
    item(t,63,L"UTF-8");
    item(t,64,L"UTF-8 BOM");
    item(t,65,L"UTF-16 LE");
    item(t,66,L"UTF-16 BE");
    legacy_menus(m);
    item(m,0,NULL);
    item(m,40,L"Uppercase");
    item(m,41,L"Lowercase");
    item(m,42,L"Sort lines");
    item(m,43,L"Reverse lines");
    item(m,44,L"Remove duplicate lines");
    item(m,45,L"Trim trailing spaces");
    item(m,46,L"Base64 encode");
    item(m,47,L"Base64 decode");
    m = submenu(bar,L"&Insert");
    item(m,50,L"Task list");
    item(m,51,L"Kanban board");
    item(m,52,L"Account tracker");
    item(m,53,L"Subscription tracker");
    item(m,153,L"Peak hours");
    m = submenu(bar,L"&Trackers");
    item(m,150,L"Manage trackers...");
    item(m,151,L"Due calendar...");
    item(m,152,L"Reminders...");
    m = submenu(bar,L"&Help");
    item(m,18,L"Check for updates...");
    item(m,19,L"Update settings...");
    return bar;
}

static void fill(HDC dc, RECT r, COLORREF color) {
    SetDCBrushColor(dc, color);
    FillRect(dc, &r, GetStockObject(DC_BRUSH));
}
static RECT tab_close(RECT r) {
    int middle = (r.top+px(6)+r.bottom)/2;
    return (RECT){r.right-px(24),middle-px(8),r.right-px(8),middle+px(8)};
}
// The tab under a point of the tab control, over the full height of the strip.
static int tab_at(POINT p) {
    RECT r;
    if (p.y < 0 || p.y >= px(36)) return -1;
    for (int i=0; i<count; i++)
        if (TabCtrl_GetItemRect(tabs,i,&r) && p.x >= r.left && p.x < r.right) return i;
    return -1;
}
static void draw_tab(HDC dc, int index, RECT r) {
    WCHAR title[512] = L"", *name = title;
    TCITEMW ti = { .mask=TCIF_TEXT, .pszText=title, .cchTextMax=ARRAYSIZE(title) };
    TabCtrl_GetItem(tabs,index,&ti);
    Colors c = colors();
    int active = index == TabCtrl_GetCurSel(tabs), hot = index == tab_hot;
    COLORREF back = active ? prefs_colors(c).page : hot ? mix(c.ink,c.strip,6) : c.strip;
    COLORREF ink = active ? prefs_colors(c).ink : mix(c.ink,c.strip,hot ? 100 : 68);
    RECT body = {r.left,r.top+px(6),r.right,r.bottom};
    if (active) {
        // Rounded on top only: the lower corners fall outside the control.
        RECT shape = body, line = {r.left+px(6),body.top,r.right-px(6),body.top+px(2)};
        shape.bottom += px(8);
        look_box(dc,shape,back,mix(c.ink,c.strip,16));
        fill(dc,line,c.mark);
    } else if (hot) {
        body.bottom -= px(2);
        look_box(dc,body,back,back);
    }
    int unsaved = *name == '*';
    if (unsaved) name++;
    RECT close = tab_close(r);
    if (hot && tab_hot_close) look_box(dc,close,mix(ink,back,16),mix(ink,back,16));
    look_glyph(dc,close,0xE8BB,8,ink);
    r.left += px(10);
    r.right = close.left - px(4);
    r.top = body.top;
    if (unsaved) {
        RECT dot = {r.right-px(8),close.top,r.right,close.bottom};
        look_glyph(dc,dot,0xE91F,7,active ? c.mark : mix(c.mark,c.strip,75));
        r.right -= px(12);
    }
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,ink);
    DrawTextW(dc,name,-1,&r,DT_NOPREFIX|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
}
static void hover_tab(int index, int close) {
    if (index == tab_hot && close == tab_hot_close) return;
    tab_hot = index;
    tab_hot_close = close;
    InvalidateRect(tabs,NULL,FALSE);
}
static void refresh_status(void) {
    RECT r;
    GetClientRect(frame,&r);
    if (flags&8) r.bottom = px(32);
    else r.top = r.bottom - chrome_bottom();
    InvalidateRect(frame,&r,FALSE);
}

// The rest of the strip acts as a caption for moving the note.
static RECT note_button(int id, int width) {
    int left = id == 10 ? 36 : id == 34 ? 108 : 164;
    int right = id == 10 ? 0 : id == 34 ? 36 : 108;
    return (RECT){width-px(left),0,width-px(right),px(32)};
}
static int note_action(POINT p) {
    RECT r;
    GetClientRect(frame,&r);
    int ids[] = {29,34,10};
    for (int i=0; i<3; i++) {
        RECT button = note_button(ids[i],r.right);
        if (PtInRect(&button,p)) return ids[i];
    }
    return 0;
}
static void paint_note(HDC dc, int width, Colors c) {
    WCHAR caption[512] = L"";
    TCITEMW ti = { .mask=TCIF_TEXT, .pszText=caption, .cchTextMax=ARRAYSIZE(caption) };
    TabCtrl_GetItem(tabs,TabCtrl_GetCurSel(tabs),&ti);
    RECT title = {px(12),0,width-px(168),px(32)};
    DrawTextW(dc,caption,-1,&title,DT_NOPREFIX|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
    int ids[] = {29,34,10};
    const WCHAR *labels[] = { flags&2 ? L"Unpin" : L"Pin", L"Expand", L"\x00d7" };
    for (int i=0; i<3; i++) {
        RECT button = note_button(ids[i],width);
        SetTextColor(dc,i == 0 && (flags&2) ? c.accent : c.ink);
        DrawTextW(dc,labels[i],-1,&button,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    }
}
static void paint_frame(void) {
    PAINTSTRUCT ps;
    HDC target = BeginPaint(frame,&ps);
    RECT r, b = ps.rcPaint;
    GetClientRect(frame,&r);
    if (!IsRectEmpty(&b)) {
        HDC dc = CreateCompatibleDC(target);
        HBITMAP buffer = CreateCompatibleBitmap(target,b.right-b.left,b.bottom-b.top);
        int saved = SaveDC(dc);
        SelectObject(dc,buffer);
        SetViewportOrgEx(dc,-b.left,-b.top,NULL);
        Colors c = colors();
        fill(dc,r,c.strip);
        if (flags&8) {
            SelectObject(dc,ui_font);
            SetTextColor(dc,c.ink);
            SetBkMode(dc,TRANSPARENT);
            paint_note(dc,r.right,c);
        } else chrome_paint(dc,r,c);
        BitBlt(target,b.left,b.top,b.right-b.left,b.bottom-b.top,dc,b.left,b.top,SRCCOPY);
        RestoreDC(dc,saved);
        DeleteObject(buffer);
        DeleteDC(dc);
    }
    EndPaint(frame,&ps);
}
static void layout(void) {
    RECT r;
    GetClientRect(frame,&r);
    int sticky = flags&8, split = preview && !sticky;
    RECT room = chrome_strip();
    chrome.pad = sticky || background_active() ? 0 : px(8);
    int h = chrome_top()+chrome.pad, bar = find_height(r.right);
    int height = max(0,r.bottom-h-bar-chrome_bottom());
    int width = split ? r.right/2 : r.right;
    ShowWindow(tabs,sticky ? SW_HIDE : SW_SHOWNA);
    if (!sticky) {
        int space = room.right-room.left, used = 0;
        RECT first, last;
        TabCtrl_SetItemSize(tabs,max(px(84),min(px(170),(space-px(4))/max(1,count)-px(11))),px(32));
        if (count && TabCtrl_GetItemRect(tabs,0,&first) && TabCtrl_GetItemRect(tabs,count-1,&last))
            used = min(space,last.right-first.left+px(12));
        MoveWindow(tabs,room.left,0,used,px(36),TRUE);
        chrome_put(ChromeAdd,room.left+used-px(5),px(4),room.left+used+px(23),px(32),L"");
        chrome.strip = chrome.n;
    }
    chrome_status();
    if (editor) MoveWindow(editor,0,h,width,height,TRUE);
    if (preview) {
        if (split) MoveWindow(preview,width+1,h,max(0,r.right-width-1),height,TRUE);
        ShowWindow(preview,split ? SW_SHOWNA : SW_HIDE);
        web_bounds(split ? preview : NULL);
    }
    if (bar) MoveWindow(search_window,0,h+height,r.right,bar,TRUE);
    CheckMenuItem(menu_bar,35,preview ? MF_CHECKED : MF_UNCHECKED);
    InvalidateRect(frame,NULL,FALSE);
}

static void change_window_mode(int sticky) {
    if (sticky) {
        normal_position.length = sizeof normal_position;
        GetWindowPlacement(frame,&normal_position);
        if (IsZoomed(frame)) ShowWindow(frame,SW_RESTORE);
        RECT r;
        GetWindowRect(frame,&r);
        MONITORINFO monitor = { .cbSize=sizeof monitor };
        GetMonitorInfoW(MonitorFromWindow(frame,MONITOR_DEFAULTTONEAREST),&monitor);
        RECT work = monitor.rcWork;
        int w = px(376), h = px(312);
        SetWindowLongPtrW(frame,GWL_STYLE,(GetWindowLongPtrW(frame,GWL_STYLE)&~WS_OVERLAPPEDWINDOW)|WS_POPUP);
        SetWindowPos(frame,NULL,max(work.left,min(r.left,work.right-w)),max(work.top,min(r.top,work.bottom-h)),
                     w,h,SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);
    } else {
        SetWindowLongPtrW(frame,GWL_STYLE,(GetWindowLongPtrW(frame,GWL_STYLE)&~WS_POPUP)|WS_OVERLAPPEDWINDOW);
        SetWindowPos(frame,NULL,0,0,0,0,SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOSIZE|SWP_NOMOVE|SWP_FRAMECHANGED);
        if (hidden) normal_position.showCmd = SW_HIDE;
        else if (normal_position.showCmd == SW_HIDE) normal_position.showCmd = SW_SHOWNORMAL;
        SetWindowPlacement(frame,&normal_position);
    }
    if (editor && !hidden) SetFocus(editor);
}
static void apply_style(HWND edit, int change_font) {
    look_control(edit);
    Colors c = prefs_colors(colors());
    CHARFORMAT2W f = { .cbSize=sizeof f, .dwMask=CFM_COLOR|CFM_FACE|CFM_SIZE,
                       .crTextColor=c.ink, .yHeight=(flags&4 ? 340 : prefs.points*20) };
    // Keep per-script fallback fonts when switching colors or wrap.
    if (!change_font) f.dwMask = CFM_COLOR;
    wcscpy_s(f.szFaceName,LF_FACESIZE,flags&4 ? L"Segoe Print" : prefs.face);
    suppress_change++;
    if (editor == edit) SendMessageW(edit,WM_SETREDRAW,FALSE,0);
    SendMessageW(edit,EM_SETBKGNDCOLOR,0,c.page);
    SendMessageW(edit,EM_SETCHARFORMAT,SCF_ALL,(LPARAM)&f);
    SendMessageW(edit,EM_SETTARGETDEVICE,0,flags&1 ? 0 : 1);
    SendMessageW(edit,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(px(flags&4 ? 44 : 16),px(12)));
    SendMessageW(edit,EM_SETZOOM,zoom,100);
    if (editor == edit) SendMessageW(edit,WM_SETREDRAW,TRUE,0);
    InvalidateRect(edit,NULL,TRUE);
    suppress_change--;
}
void np_style(uint64_t t, uint64_t z, uint64_t options) {
    int next = t < 7 ? (int)t : t == 7 && look_system_dark();
    int restyle = theme != next || ((flags ^ options) & 5);
    int change_font = (flags ^ options)&4;
    int toggle_note = (flags ^ options)&8;
    theme = next;
    theme_choice = (int)min(t,7);
    zoom = z >= 50 && z <= 300 ? (int)z : 100;
    flags = (int)options;
    if (toggle_note) change_window_mode(flags&8);
    for (int i=0; i<count; i++) {
        if (restyle) apply_style(edits[i],change_font);
        else SendMessageW(edits[i],EM_SETZOOM,zoom,100);
    }
    SetWindowPos(frame,flags&2 ? HWND_TOPMOST : HWND_NOTOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
    HMENU m = menu_bar;
    int chosen_theme = theme_choice == 7 ? 36 : 20+theme;
    for (int id=20; id<=26; id++) CheckMenuItem(m,id,MF_UNCHECKED);
    CheckMenuItem(m,36,MF_UNCHECKED);
    CheckMenuRadioItem(m,chosen_theme,chosen_theme,chosen_theme,MF_BYCOMMAND);
    if (restyle) {
        look_app(frame);
        if (preview) look_control(preview);
        if (chrome.tips) look_control(chrome.tips);
        if (search_window) RedrawWindow(search_window,NULL,NULL,RDW_INVALIDATE|RDW_ALLCHILDREN);
    }
    CheckMenuItem(m,28,flags&1 ? MF_CHECKED : MF_UNCHECKED);
    CheckMenuItem(m,29,flags&2 ? MF_CHECKED : MF_UNCHECKED);
    CheckMenuItem(m,33,flags&4 ? MF_CHECKED : MF_UNCHECKED);
    CheckMenuItem(m,34,flags&8 ? MF_CHECKED : MF_UNCHECKED);
    layout();
    InvalidateRect(tabs,NULL,TRUE);
    refresh_status();
}

// The arrows Windows adds when the tabs overflow, in the theme's colors.
static LRESULT CALLBACK tab_arrows(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR data) {
    (void)data;
    if (msg == WM_NCDESTROY) RemoveWindowSubclass(hwnd,tab_arrows,id);
    if (msg == WM_ERASEBKGND) return 1;
    if (msg != WM_PAINT) return DefSubclassProc(hwnd,msg,wp,lp);
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd,&ps);
    Colors c = colors();
    RECT r, half;
    GetClientRect(hwnd,&r);
    fill(dc,r,c.strip);
    half = r;
    half.right = r.right/2;
    look_glyph(dc,half,0xE76B,10,mix(c.ink,c.strip,72));
    half.left = half.right;
    half.right = r.right;
    look_glyph(dc,half,0xE76C,10,mix(c.ink,c.strip,72));
    EndPaint(hwnd,&ps);
    return 0;
}

static LRESULT CALLBACK child_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp,
                                   UINT_PTR id, DWORD_PTR data) {
    if (hwnd != tabs && multi_message(hwnd,msg,wp,lp)) return 0;
    if (hwnd==editor && msg==WM_PAINT) {
        // The overlays below assume every pixel is freshly drawn text.
        if (find_active(hwnd)) InvalidateRect(hwnd,NULL,FALSE);
        LRESULT result=DefSubclassProc(hwnd,msg,wp,lp);
        syntax_paint(hwnd);
        background_paint(hwnd);
        find_paint(hwnd,prefs_colors(colors()));
        multi_paint(hwnd);
        return result;
    }
    if (hwnd==editor && background_active() && (msg==WM_VSCROLL || msg==WM_HSCROLL ||
        msg==WM_MOUSEWHEEL || msg==WM_KEYDOWN)) InvalidateRect(hwnd,NULL,FALSE);
    if (msg == WM_DROPFILES) return SendMessageW(frame,msg,wp,lp);
    if (msg == WM_MOUSEWHEEL && (GET_KEYSTATE_WPARAM(wp) & MK_CONTROL)) {
        pending = GET_WHEEL_DELTA_WPARAM(wp)>0 ? 30 : 31;
        return 0;
    }
    if (hwnd == tabs) {
        static int held=-1;
        if (msg==WM_CAPTURECHANGED || msg==WM_CANCELMODE) held=-1;
        if (msg==WM_LBUTTONUP && held>=0) {
            int tab=held;
            held=-1;
            if (GetCapture()==tabs) ReleaseCapture();
            RECT area;
            GetWindowRect(frame,&area);
            InflateRect(&area,px(5),px(5));
            POINT pt={(short)LOWORD(lp),(short)HIWORD(lp)};
            ClientToScreen(tabs,&pt);
            if (tab==TabCtrl_GetCurSel(tabs) && !PtInRect(&area,pt)) pending=17;
            return 0;
        }
        // Draw the full item rectangles so Windows' raised button borders
        // don't surround the selected tab in dark themes.
        if (msg == WM_PAINT || msg == WM_PRINTCLIENT) {
            PAINTSTRUCT ps;
            HDC target = msg == WM_PAINT ? BeginPaint(hwnd,&ps) : (HDC)wp;
            RECT bounds, r;
            GetClientRect(hwnd,&bounds);
            HDC dc = CreateCompatibleDC(target);
            HBITMAP buffer = CreateCompatibleBitmap(target,max(1,bounds.right),max(1,bounds.bottom));
            int saved = SaveDC(dc);
            SelectObject(dc,buffer);
            Colors c = colors();
            fill(dc,bounds,c.strip);
            r = (RECT){0,px(36)-1,bounds.right,px(36)};
            fill(dc,r,mix(c.ink,c.strip,14));
            SelectObject(dc,look_font());
            for (int i=0; i<count; i++) {
                if (!TabCtrl_GetItemRect(hwnd,i,&r) || r.right <= 0) continue;
                if (r.left >= bounds.right) break;
                r.top = 0;
                r.bottom = bounds.bottom;
                draw_tab(dc,i,r);
            }
            BitBlt(target,0,0,bounds.right,bounds.bottom,dc,0,0,SRCCOPY);
            RestoreDC(dc,saved);
            DeleteObject(buffer);
            DeleteDC(dc);
            if (msg == WM_PAINT) EndPaint(hwnd,&ps);
            return 0;
        }
        if (msg == WM_ERASEBKGND) return 1;
        if (msg == WM_PARENTNOTIFY && LOWORD(wp) == WM_CREATE) SetWindowSubclass((HWND)lp,tab_arrows,4,0);
        if (msg == WM_NCHITTEST) {
            // Bare strip belongs to the frame, which moves or resizes the window.
            POINT p = {(short)LOWORD(lp),(short)HIWORD(lp)};
            ScreenToClient(tabs,&p);
            return tab_at(p) < 0 || (p.y < px(4) && !IsZoomed(frame)) ? HTTRANSPARENT : HTCLIENT;
        }
        if (msg == WM_MOUSELEAVE) hover_tab(-1,0);
        if (msg == WM_MOUSEMOVE) {
            POINT p = {(short)LOWORD(lp),(short)HIWORD(lp)};
            int i = tab_at(p);
            RECT r;
            if (tab_hot < 0) {
                TRACKMOUSEEVENT track = {sizeof track,TME_LEAVE,tabs,0};
                TrackMouseEvent(&track);
            }
            hover_tab(i,i >= 0 && TabCtrl_GetItemRect(tabs,i,&r) && p.x >= r.right-px(26));
        }
        if (msg == WM_LBUTTONDOWN || msg == WM_MBUTTONDOWN) {
            POINT p = {(short)LOWORD(lp),(short)HIWORD(lp)};
            int i = tab_at(p);
            RECT r;
            if (i >= 0 && TabCtrl_GetItemRect(tabs,i,&r)) {
                if (msg == WM_MBUTTONDOWN) {
                    if (i != TabCtrl_GetCurSel(tabs)) pending = 1000+i;
                    PostMessageW(frame,WM_COMMAND,6,0);
                    return 0;
                }
                if (p.x >= r.right-px(26)) {
                    if (i != TabCtrl_GetCurSel(tabs)) pending = 1000+i;
                    PostMessageW(frame,WM_COMMAND,6,0);
                    return 0;
                }
                held=i;
                SetCapture(tabs);
                if (i!=TabCtrl_GetCurSel(tabs)) pending=1000+i;
                return 0;
            }
        }
    } else if (msg == WM_CONTEXTMENU) {
        POINT p = { (short)LOWORD(lp),(short)HIWORD(lp) };
        if (p.x == -1 && p.y == -1) {
            GetCaretPos(&p);
            ClientToScreen(hwnd,&p);
        }
        TrackPopupMenu(GetSubMenu(menu_bar,1),TPM_RIGHTBUTTON,p.x,p.y,0,frame,NULL);
        return 0;
    }
    return DefSubclassProc(hwnd,msg,wp,lp);
}

static LRESULT text_length(HWND hwnd) {
    GETTEXTLENGTHEX spec = { GTL_PRECISE|GTL_NUMCHARS,1200 };
    return SendMessageW(hwnd,EM_GETTEXTLENGTHEX,(WPARAM)&spec,0);
}

// WM_SETTEXT can spend quadratic time assigning fonts in a large document
// with alternating scripts. Let RichEdit consume bounded UTF-16 chunks
// instead. EM_STREAMIN calls us synchronously while Blood owns the buffer.
typedef struct {
    const WCHAR *next;
    size_t left;
} TextSource;

static DWORD CALLBACK read_text(DWORD_PTR cookie, BYTE *out, LONG capacity, LONG *written) {
    TextSource *src = (TextSource *)cookie;
    *written = 0;
    if (!src->left) return 0;
    if (capacity < (LONG)sizeof(WCHAR)) return ERROR_INSUFFICIENT_BUFFER;
    size_t n = min(src->left, (size_t)capacity / sizeof(WCHAR));
    if (n < src->left && IS_HIGH_SURROGATE(src->next[n-1])) n--;
    if (!n) return ERROR_INSUFFICIENT_BUFFER;
    *written = (LONG)(n * sizeof(WCHAR));
    memcpy(out, src->next, *written);
    src->next += n;
    src->left -= n;
    return 0;
}

static int load_text(HWND edit, const WCHAR *text, size_t units) {
    if (!units) return 1;
    TextSource source = {text, units};
    EDITSTREAM stream = {.dwCookie=(DWORD_PTR)&source, .pfnCallback=read_text};
    SendMessageW(edit, EM_STREAMIN, SF_TEXT|SF_UNICODE, (LPARAM)&stream);
    return !stream.dwError && !source.left && text_length(edit) == (LRESULT)units;
}
int np_add(const WCHAR *text, size_t len) {
    if (count >= 64000 || !len || len > INT_MAX) return 0;
    HWND *grown = realloc(edits,(count+1)*sizeof *edits);
    if (!grown) return 0;
    edits = grown;
    HWND h = CreateWindowExW(WS_EX_ACCEPTFILES,MSFTEDIT_CLASS,L"",
        WS_CHILD|WS_VSCROLL|WS_HSCROLL|ES_MULTILINE|ES_AUTOVSCROLL|ES_AUTOHSCROLL|ES_NOHIDESEL|ES_WANTRETURN,
        0,0,0,0,frame,NULL,instance,NULL);
    if (!h) return 0;
    SendMessageW(h,EM_SETTEXTMODE,TM_PLAINTEXT|TM_MULTILEVELUNDO|TM_MULTICODEPAGE,0);
    SendMessageW(h,EM_EXLIMITTEXT,0,INT_MAX-1);
    apply_style(h,1);
    if (!load_text(h,text,len-1)) {
        DestroyWindow(h);
        return 0;
    }
    SendMessageW(h,EM_EMPTYUNDOBUFFER,0,0);
    SendMessageW(h,EM_SETEVENTMASK,0,ENM_CHANGE|ENM_SELCHANGE);
    SetWindowSubclass(h,child_proc,1,0);
    TCITEMW ti = { .mask=TCIF_TEXT, .pszText=L"Untitled" };
    if (TabCtrl_InsertItem(tabs,count,&ti)<0) {
        DestroyWindow(h);
        return 0;
    }
    edits[count++] = h;
    return 1;
}
void np_select(uint64_t index) {
    if (index >= (uint64_t)count) return;
    if (editor && editor != edits[index]) ShowWindow(editor,SW_HIDE);
    if (editor != edits[index]) multi_clear();
    editor = edits[index];
    TabCtrl_SetCurSel(tabs,(int)index);
    layout();
    ShowWindow(editor,SW_SHOW);
    if (!hidden && !find_focus()) SetFocus(editor);
    InvalidateRect(tabs,NULL,FALSE);
    if (search_window && find.edit != editor) {
        // Matches, limits and notes all belonged to the previous tab.
        search_limited = find.note = 0;
        search_origin = NULL;
        find.origin = 0;
        InvalidateRect(search_window,NULL,FALSE);
        InvalidateRect(find_item(FindScope),NULL,FALSE);
        find_update();
    }
}
void np_remove(uint64_t index) {
    if (index >= (uint64_t)count) return;
    if (editor == edits[index]) { multi_clear(); editor = NULL; }
    search_changed(edits[index]);
    clear_path(edits[index]);
    DestroyWindow(edits[index]);
    TabCtrl_DeleteItem(tabs,(int)index);
    count--;
    memmove(edits+index,edits+index+1,(count-index)*sizeof *edits);
}
void np_label(uint64_t index, const WCHAR *caption, size_t len, const WCHAR *info, size_t n) {
    if (index >= (uint64_t)count || !len || !n) return;
    TCITEMW ti = { .mask=TCIF_TEXT, .pszText=(WCHAR*)caption };
    TabCtrl_SetItem(tabs,(int)index,&ti);
    if (edits[index] != editor) return;
    WCHAR title[512];
    _snwprintf_s(title,ARRAYSIZE(title),_TRUNCATE,L"%ls  -  Notepad Blood",caption);
    SetWindowTextW(frame,title);
    // Encoding, line ending and zoom, separated by tabs.
    for (int i=0; i<ARRAYSIZE(chrome.info); i++) {
        size_t part = wcscspn(info,L"\t");
        wcsncpy_s(chrome.info[i],ARRAYSIZE(chrome.info[i]),info,min(part,ARRAYSIZE(chrome.info[i])-1));
        info += part+(info[part] != 0);
    }
    chrome_status();
    refresh_status();
}

uint64_t np_length(int mode) {
    if (mode == 2) return wcslen(chosen);
    if (mode == 1) {
        CHARRANGE r;
        SendMessageW(editor,EM_EXGETSEL,0,(LPARAM)&r);
        if (r.cpMax != r.cpMin) return r.cpMax-r.cpMin;
        SendMessageW(editor,EM_SETSEL,0,-1);
    }
    LRESULT n = text_length(editor);
    return n > 0 ? n : 0;
}
uint64_t np_copy(int mode, WCHAR *buf, size_t capacity) {
    if (!capacity || capacity > MAXDWORD/sizeof *buf) return capacity;
    if (mode == 2) {
        if (wcslen(chosen) >= capacity || wcscpy_s(buf,capacity,chosen)) return capacity;
        return wcslen(buf);
    }
    GETTEXTEX spec = { (DWORD)(capacity*sizeof *buf),mode==1 ? GT_SELECTION : GT_DEFAULT,1200 };
    LRESULT n = SendMessageW(editor,EM_GETTEXTEX,(WPARAM)&spec,(LPARAM)buf);
    // Never let Blood treat a partial read as a complete document.
    return n == (LRESULT)(capacity-1) ? (uint64_t)n : capacity;
}
void np_insert(const WCHAR *text, size_t len) {
    if (len) SendMessageW(editor,EM_REPLACESEL,TRUE,(LPARAM)text);
}
void np_replace(const WCHAR *text, size_t len) {
    // Blood already owns the merge result. Save All may switch back to
    // another tab before the next event, so don't mark that tab dirty.
    suppress_change++;
    SendMessageW(editor,EM_SETSEL,0,-1);
    np_insert(text,len);
    suppress_change--;
}
int np_dialog(int mode, const WCHAR *text, size_t len) {
    if (hidden || !len) return IDCANCEL;
    UINT type = mode == 0 ? MB_ICONERROR : MB_ICONQUESTION|(mode == 1 ? MB_YESNO|MB_DEFBUTTON2 : MB_YESNOCANCEL);
    return MessageBoxW(frame,text,L"Notepad Blood",type);
}
uint64_t np_fullpath(const WCHAR *text, size_t len, WCHAR *buf, size_t capacity) {
    if (!len || !capacity || capacity > MAXDWORD) return 0;
    DWORD n = GetFullPathNameW(text,(DWORD)capacity,buf,NULL);
    return n < capacity ? n : 0;
}
int np_choose(int save) {
    if (hidden) return 0;
    chosen[0] = 0;
    OPENFILENAMEW file = { .lStructSize=sizeof file, .hwndOwner=frame,
        .lpstrFilter=L"All files\0*.*\0Text documents\0*.txt\0Markdown\0*.md\0",
        .lpstrFile=chosen, .nMaxFile=ARRAYSIZE(chosen),
        .Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|OFN_HIDEREADONLY|
               (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST) };
    return save ? GetSaveFileNameW(&file) : GetOpenFileNameW(&file);
}

static void recent_save(void) {
    WCHAR list[48];
    swprintf(list,ARRAYSIZE(list),L"%d %d %d",search_recent[0],search_recent[1],search_recent[2]);
    pref_write(L"Palette",L"Recent",list);
    search_recent_changed = 0;
}
static void recent_load(void) {
    WCHAR list[48];
    if (!*pref_file || !GetPrivateProfileStringW(L"Palette",L"Recent",L"",list,ARRAYSIZE(list),pref_file)) return;
    swscanf_s(list,L"%d %d %d",&search_recent[0],&search_recent[1],&search_recent[2]);
}

static void dispatch_command(int cmd) {
    if (cmd==27) cmd = look_dark() ? 20 : 21;
    if (cmd==132) { background_dialog(); layout(); return; }
    if (cmd==133) {
        chrome.bar = !chrome.bar;
        CheckMenuItem(menu_bar,133,chrome.bar ? MF_CHECKED : MF_UNCHECKED);
        pref_write(L"Window",L"MenuBar",chrome.bar ? L"1" : L"0");
        layout();
        return;
    }
    if (cmd==18 || cmd==19) { update_command(cmd); return; }
    if (cmd==130 || cmd==131) { preferences_dialog(cmd); return; }
    if (cmd >= 100 && cmd <= 116 && search_command(cmd)) {
        if (search_recent_changed) recent_save();
        return;
    }
    HWND target = find_focus() ? find_focus() : preview && GetFocus()==preview ? preview : editor;
    if (cmd >= 70 && cmd <= 75) {
        static const UINT msgs[] = { EM_UNDO,EM_REDO,WM_CUT,WM_COPY,WM_PASTE,WM_CLEAR };
        SendMessageW(target,msgs[cmd-70],0,0);
    } else if (cmd == 76) SendMessageW(target,EM_SETSEL,0,-1);
    else if (cmd == 77) {
        WCHAR stamp[96];
        int n = GetTimeFormatW(LOCALE_USER_DEFAULT,TIME_NOSECONDS,NULL,NULL,stamp,48);
        if (n > 0) {
            stamp[n-1] = L' ';
            if (GetDateFormatW(LOCALE_USER_DEFAULT,DATE_SHORTDATE,NULL,NULL,stamp+n,48))
                np_insert(stamp,wcslen(stamp)+1);
        }
    } else pending = cmd == 10 ? 0 : cmd;
}
static LRESULT CALLBACK frame_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    LRESULT result;
    if (chrome_message(hwnd,msg,wp,lp,&result)) return result;
    switch (msg) {
    case WM_SETTINGCHANGE:
        if (theme_choice==7 && lp && !wcscmp((const WCHAR*)lp,L"ImmersiveColorSet") && theme!=look_system_dark()) {
            np_style(7,zoom,flags);
            if (preview && pending<0) pending=92;
        }
        break;
    case WM_SETCURSOR:
        // A click on the disabled window behind a quick picker closes it.
        if (search_palette && (short)LOWORD(lp)==HTERROR && HIWORD(lp)==WM_LBUTTONDOWN)
            PostMessageW(search_palette,WM_CLOSE,0,0);
        break;
    case WM_ACTIVATE:
        if (LOWORD(wp)==WA_INACTIVE) last_focus = find_focus();
        break;
    case WM_CLOSE: pending=0; return 0;
    case WM_NCHITTEST:
        if (flags&8) {
            POINT p = {(short)LOWORD(lp),(short)HIWORD(lp)};
            ScreenToClient(hwnd,&p);
            if (p.y >= 0 && p.y < px(32) && !note_action(p)) return HTCAPTION;
        }
        break;
    case WM_NCRBUTTONUP:
        if ((flags&8) && wp==HTCAPTION) { background_dialog(); return 0; }
        break;
    case WM_NCLBUTTONDBLCLK:
        if ((flags&8) && wp == HTCAPTION) { pending=34; return 0; }
        break;
    case WM_LBUTTONDOWN:
        if (flags&8) {
            int cmd = note_action((POINT){(short)LOWORD(lp),(short)HIWORD(lp)});
            if (cmd) dispatch_command(cmd);
        }
        return 0;
    case WM_COMMAND:
        if ((HWND)lp == editor && lp) {
            if (HIWORD(wp)==EN_CHANGE) search_changed(editor);
            if (HIWORD(wp)==EN_CHANGE && !suppress_change) {
                syntax_changed(editor);
                if (background_active()) InvalidateRect(editor,NULL,FALSE);
                changed=1;
                if (preview) SetTimer(frame,2,200,NULL);
            }
        } else if (!lp) dispatch_command(LOWORD(wp));
        return 0;
    case WM_NOTIFY: {
        NMHDR *note = (NMHDR*)lp;
        if (note->hwndFrom == tabs && note->code == TCN_SELCHANGE)
            pending = 1000 + TabCtrl_GetCurSel(tabs);
        if (note->hwndFrom == editor && note->code == EN_SELCHANGE) { refresh_status(); find_show(); }
        return 0;
    }
    case WM_APP+218: updates_ready(); return 0;
    case WM_TIMER:
        if (wp==3 && pending<0) pending=154;
        if (wp==1 && pending<0) pending=91;
        if (wp==2) {
            KillTimer(hwnd,2);
            if (preview && pending<0) pending=92;
        }
        return 0;
    case WM_DROPFILES:
        if (drop) DragFinish(drop);
        drop=(HDROP)wp;
        drop_index=0;
        return 0;
    case WM_SIZE: if (tabs) layout(); return 0;
    case WM_SETFOCUS: if (last_focus && find_item(GetDlgCtrlID(last_focus))==last_focus) SetFocus(last_focus);
        else if (editor) SetFocus(editor);
        return 0;
    case WM_PAINT: paint_frame(); return 0;
    case WM_ERASEBKGND: return 1;
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}

int np_next(void) {
    if (!hidden && !IsWindowVisible(frame)) {
        ShowWindow(frame,SW_SHOW);
        SetFocus(editor);
    }
    MSG msg;
    for (;;) {
        if (changed) { changed=0; return 90; }
        if (pending >= 0) {
            int cmd = pending;
            pending = -1;
            return cmd;
        }
        if (drop) {
            if (drop_index < DragQueryFileW(drop,UINT_MAX,NULL,0)) {
                UINT n = DragQueryFileW(drop,drop_index,NULL,0);
                if (n && n < ARRAYSIZE(chosen) && DragQueryFileW(drop,drop_index,chosen,ARRAYSIZE(chosen)) == n) {
                    drop_index++;
                    return 11;
                }
                drop_index++;
                continue;
            }
            DragFinish(drop);
            drop = NULL;
        }
        if (hidden) return 0;
        if (GetMessageW(&msg,NULL,0,0)<=0) return 0;
        // Releasing Alt after an Alt+click must not open the menu.
        if (msg.message==WM_SYSKEYDOWN && msg.wParam==VK_MENU && !(msg.lParam&(1<<30))) chrome.clicked = 0;
        if (msg.message==WM_LBUTTONDOWN || msg.message==WM_MOUSEWHEEL) chrome.clicked = 1;
        if (search_translate(&msg)) continue;
        int cmd = preferences_shortcut(&msg);
        // The search fields handle their own clipboard and undo keys.
        if (cmd>=70 && cmd<=76 && find_focus()) cmd = 0;
        if (cmd) SendMessageW(frame,WM_COMMAND,cmd,0);
        else {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
}

void np_finish(void) {
    multi_clear();
    if (search_window) DestroyWindow(search_window);
    web_finish();
    tracker_finish();
    background_finish();
    preview_finish();
    preview = NULL;
    if (drop) DragFinish(drop);
    drop = NULL;
    for (int i=0; i<count; i++) clear_path(edits[i]);
    if (frame) DestroyWindow(frame);
    if (menu_bar && IsMenu(menu_bar)) DestroyMenu(menu_bar);
    menu_bar = NULL;
    frame = tabs = editor = NULL;
    UnregisterClassW(frame_class,instance);
    free(edits);
    edits = NULL;
    count = 0;
    if (ui_font) DeleteObject(ui_font);
    ui_font = NULL;
    if (rich) FreeLibrary(rich);
    rich = NULL;
    look_finish();
    if (chrome.icon) DestroyIcon(chrome.icon);
    memset(&chrome,0,sizeof chrome);
    if (session_lock) CloseHandle(session_lock);
    session_lock = NULL;
}
int np_start(int hide) {
    hidden = hide;
    instance = GetModuleHandleW(NULL);
    if (!hidden) {
        lock_name(mutex_name,slot);
        session_lock = CreateMutexW(NULL,FALSE,mutex_name);
        if (!session_lock || GetLastError()==ERROR_ALREADY_EXISTS) {
            HWND previous = slot ? NULL : FindWindowW(frame_class,NULL);
            if (previous) {
                if (IsIconic(previous)) ShowWindow(previous,SW_RESTORE);
                SetForegroundWindow(previous);
            }
            if (session_lock) CloseHandle(session_lock);
            session_lock = NULL;
            return 0;
        }
        SetProcessDPIAware();
    }
    pending = -1;
    changed = theme = theme_choice = flags = 0;
    zoom = 100;
    HDC screen = GetDC(NULL);
    dpi = GetDeviceCaps(screen,LOGPIXELSX);
    ReleaseDC(NULL,screen);
    rich = LoadLibraryExW(L"msftedit.dll",NULL,LOAD_LIBRARY_SEARCH_SYSTEM32);
    INITCOMMONCONTROLSEX controls = {sizeof controls,ICC_TAB_CLASSES|ICC_BAR_CLASSES};
    // Version 5 controls, without our manifest, do not know this class.
    InitCommonControlsEx(&(INITCOMMONCONTROLSEX){sizeof controls,ICC_STANDARD_CLASSES});
    if (!rich || !InitCommonControlsEx(&controls)) goto fail;
    WNDCLASSW wc = { .lpfnWndProc=frame_proc, .hInstance=instance, .lpszClassName=frame_class,
        .hCursor=LoadCursorW(NULL,IDC_ARROW),
        .hIcon=LoadImageW(instance,MAKEINTRESOURCEW(1),IMAGE_ICON,0,0,LR_DEFAULTSIZE|LR_SHARED) };
    if (!wc.hIcon) wc.hIcon = LoadIconW(NULL,IDI_APPLICATION);
    if (!RegisterClassW(&wc)) goto fail;
    frame = CreateWindowExW(WS_EX_ACCEPTFILES,frame_class,L"Notepad Blood",
        WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,
        min(px(1040),GetSystemMetrics(SM_CXSCREEN)*9/10),min(px(740),GetSystemMetrics(SM_CYSCREEN)*9/10),
        NULL,NULL,instance,NULL);
    if (!frame) goto fail;
    look_start();
    menu_bar = build_menu();
    preferences_init();
    recent_load();
    background_init();
    chrome.bar = *pref_file && GetPrivateProfileIntW(L"Window",L"MenuBar",0,pref_file);
    CheckMenuItem(menu_bar,133,chrome.bar ? MF_CHECKED : MF_UNCHECKED);
    chrome.icon = LoadImageW(instance,MAKEINTRESOURCEW(1),IMAGE_ICON,px(16),px(16),0);
    // Windows reserved room for a caption before the frame could decline it.
    SetWindowPos(frame,NULL,0,0,0,0,SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOSIZE|SWP_NOMOVE|SWP_FRAMECHANGED);
    tabs = CreateWindowExW(0,WC_TABCONTROLW,L"",WS_CHILD|WS_VISIBLE|WS_CLIPCHILDREN|TCS_FOCUSNEVER|TCS_FIXEDWIDTH|
        TCS_BUTTONS|TCS_FLATBUTTONS,0,0,0,0,frame,NULL,instance,NULL);
    if (!tabs) goto fail;
    SetWindowSubclass(tabs,child_proc,1,0);
    ui_font = CreateFontW(-px(14),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
    SendMessageW(tabs,WM_SETFONT,(WPARAM)ui_font,FALSE);
    layout();
    if (!hidden) SetTimer(frame,3,60000,NULL);
    if (!hidden && !SetTimer(frame,1,3000,NULL)) goto fail;
    updates_start();
    return 1;
fail:
    if (!hidden) MessageBoxW(NULL,L"Could not initialize the Windows editor.",L"Notepad Blood",MB_ICONERROR);
    np_finish();
    return 0;
}

#include "preview.h"
#include "trackers.h"
