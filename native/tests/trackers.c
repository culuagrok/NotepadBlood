// clang native/tests/trackers.c -luser32 -lcomctl32 -lshell32 -o build/trackers-test.exe
#define UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <richedit.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <assert.h>
static HWND frame, editor;
static int hidden;
static HINSTANCE instance;
static HFONT ui_font;
static int px(int n) { return n; }
static void np_insert(const WCHAR *text,size_t len) {
    if (len) SendMessageW(editor,EM_REPLACESEL,TRUE,(LPARAM)text);
}
#include "../trackers.h"

int main(void) {
    instance=GetModuleHandleW(NULL);
    assert(LoadLibraryW(L"msftedit.dll"));
    frame=CreateWindowW(L"STATIC",L"",WS_OVERLAPPED,0,0,600,400,NULL,NULL,instance,NULL);
    editor=CreateWindowW(MSFTEDIT_CLASS,L"",WS_CHILD|ES_MULTILINE,0,0,600,400,frame,NULL,instance,NULL);
    assert(editor);
    SendMessageW(editor,EM_SETTEXTMODE,TM_PLAINTEXT|TM_MULTILEVELUNDO|TM_MULTICODEPAGE,0);
    const WCHAR raw[]=L"| Write | |",changed[]=L"| Write | x |";
    const WCHAR source[]=L"\U0001f600\r\n| Write | |\r\nnext";
    WCHAR buf[128];
    assert(SetWindowTextW(editor,source));
    assert(!np_tracker_edit(2,raw,ARRAYSIZE(raw),changed,ARRAYSIZE(changed)));
    assert(np_tracker_edit(3,raw,ARRAYSIZE(raw),changed,ARRAYSIZE(changed)));
    GetWindowTextW(editor,buf,ARRAYSIZE(buf));
    assert(!wcscmp(buf,L"\U0001f600\r\n| Write | x |\r\nnext"));
    assert(SendMessageW(editor,EM_UNDO,0,0));
    GetWindowTextW(editor,buf,ARRAYSIZE(buf));
    assert(!wcscmp(buf,source));
    DestroyWindow(frame);
    puts("Tracker row verification, UTF-16 offsets and undo passed.");
}
