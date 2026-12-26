// .tools/llvm/bin/clang.exe native/tests/search.c -luser32 -lgdi32 -lcomctl32 -lcomdlg32 -o build/search-test.exe
#define UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <wchar.h>
static HWND frame, tabs, editor, *edits;
static HMENU menu_bar;
static int count, pending;
static WCHAR chosen[32768];
static const WCHAR *search_path(int i) { return NULL; }
#define CHECK(x) do { if (!(x)) {fprintf(stderr,"failed line %d: %s\n",__LINE__,#x); exit(1);} } while (0)
static int reports;
static int report(HWND hwnd, const WCHAR *message, const WCHAR *title, UINT type) {
    CHECK(type == MB_ICONINFORMATION);
    ++reports;
    return IDOK;
}
#define MessageBoxW report
#include "../search.h"

static LRESULT CALLBACK test_proc(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR data) {
    if (multi_message(h,m,w,l)) return 0;
    return DefSubclassProc(h,m,w,l);
}

static void expect(const WCHAR *expected) {
    WCHAR *s=search_text(editor);
    if (s && wcscmp(expected,s)) {
        for (WCHAR *p=s;*p;p++) printf("%04x ",*p);
        puts("actual");
        for (const WCHAR *p=expected;*p;p++) printf("%04x ",*p);
        puts("expected");
    }
    CHECK(s && wcscmp(expected,s)==0);
    free(s);
}

int main(void) {
    CHECK(LoadLibraryW(L"msftedit.dll"));
    frame=CreateWindowW(L"STATIC",L"",WS_OVERLAPPED,0,0,600,400,NULL,NULL,NULL,NULL);
    editor=CreateWindowW(MSFTEDIT_CLASS,L"",WS_CHILD|ES_MULTILINE,0,0,600,400,frame,NULL,NULL,NULL);
    CHECK(editor);
    SendMessageW(editor,EM_SETTEXTMODE,TM_PLAINTEXT|TM_MULTILEVELUNDO|TM_MULTICODEPAGE,0);
    CHECK(SetWindowSubclass(editor,test_proc,1,0));
    CHECK(SetWindowTextW(editor,L"x1 y2 z3"));
    wcscpy_s(search_query,ARRAYSIZE(search_query),L"\\d");
    search_regex=1;
    search_limited=1;
    search_origin=editor;
    search_scope=(CHARRANGE){0,5};
    search_pattern(1,3);
    CHECK(multi_count()==2);
    SendMessageW(editor,WM_CHAR,'!',0);
    expect(L"x! y! z3");
    search_limited=search_regex=0;
    CHECK(SetWindowTextW(editor,L"red red\r\nred!"));
    search_command(109);
    search_command(109);
    CHECK(multi_count()==2);
    SendMessageW(editor,WM_CHAR,'x',0);
    expect(L"x x\rred!");
    SendMessageW(editor,EM_UNDO,0,0);
    expect(L"red red\rred!");
    CHECK(multi_count()==1);
    SendMessageW(editor,EM_SETSEL,0,0);
    search_command(112);
    CHECK(multi_count()==3);
    SendMessageW(editor,WM_CHAR,0xd83d,0);
    SendMessageW(editor,WM_CHAR,0xde00,0);
    expect(L"\U0001f600 \U0001f600\r\U0001f600!");
    SendMessageW(editor,WM_CHAR,8,0);
    expect(L" \r!");
    SendMessageW(editor,WM_KEYDOWN,VK_ESCAPE,0);
    CHECK(multi_count()==1);
    CHECK(SetWindowTextW(editor,L"ABC-01\r\nabc-02"));
    SendMessageW(editor,EM_SETSEL,0,-1);
    search_command(113);
    CHECK(multi_count()==2);
    multi_replace(L"one\rtwo",0,1);
    expect(L"one\rtwo");
    SendMessageW(editor,EM_UNDO,0,0);
    expect(L"ABC-01\rabc-02");
    SendMessageW(editor,EM_SETSEL,1,1);
    search_command(116);
    CHECK(multi_count()==2);
    SendMessageW(editor,WM_KEYDOWN,VK_DELETE,0);
    expect(L"AC-01\rac-02");
    SendMessageW(editor,EM_UNDO,0,0);
    expect(L"ABC-01\rabc-02");
    search_regex=1;
    wcscpy_s(search_query,1024,L"^([a-z]+)-(\\d+)$");
    wcscpy_s(search_replacement,1024,L"$2/\\1");
    search_pattern(1,2);
    CHECK(reports==1);
    expect(L"01/ABC\r02/abc");
    SendMessageW(editor,EM_UNDO,0,0);
    expect(L"ABC-01\rabc-02");
    SendMessageW(editor,EM_SETSEL,0,0);
    search_next(1,0);
    search_next(1,1);
    expect(L"01/ABC\rabc-02");
    CHECK(search_last.cpMin==7 && search_last.cpMax==13);
    wcscpy_s(search_query,1024,L"(?=ab)");
    wcscpy_s(search_replacement,1024,L"!");
    search_pattern(1,2);
    expect(L"01/!ABC\r!abc-02");
    Pattern pattern={0};
    CHECK(pattern_open(&pattern,L"a.b",0,FR_WHOLEWORD));
    WCHAR source[]=L"axb A.b a.bx";
    pattern_text(&pattern,source);
    CHARRANGE hit;
    CHECK(pattern_next(&pattern,&hit) && hit.cpMin==4 && hit.cpMax==7);
    CHECK(!pattern_next(&pattern,&hit));
    rx.close(pattern.re);
    SearchPicker p={.mode=111};
    p.list=CreateWindowW(L"LISTBOX",NULL,WS_CHILD,0,0,300,300,frame,NULL,NULL,NULL);
    CHECK(p.list);
    CHECK(pattern_open(&p.pattern,L"expect[(]",1,0));
    search_push(&p,L"native\\tests");
    while (search_scan(&p)) {}
    CHECK(p.used>=5 && p.choices[0].path);
    search_reset(&p);
    DestroyWindow(frame);
    puts("RichEdit multi-cursor, undo, Unicode, regex, folder search passed");
    return 0;
}
