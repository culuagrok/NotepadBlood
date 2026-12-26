// Integration test for menu dispatch, the Windows Find hook, and drag-out.
#include "../windows.c"
#define CHECK(x) do { if (!(x)) {fprintf(stderr,"failed line %d: %s\n",__LINE__,#x); return 1;} } while (0)

int main(void) {
    CHECK(np_start(1));
    hidden=0;
    preferences_init();
    hidden=1;
    CHECK(pref_command(KeyCtrl,'F')==100);
    CHECK(pref_command(KeyCtrl,'H')==101);
    CHECK(pref_command(KeyCtrl|KeyAlt,'F')==110);
    CHECK(pref_command(KeyCtrl,'D')==109);
    CHECK(pref_command(KeyCtrl,VK_OEM_COMMA)==130);
    CHECK(pref_command(KeyCtrl|KeyShift,'N')==14);
    CHECK(pref_command(KeyCtrl|KeyAlt|KeyShift,'N')==15);
    CHECK(pref_command(KeyCtrl|KeyShift,'M')==17);
    const WCHAR sample[]=L"a1 b2 c3";
    CHECK(np_add(sample,ARRAYSIZE(sample)));
    np_select(0);
    SendMessageW(editor,EM_SETSEL,0,5);
    dispatch_command(110);
    CHECK(search_window && GetDlgItem(search_window,902));
    CHECK(IsWindowEnabled(GetDlgItem(search_window,901)));
    SendDlgItemMessageW(search_window,901,BM_CLICK,0,0);
    CHECK(search_limited && search_regex);
    SetDlgItemTextW(search_window,edt1,L"\\d");
    MSG enter={.hwnd=GetDlgItem(search_window,edt1),.message=WM_SYSKEYDOWN,.wParam=VK_RETURN};
    CHECK(search_translate(&enter));
    CHECK(multi_count()==2);
    SendMessageW(search_window,WM_CLOSE,0,0);
    CHECK(!search_window && !search_limited);
    SendMessageW(editor,WM_CHAR,'!',0);
    WCHAR actual[64];
    GetWindowTextW(editor,actual,ARRAYSIZE(actual));
    CHECK(!wcscmp(actual,L"a! b! c3"));
    dispatch_command(70);
    GetWindowTextW(editor,actual,ARRAYSIZE(actual));
    CHECK(!wcscmp(actual,sample));
    RECT tab;
    CHECK(TabCtrl_GetItemRect(tabs,0,&tab));
    SendMessageW(tabs,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(tab.left+5,tab.top+5));
    SendMessageW(tabs,WM_LBUTTONUP,0,MAKELPARAM(-120,-120));
    CHECK(pending==17);
    np_finish();
    puts("Integrated key bindings, Find All in selection, undo and tab drag passed");
    return 0;
}
