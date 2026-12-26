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
    // The strip replaces the caption, and Windows still finds its parts there.
    CHECK(!GetMenu(frame));
    np_label(0,L"*note.md",9,L"UTF-8\tCRLF\t100%",16);
    RECT client, window;
    GetWindowRect(frame,&window);
    GetClientRect(frame,&client);
    MapWindowPoints(frame,NULL,(POINT*)&client,2);
    CHECK(client.top==window.top);
    int parts[][2]={{ChromeIcon,HTSYSMENU},{ChromeMenu,HTCLIENT},{ChromeAdd,HTCLIENT},{ChromeFind,HTCLIENT},
        {ChromeMinimize,HTMINBUTTON},{ChromeMaximize,HTMAXBUTTON},{ChromeClose,HTCLOSE},{ChromeWrap,HTCLIENT},
        {ChromeEncoding,HTCLIENT},{ChromeEol,HTCLIENT},{ChromeZoom,HTCLIENT}};
    for (int i=0;i<ARRAYSIZE(parts);i++) {
        ChromeItem *it=chrome_item(parts[i][0]);
        CHECK(it);
        POINT p={(it->r.left+it->r.right)/2,(it->r.top+it->r.bottom)/2};
        CHECK(chrome_hit(p)==parts[i][0]);
        ClientToScreen(frame,&p);
        CHECK(SendMessageW(frame,WM_NCHITTEST,0,MAKELPARAM(p.x,p.y))==parts[i][1]);
    }
    CHECK(!wcscmp(chrome_item(ChromeEncoding)->label,L"UTF-8") && !wcscmp(chrome_item(ChromeZoom)->label,L"100%"));
    POINT bare={chrome_item(ChromeAdd)->r.right+px(20),px(18)};
    ClientToScreen(frame,&bare);
    CHECK(SendMessageW(frame,WM_NCHITTEST,0,MAKELPARAM(bare.x,bare.y))==HTCAPTION);
    int buttons[][3]={{HTMINBUTTON,WM_SYSCOMMAND,SC_MINIMIZE},{HTMAXBUTTON,WM_SYSCOMMAND,SC_MAXIMIZE},{HTCLOSE,WM_CLOSE,0}};
    for (int i=0;i<ARRAYSIZE(buttons);i++) {
        MSG posted;
        SendMessageW(frame,WM_NCLBUTTONDOWN,buttons[i][0],0);
        CHECK(chrome.down);
        SendMessageW(frame,WM_NCLBUTTONUP,buttons[i][0],0);
        CHECK(!chrome.down && PeekMessageW(&posted,frame,buttons[i][1],buttons[i][1],PM_REMOVE));
        CHECK((int)posted.wParam==buttons[i][2]);
    }
    pending=-1;
    ChromeItem *wrap=chrome_item(ChromeWrap);
    SendMessageW(frame,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(wrap->r.left+3,wrap->r.top+3));
    CHECK(pending==28);
    int height=chrome_top();
    dispatch_command(133);
    CHECK(chrome_top()==height+px(26) && chrome_item(ChromeBar+5) && chrome_mnemonic(L'o')==4);
    dispatch_command(133);
    CHECK(chrome_top()==height && !chrome_item(ChromeBar));
    np_finish();
    puts("Integrated key bindings, Find All in selection, undo, tab drag and window chrome passed");
    return 0;
}
