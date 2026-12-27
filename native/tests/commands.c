// Integration test for menu dispatch, Find All and window chrome.
#include "../windows.c"
#define CHECK(x) do { if (!(x)) {fprintf(stderr,"failed line %d: %s\n",__LINE__,#x); return 1;} } while (0)

int main(void) {
    CHECK(np_start(1));
    hidden=0;
    preferences_init();
    hidden=1;
    CHECK(pref_command(KeyCtrl,'F')==100);
    CHECK(pref_command(KeyCtrl,'H')==101);
    CHECK(pref_command(KeyCtrl,'D')==109);
    CHECK(pref_command(KeyCtrl|KeyShift,'D')==27);
    CHECK(pref_command(KeyCtrl,VK_OEM_COMMA)==130);
    CHECK(pref_command(KeyCtrl|KeyShift,'P')==148);
    CHECK(pref_command(KeyCtrl,'P')==149);
    CHECK(pref_command(KeyAlt,VK_UP)==140);
    CHECK(pref_command(KeyAlt,VK_DOWN)==141);
    CHECK(pref_command(KeyShift|KeyAlt,VK_UP)==142);
    CHECK(pref_command(KeyShift|KeyAlt,VK_DOWN)==143);
    CHECK(pref_command(KeyCtrl,VK_SPACE)==144);
    CHECK(pref_command(KeyCtrl|KeyShift,VK_OEM_4)==145);
    CHECK(pref_command(KeyCtrl|KeyShift,VK_OEM_6)==146);
    CHECK(pref_command(KeyCtrl|KeyAlt,VK_OEM_4)==147);
    CHECK(!pref_command(KeyCtrl|KeyShift,'N'));
    // In RichEdit mode (engine_mode==0), Blood-only Phase 12 commands (140..147) MUST be disabled!
    for (int id = 140; id <= 147; ++id) {
        CHECK((GetMenuState(menu_bar, (UINT)id, MF_BYCOMMAND) & MF_GRAYED) != 0);
    }
    CHECK((GetMenuState(menu_bar, 148, MF_BYCOMMAND) & MF_GRAYED) == 0);
    CHECK((GetMenuState(menu_bar, 149, MF_BYCOMMAND) & MF_GRAYED) == 0);
    CHECK(GetMenuItemCount(menu_bar)==3);
    WCHAR path[]=L"C:\\test.txt";
    COPYDATASTRUCT data={1,sizeof path,path};
    CHECK(SendMessageW(frame,WM_COPYDATA,0,(LPARAM)&data));
    CHECK(np_next()==11 && !wcscmp(chosen,path));
    const WCHAR sample[]=L"a1 b1 c3";
    CHECK(np_add(sample,ARRAYSIZE(sample)));
    np_select(0);
    CHECK(np_reserve() && !np_ready(1));
    np_label(1,L"*draft",7,L"",1);
    np_style(1,100,0);
    CHECK(!np_ready(1) && editor==edits[0]);
    WCHAR *large=calloc(70001,sizeof *large);
    CHECK(large);
    wmemset(large,L'a',70000);
    CHECK(np_load(1,large,70001));
    np_select(1);
    CHECK(text_length(editor)==70000);
    SendMessageW(editor,WM_CHAR,'z',0);
    np_select(0);
    np_select(1);
    CHECK(text_length(editor)==70001);
    CHECK(SendMessageW(editor,EM_UNDO,0,0) && text_length(editor)==70000);
    WCHAR *actual_text=search_text(editor);
    CHECK(actual_text && !wcscmp(actual_text,large));
    free(actual_text);
    free(large);
    np_remove(1);
    np_select(0);
    dispatch_command(100);
    CHECK(search_window && GetDlgItem(search_window,FindAll));
    SetDlgItemTextW(search_window,edt1,L"1");
    MSG enter={.hwnd=GetDlgItem(search_window,edt1),.message=WM_SYSKEYDOWN,.wParam=VK_RETURN};
    CHECK(search_translate(&enter));
    CHECK(multi_count()==2);
    SendMessageW(search_window,WM_CLOSE,0,0);
    CHECK(!search_window);
    SendMessageW(editor,WM_CHAR,'!',0);
    WCHAR actual[64];
    GetWindowTextW(editor,actual,ARRAYSIZE(actual));
    CHECK(!wcscmp(actual,L"a! b! c3"));
    dispatch_command(70);
    GetWindowTextW(editor,actual,ARRAYSIZE(actual));
    CHECK(!wcscmp(actual,sample));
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
    CHECK(chrome_top()==height+px(26) && chrome_item(ChromeBar+2) && chrome_mnemonic(L'v')==2);
    dispatch_command(133);
    CHECK(chrome_top()==height && !chrome_item(ChromeBar));

    // Phase 12: Command Palette filtering, shortcut display, disabled command enforcement, and Escape close.
    palette_open(PaletteCommands);
    CHECK(palette.win && palette.filtered_count > 10);
    palette_filter(L"Move line up");
    CHECK(palette.filtered_count >= 1);
    const PaletteEntry *mv = &palette.all[palette.filtered[0]];
    CHECK(mv->id == 140 && !mv->enabled && !wcscmp(mv->detail, L"Alt+Up"));
    pending = -1;
    CHECK(!palette_accept(0)); // Disabled in RichEdit: MUST NOT execute!
    CHECK(pending == -1 && palette.win != NULL);
    MSG esc = { .hwnd = palette.edit, .message = WM_KEYDOWN, .wParam = VK_ESCAPE };
    CHECK(palette_translate(&esc) && !palette.win);

    // Phase 12: Quick File Switcher disambiguates duplicate filenames, includes untitled drafts, and Cancel preserves active tab.
    CHECK(np_reserve() && np_load(1, L"a", 2));
    CHECK(np_reserve() && np_load(2, L"b", 2));
    np_label(0, L"*Untitled", 10, L"UTF-8\tCRLF\t100%", 16);
    np_tab_path(0, L"", 1);
    np_label(1, L"notes.txt", 10, L"UTF-8\tCRLF\t100%", 16);
    np_tab_path(1, L"C:\\alpha\\notes.txt", 19);
    np_label(2, L"notes.txt", 10, L"UTF-8\tCRLF\t100%", 16);
    np_tab_path(2, L"C:\\beta\\notes.txt", 18);
    np_select(0);
    palette_open(PaletteTabs);
    CHECK(palette.filtered_count == 3);
    palette_filter(L"beta");
    CHECK(palette.filtered_count == 1 && palette.all[palette.filtered[0]].id == 2);
    CHECK(wcsstr(palette.all[palette.filtered[0]].detail, L"C:\\beta\\notes.txt") != NULL);
    // Escape cancels without changing active tab!
    pending = -1;
    MSG esc2 = { .hwnd = palette.edit, .message = WM_KEYDOWN, .wParam = VK_ESCAPE };
    CHECK(palette_translate(&esc2) && !palette.win && pending == -1 && TabCtrl_GetCurSel(tabs) == 0);
    // Accept switches to tab 2!
    palette_open(PaletteTabs);
    palette_filter(L"beta");
    CHECK(palette_accept(0) && pending == 1002);
    // Regex button stays hidden in RichEdit mode.
    dispatch_command(100);
    CHECK(search_window && !(GetWindowLongW(GetDlgItem(search_window, FindRegex), GWL_STYLE) & WS_VISIBLE));
    SendMessageW(search_window, WM_CLOSE, 0, 0);

    np_finish();

    // Verify Blood engine mode enables Phase 12 commands (140..147) and shows Regex toggle!
    CHECK(np_start(3));
    for (int id = 140; id <= 149; ++id) {
        CHECK((GetMenuState(menu_bar, (UINT)id, MF_BYCOMMAND) & MF_GRAYED) == 0);
    }
    dispatch_command(100);
    CHECK(search_window && (GetWindowLongW(GetDlgItem(search_window, FindRegex), GWL_STYLE) & WS_VISIBLE));
    SendMessageW(search_window, WM_CLOSE, 0, 0);

    // While the palette has focus, editing keys belong to its field and other shortcuts do nothing.
    hidden = 0;
    preferences_init(); // A hidden start skips the key bindings.
    hidden = 1;
    BYTE keys[256] = {0};
    MSG press = { .hwnd = editor, .message = WM_KEYDOWN, .wParam = VK_DELETE };
    CHECK(SetKeyboardState(keys) && shortcut_command(&press) == 75);
    palette_open(PaletteTabs);
    press.hwnd = palette.edit;
    CHECK(shortcut_command(&press) == 0);
    press.wParam = VK_F5;
    CHECK(shortcut_command(&press) == -1);
    keys[VK_CONTROL] = 0x80;
    CHECK(SetKeyboardState(keys));
    for (const char *k = "ZYXCVA"; *k; ++k) { press.wParam = *k; CHECK(shortcut_command(&press) == 0); }
    press.wParam = 'W';
    CHECK(shortcut_command(&press) == -1);
    press.wParam = 'P';
    CHECK(shortcut_command(&press) == 149);
    palette_close(1);
    press.hwnd = editor;
    press.wParam = 'W';
    CHECK(shortcut_command(&press) == 6);
    keys[VK_CONTROL] = 0;
    SetKeyboardState(keys);

    np_finish();
    puts("Integrated key bindings, Find All, undo, file forwarding, window chrome and Phase 12 palette/switcher passed");
    return 0;
}
