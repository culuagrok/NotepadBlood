#pragma once
#include <commctrl.h>
#include <wchar.h>

// One place for the colors and the window chrome. Everything here is optional
// decoration: when Windows lacks a call, the control keeps its stock look.
typedef struct { COLORREF page, ink, strip, accent; } Colors;
#define HEX(c) RGB((0x##c >> 16), (0x##c >> 8), 0x##c)
static const Colors palettes[] = {
    { HEX(ffffff), HEX(1b2839), HEX(edf1f7), HEX(226ad4) },
    { HEX(202124), HEX(e6e9ed), HEX(303236), HEX(80b4ff) },
    { HEX(fff4d6), HEX(493821), HEX(efdfbc), HEX(99541f) },
    { HEX(eafff4), HEX(153b31), HEX(d3f3e3), HEX(007954) },
    { HEX(353535), HEX(f4f4f4), HEX(262626), HEX(80d0da) },
    { HEX(101a32), HEX(dfeaff), HEX(202d49), HEX(89afff) },
    { HEX(312521), HEX(f7dfc5), HEX(483731), HEX(ffbf87) },
    { HEX(fffae8), HEX(353582), HEX(f3eaca), HEX(984060) }
};
static Colors colors(void) { return palettes[(flags & 4) ? 7 : theme]; }
static int px(int n) { return MulDiv(n, dpi, 96); }

// Percent of a laid over b.
static COLORREF mix(COLORREF a, COLORREF b, int percent) {
#define MIX(get) (BYTE)((get(a)*percent + get(b)*(100-percent))/100)
    return RGB(MIX(GetRValue),MIX(GetGValue),MIX(GetBValue));
#undef MIX
}
static int bright(COLORREF c) {
    return GetRValue(c)*299 + GetGValue(c)*587 + GetBValue(c)*114 > 140000;
}
static int look_dark(void) { return !bright(colors().strip); }

static struct {
    HRESULT (WINAPI *attribute)(HWND,DWORD,LPCVOID,DWORD);
    HRESULT (WINAPI *theme)(HWND,LPCWSTR,LPCWSTR);
    // Undocumented uxtheme exports for dark popup menus and scroll bars.
    int (WINAPI *mode)(int);
    void (WINAPI *flush)(void);
    BOOL (WINAPI *allow)(HWND,BOOL);
    HHOOK hook;
    HFONT font, menu;
} look;

static HFONT look_font(void) {
    if (!look.font) {
        NONCLIENTMETRICSW m = {.cbSize=sizeof m};
        SystemParametersInfoW(SPI_GETNONCLIENTMETRICS,sizeof m,&m,0);
        look.font = CreateFontIndirectW(&m.lfMessageFont);
        look.menu = CreateFontIndirectW(&m.lfMenuFont);
    }
    return look.font ? look.font : GetStockObject(DEFAULT_GUI_FONT);
}

static int look_system_dark(void) {
    DWORD light = 1, size = sizeof light;
    RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"AppsUseLightTheme",RRF_RT_REG_DWORD,NULL,&light,&size);
    return !light;
}

static void look_fill(HDC dc, RECT r, COLORREF color) {
    SetDCBrushColor(dc,color);
    FillRect(dc,&r,GetStockObject(DC_BRUSH));
}

static void look_box(HDC dc, RECT r, COLORREF fill, COLORREF edge) {
    int saved = SaveDC(dc);
    SelectObject(dc,GetStockObject(DC_BRUSH));
    SelectObject(dc,GetStockObject(DC_PEN));
    SetDCBrushColor(dc,fill);
    SetDCPenColor(dc,edge);
    RoundRect(dc,r.left,r.top,r.right,r.bottom,px(6),px(6));
    RestoreDC(dc,saved);
}

enum { LookHot=1, LookPressed=2, LookFocus=4, LookDisabled=8, LookDefault=16, LookOn=32 };
static void look_button(HDC dc, RECT r, const WCHAR *label, int state, UINT format) {
    Colors c = colors();
    COLORREF fill = mix(c.ink,c.strip,state&LookPressed ? 22 : state&LookHot ? 14 : 5);
    COLORREF edge = mix(c.ink,c.strip,24), text = c.ink;
    if (state & LookOn) {
        fill = mix(c.accent,c.strip,state&LookHot ? 38 : 26);
        edge = text = c.accent;
    } else if ((state & LookDefault) && !(state & LookDisabled)) {
        fill = mix(c.accent,c.ink,state&LookPressed ? 75 : state&LookHot ? 88 : 100);
        edge = fill;
        text = bright(fill) ? HEX(10161f) : HEX(ffffff);
    }
    if (state & LookDisabled) text = mix(c.ink,c.strip,42);
    else if (state & LookFocus) edge = state&LookDefault ? c.ink : c.accent;
    look_fill(dc,r,c.strip);
    look_box(dc,r,fill,edge);
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,text);
    DrawTextW(dc,label,-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|format);
}

static void look_check(HDC dc, RECT r, const WCHAR *label, int state, UINT format) {
    Colors c = colors();
    look_fill(dc,r,c.strip);
    int size = px(15), top = (r.top+r.bottom-size)/2;
    RECT box = {r.left+px(1),top,r.left+px(1)+size,top+size};
    int on = state & LookOn;
    look_box(dc,box,on ? c.accent : mix(c.ink,c.page,state&LookHot ? 10 : 0),
             on || (state&LookFocus) ? c.accent : mix(c.ink,c.strip,50));
    if (on) {
        HPEN pen = CreatePen(PS_SOLID,max(1,px(2)),bright(c.accent) ? HEX(10161f) : HEX(ffffff));
        HGDIOBJ old = SelectObject(dc,pen);
        POINT tick[] = {{box.left+px(3),top+px(7)},{box.left+px(6),top+px(10)},{box.left+px(11),top+px(4)}};
        Polyline(dc,tick,3);
        SelectObject(dc,old);
        DeleteObject(pen);
    }
    r.left = box.right+px(7);
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,state&LookDisabled ? mix(c.ink,c.strip,42) : c.ink);
    DrawTextW(dc,label,-1,&r,DT_LEFT|DT_VCENTER|DT_SINGLELINE|format);
}

// Caption and border. The colors need Windows 11; Windows 10 gets light or dark.
static void look_window(HWND h) {
    Colors c = colors();
    BOOL dark = look_dark();
    if (look.allow) look.allow(h,dark);
    if (!look.attribute) return;
    look.attribute(h,20,&dark,sizeof dark);
    look.attribute(h,35,&c.strip,sizeof c.strip);
    look.attribute(h,36,&c.ink,sizeof c.ink);
}

static void look_control(HWND h) {
    WCHAR cls[40] = L"";
    GetClassNameW(h,cls,ARRAYSIZE(cls));
    int dark = look_dark();
    if (look.allow) look.allow(h,dark);
    if (!look.theme) return;
    if (!_wcsicmp(cls,MONTHCAL_CLASSW)) {
        // Only the unthemed calendar honors custom colors.
        Colors c = colors();
        look.theme(h,L"",L"");
        MonthCal_SetColor(h,MCSC_BACKGROUND,c.strip);
        MonthCal_SetColor(h,MCSC_MONTHBK,c.page);
        MonthCal_SetColor(h,MCSC_TEXT,c.ink);
        // The weekday names share the title's background color.
        MonthCal_SetColor(h,MCSC_TITLEBK,c.accent);
        MonthCal_SetColor(h,MCSC_TITLETEXT,bright(c.accent) ? HEX(10161f) : HEX(ffffff));
        MonthCal_SetColor(h,MCSC_TRAILINGTEXT,mix(c.ink,c.page,45));
        return;
    }
    int field = !_wcsicmp(cls,L"COMBOBOX") || !_wcsicmp(cls,L"EDIT");
    look.theme(h,!dark ? NULL : field ? L"DarkMode_CFD" : L"DarkMode_Explorer",NULL);
}

static LRESULT look_brush(HDC dc, COLORREF ink, COLORREF back) {
    SetTextColor(dc,ink);
    SetBkColor(dc,back);
    SetDCBrushColor(dc,back);
    return (LRESULT)GetStockObject(DC_BRUSH);
}

static LRESULT CALLBACK look_dialog_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR data) {
    (void)data;
    Colors c = colors();
    switch (msg) {
    case WM_NCDESTROY: RemoveWindowSubclass(h,look_dialog_proc,id); break;
    case WM_PARENTNOTIFY:
        // Some dialogs activate before they add their controls.
        if (LOWORD(wp) == WM_CREATE) look_control((HWND)lp);
        break;
    case WM_ERASEBKGND: case WM_PRINTCLIENT: {
        RECT r;
        GetClientRect(h,&r);
        look_fill((HDC)wp,r,c.strip);
        return 1;
    }
    case WM_PAINT: {
        // Message boxes would otherwise paint a white panel here.
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h,&ps);
        look_fill(dc,ps.rcPaint,c.strip);
        EndPaint(h,&ps);
        return 0;
    }
    case WM_CTLCOLORDLG: case WM_CTLCOLORBTN: return look_brush((HDC)wp,c.ink,c.strip);
    case WM_CTLCOLORSTATIC: {
        WCHAR cls[16] = L"";
        GetClassNameW((HWND)lp,cls,ARRAYSIZE(cls));
        return look_brush((HDC)wp,c.ink,_wcsicmp(cls,L"EDIT") ? c.strip : mix(c.ink,c.strip,6));
    }
    case WM_CTLCOLOREDIT: case WM_CTLCOLORLISTBOX: return look_brush((HDC)wp,c.ink,c.page);
    case WM_NOTIFY: {
        NMCUSTOMDRAW *draw = (NMCUSTOMDRAW*)lp;
        if (draw->hdr.code != NM_CUSTOMDRAW) break;
        WCHAR cls[16] = L"", label[256] = L"";
        HWND from = draw->hdr.hwndFrom;
        GetClassNameW(from,cls,ARRAYSIZE(cls));
        int kind = (int)GetWindowLongPtrW(from,GWL_STYLE) & BS_TYPEMASK;
        if (_wcsicmp(cls,L"Button") || kind > BS_AUTOCHECKBOX) break;
        if (draw->dwDrawStage != CDDS_PREPAINT) return CDRF_DODEFAULT;
        GetWindowTextW(from,label,ARRAYSIZE(label));
        UINT item = draw->uItemState;
        int state = (item&CDIS_HOT ? LookHot : 0) | (item&CDIS_SELECTED ? LookPressed : 0) |
                    (item&CDIS_FOCUS ? LookFocus : 0) | (IsWindowEnabled(from) ? 0 : LookDisabled);
        UINT format = SendMessageW(from,WM_QUERYUISTATE,0,0) & UISF_HIDEACCEL ? DT_HIDEPREFIX : 0;
        HGDIOBJ old = SelectObject(draw->hdc,(HFONT)SendMessageW(from,WM_GETFONT,0,0));
        if (kind >= BS_CHECKBOX) {
            if (SendMessageW(from,BM_GETCHECK,0,0) == BST_CHECKED) state |= LookOn;
            look_check(draw->hdc,draw->rc,label,state,format);
        } else look_button(draw->hdc,draw->rc,label,state|(kind==BS_DEFPUSHBUTTON ? LookDefault : 0),format);
        SelectObject(draw->hdc,old);
        return CDRF_SKIPDEFAULT;
    }
    }
    return DefSubclassProc(h,msg,wp,lp);
}

// Message box icons come with a white square, whatever the dialog's brush.
static LRESULT CALLBACK look_icon(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR data) {
    (void)data;
    if (msg == WM_NCDESTROY) RemoveWindowSubclass(h,look_icon,id);
    if (msg != WM_PAINT) return DefSubclassProc(h,msg,wp,lp);
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h,&ps);
    RECT r;
    GetClientRect(h,&r);
    look_fill(dc,r,colors().strip);
    HICON icon = (HICON)SendMessageW(h,STM_GETICON,0,0);
    if (icon) DrawIconEx(dc,0,0,icon,r.right,r.bottom,0,NULL,DI_NORMAL);
    EndPaint(h,&ps);
    return 0;
}

static BOOL CALLBACK look_child(HWND h, LPARAM data) {
    (void)data;
    WCHAR cls[16] = L"";
    GetClassNameW(h,cls,ARRAYSIZE(cls));
    if (!_wcsicmp(cls,L"Static") && (GetWindowLongPtrW(h,GWL_STYLE)&SS_TYPEMASK) == SS_ICON)
        SetWindowSubclass(h,look_icon,3,0);
    look_control(h);
    return TRUE;
}

// Every dialog of this thread passes here just before it shows, message boxes included.
// The file, font and color pickers draw themselves and are left to Windows.
static LRESULT CALLBACK look_hook(int code, WPARAM wp, LPARAM lp) {
    HWND h = (HWND)wp;
    DWORD_PTR data;
    WCHAR cls[16] = L"";
    if (code == HCBT_ACTIVATE && GetClassNameW(h,cls,ARRAYSIZE(cls)) && !wcscmp(cls,L"#32770") &&
        !GetWindowSubclass(h,look_dialog_proc,2,&data) &&
        !FindWindowExW(h,NULL,L"DUIViewWndClassName",NULL) && !FindWindowExW(h,NULL,L"DirectUIHWND",NULL) &&
        !(GetDlgItem(h,0x470) && GetDlgItem(h,0x471)) && !(GetDlgItem(h,706) && GetDlgItem(h,707))) {
        SetWindowSubclass(h,look_dialog_proc,2,0);
        look_window(h);
        EnumChildWindows(h,look_child,0);
    }
    return CallNextHookEx(look.hook,code,wp,lp);
}

static void look_start(void) {
    HIGHCONTRASTW contrast = {.cbSize=sizeof contrast};
    look_font();
    // High contrast already colors the chrome and dialogs as the user needs.
    if (SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof contrast,&contrast,0) &&
        (contrast.dwFlags & HCF_HIGHCONTRASTON)) return;
    HMODULE dwm = LoadLibraryExW(L"dwmapi.dll",NULL,LOAD_LIBRARY_SEARCH_SYSTEM32);
    HMODULE ux = LoadLibraryExW(L"uxtheme.dll",NULL,LOAD_LIBRARY_SEARCH_SYSTEM32);
    HMODULE nt = GetModuleHandleW(L"ntdll.dll");
    if (dwm) look.attribute = (void*)GetProcAddress(dwm,"DwmSetWindowAttribute");
    if (ux) look.theme = (void*)GetProcAddress(ux,"SetWindowTheme");
    LONG (WINAPI *version)(OSVERSIONINFOW*) = nt ? (void*)GetProcAddress(nt,"RtlGetVersion") : NULL;
    OSVERSIONINFOW os = {.dwOSVersionInfoSize=sizeof os};
    // These ordinals have had this meaning since Windows 10 1903.
    if (ux && version && !version(&os) && os.dwBuildNumber >= 18362) {
        look.allow = (void*)GetProcAddress(ux,MAKEINTRESOURCEA(133));
        look.mode = (void*)GetProcAddress(ux,MAKEINTRESOURCEA(135));
        look.flush = (void*)GetProcAddress(ux,MAKEINTRESOURCEA(136));
    }
    look.hook = SetWindowsHookExW(WH_CBT,look_hook,NULL,GetCurrentThreadId());
}

static void look_finish(void) {
    if (look.hook) UnhookWindowsHookEx(look.hook);
    if (look.font) DeleteObject(look.font);
    if (look.menu) DeleteObject(look.menu);
    memset(&look,0,sizeof look);
}

static void look_app(HWND h) {
    if (look.mode) look.mode(look_dark() ? 2 : 3);
    if (look.flush) look.flush();
    look_window(h);
    if (GetMenu(h)) DrawMenuBar(h);
}

// Windows sends these undocumented messages to draw a themed menu bar.
typedef struct { HMENU menu; HDC dc; DWORD flags; } LookMenu;
typedef struct { DRAWITEMSTRUCT item; LookMenu bar; int position; } LookMenuItem;

static int look_menu(HWND h, UINT msg, LPARAM lp) {
    if (!look.theme || (msg != 0x91 && msg != 0x92)) return 0;
    Colors c = colors();
    if (msg == 0x91) {
        LookMenu *bar = (LookMenu*)lp;
        MENUBARINFO info = {.cbSize=sizeof info};
        RECT window;
        if (!GetMenuBarInfo(h,OBJID_MENU,0,&info) || !GetWindowRect(h,&window)) return 0;
        OffsetRect(&info.rcBar,-window.left,-window.top);
        look_fill(bar->dc,info.rcBar,c.strip);
        return 1;
    }
    LookMenuItem *m = (LookMenuItem*)lp;
    WCHAR label[100] = L"";
    GetMenuStringW(m->bar.menu,m->position,label,ARRAYSIZE(label),MF_BYPOSITION);
    UINT state = m->item.itemState;
    int hot = state & (ODS_HOTLIGHT|ODS_SELECTED);
    look_fill(m->bar.dc,m->item.rcItem,hot ? mix(c.ink,c.strip,14) : c.strip);
    HGDIOBJ old = SelectObject(m->bar.dc,look.menu ? look.menu : look_font());
    SetBkMode(m->bar.dc,TRANSPARENT);
    SetTextColor(m->bar.dc,state&(ODS_INACTIVE|ODS_GRAYED|ODS_DISABLED) ? mix(c.ink,c.strip,60) : c.ink);
    DrawTextW(m->bar.dc,label,-1,&m->item.rcItem,DT_CENTER|DT_VCENTER|DT_SINGLELINE|(state&ODS_NOACCEL?DT_HIDEPREFIX:0));
    SelectObject(m->bar.dc,old);
    return 1;
}

// The frame leaves one bright line between the menu bar and the client area.
static void look_menu_edge(HWND h) {
    if (!look.theme || !GetMenu(h)) return;
    RECT window, r;
    GetClientRect(h,&r);
    MapWindowPoints(h,NULL,(POINT*)&r,2);
    GetWindowRect(h,&window);
    OffsetRect(&r,-window.left,-window.top);
    r.bottom = r.top;
    r.top--;
    HDC dc = GetWindowDC(h);
    if (dc) {
        look_fill(dc,r,colors().strip);
        ReleaseDC(h,dc);
    }
}
