// From project root: .tools/llvm/bin/clang.exe native/tests/syntax.c -o build/syntax.exe -fuse-ld=lld -luser32 -lgdi32 -lcomdlg32 -lcomctl32
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <richedit.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <assert.h>

static HWND frame,tabs,*edits;
static HMENU menu_bar;
static int flags,hidden,count,dpi=96;
static HINSTANCE instance;
typedef struct { COLORREF page,ink; } Colors;
#define HEX(c) RGB((0x##c >> 16),(0x##c >> 8),0x##c)
static Colors colors(void) { return (Colors){HEX(ffffff),HEX(1b2839)}; }
static void apply_style(HWND h,int change) {}
static HWND search_control(HWND dlg,WCHAR *cls,WCHAR *label,int id,DWORD style,int x,int y,int w,int h) {
    return CreateWindowW(cls,label,WS_CHILD|style,x,y,w,h,dlg,(HMENU)(INT_PTR)id,instance,NULL);
}
#include "../preferences.h"

int main(void) {
    assert(syntax_language(L"*main.PY")==SynHash);
    assert(syntax_language(L"main.py.txt")==SynNone);
    assert(syntax_language(L"main.blood")==SynCode);
    BYTE token[128]={0};
    syntax_scan(L"if (7) \"//\" /*abc\rdef*/ return",SynCode,token);
    assert(token[0]==SynKeyword && token[4]==SynNumber && token[8]==SynString && token[19]==SynComment);
    syntax_scan(L"{\"name\": true}",SynJSON,token);
    assert(token[1]==SynKey && token[9]==SynKeyword);
    syntax_scan(L"SELECT x -- 1",SynSQL,token);
    assert(token[2]==SynKeyword && token[11]==SynComment);
    assert(pref_chord(L"Ctrl+Alt+Shift+N")==KeyCtrl+KeyAlt+KeyShift+'N');
    assert(pref_chord(L"Ctrl++")==KeyCtrl+VK_OEM_PLUS);
    assert(pref_chord(L"Shift+F3")==KeyShift+VK_F3);
    assert(!pref_chord(L"Alt+F4") && !pref_chord(L"A"));
    assert(pref_chord(L"Ctrl+Alt+Up")==KeyCtrl+KeyAlt+VK_UP);
    menu_bar=CreateMenu();
    AppendMenuW(menu_bar,MF_STRING,3,L"&Save\tCtrl+S");
    AppendMenuW(menu_bar,MF_STRING,109,L"Select next occurrence\tCtrl+D");
    pref_collect(menu_bar);
    assert(pref_command(KeyCtrl,'S')==3 && pref_command(KeyCtrl,'D')==109);
    DestroyMenu(menu_bar);

    prefs=pref_defaults;
    instance=GetModuleHandleW(NULL);
    InitCommonControls();
    assert(LoadLibraryW(L"msftedit.dll"));
    frame=CreateWindowW(L"STATIC",NULL,WS_POPUP,-3000,-3000,420,240,NULL,NULL,instance,NULL);
    tabs=CreateWindowW(WC_TABCONTROLW,NULL,WS_CHILD,0,0,420,20,frame,NULL,instance,NULL);
    TCITEMW t={.mask=TCIF_TEXT,.pszText=L"test.c"};
    assert(TabCtrl_InsertItem(tabs,0,&t)==0);
    TabCtrl_SetCurSel(tabs,0);
    HWND h=CreateWindowW(MSFTEDIT_CLASS,NULL,WS_CHILD|WS_VISIBLE|ES_MULTILINE,0,20,420,200,frame,NULL,instance,NULL);
    assert(h);
    SendMessageW(h,EM_SETTEXTMODE,TM_PLAINTEXT|TM_MULTILEVELUNDO|TM_MULTICODEPAGE,0);
    CHARFORMAT2W fmt={.cbSize=sizeof(fmt),.dwMask=CFM_COLOR,.crTextColor=colors().ink};
    SendMessageW(h,EM_SETCHARFORMAT,SCF_ALL,(LPARAM)&fmt);
    SendMessageW(h,EM_SETBKGNDCOLOR,0,colors().page);
    ShowWindow(frame,SW_SHOWNOACTIVATE);
    SetWindowTextW(h,L"return 123;\r// hello");
    SendMessageW(h,EM_SETSEL,7,10);
    SendMessageW(h,EM_REPLACESEL,TRUE,(LPARAM)L"42");
    SendMessageW(h,EM_SETMODIFY,FALSE,0);
    UpdateWindow(frame);
    UpdateWindow(h);
    assert(IsWindowVisible(h));
    WCHAR text[300];
    TEXTRANGEW range={{0,270},text};
    assert(SendMessageW(h,EM_GETTEXTRANGE,0,(LPARAM)&range)>0);
    POINT before,after;
    SendMessageW(h,EM_GETSCROLLPOS,0,(LPARAM)&before);

    HDC dc=CreateCompatibleDC(NULL);
    HBITMAP bitmap=CreateBitmap(420,200,1,32,NULL);
    HGDIOBJ old=SelectObject(dc,bitmap);
    SendMessageW(h,WM_PRINTCLIENT,(WPARAM)dc,PRF_CLIENT);
    assert(syntax_current(h)==SynCode);
    syntax_draw(h,dc,syntax_current(h));
    int purple=0;
    for (int y=0;y<24;y++) for (int x=0;x<60;x++) {
        COLORREF color=GetPixel(dc,x,y);
        if (GetBValue(color)>GetGValue(color)+45) purple++;
    }
    SelectObject(dc,old);
    DeleteObject(bitmap);
    DeleteDC(dc);
    assert(purple>0);
    SendMessageW(h,EM_GETSCROLLPOS,0,(LPARAM)&after);
    assert(before.x==after.x && before.y==after.y);
    assert(!SendMessageW(h,EM_GETMODIFY,0,0));
    CHARRANGE selected;
    SendMessageW(h,EM_EXGETSEL,0,(LPARAM)&selected);
    assert(selected.cpMin==9 && selected.cpMax==9);
    assert(SendMessageW(h,EM_UNDO,0,0));
    GetWindowTextW(h,text,ARRAYSIZE(text));
    assert(!wcsncmp(text,L"return 123;",11));
    DestroyWindow(frame);
    puts("syntax and preferences checks passed");
}
