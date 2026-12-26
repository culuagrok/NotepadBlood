// Included by windows.c. All native tracker state belongs to the UI thread.
static int reminder_days = -1;
static uint64_t reminder_seen[4096];
static unsigned reminder_count, reminder_new;
static NOTIFYICONDATAW reminder_icon;

uint64_t np_tracker_now(int utc) {
    SYSTEMTIME t;
    if (utc) GetSystemTime(&t); else GetLocalTime(&t);
    return (uint64_t)t.wYear*100000000 + t.wMonth*1000000 + t.wDay*10000 + t.wHour*100 + t.wMinute;
}

static void tracker_finish(void) {
    if (reminder_icon.hWnd) Shell_NotifyIconW(NIM_DELETE,&reminder_icon);
    reminder_icon.hWnd = NULL;
}

int np_tracker_lead(int configure) {
    WCHAR path[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA",path,MAX_PATH);
    int persist = n && n < MAX_PATH-32;
    if (persist) wcscat_s(path,MAX_PATH,L"\\NotepadBlood\\reminders.ini");
    if (reminder_days < 0)
        reminder_days = persist ? GetPrivateProfileIntW(L"Alerts",L"Days",0,path) : 0;
    if (configure && !hidden) {
        HMENU popup = CreatePopupMenu();
        const int days[] = {0,1,3,7};
        const WCHAR *labels[] = {L"Off",L"1 day before",L"3 days before",L"7 days before"};
        AppendMenuW(popup,MF_GRAYED,0,L"Tasks and cards alert when due");
        AppendMenuW(popup,MF_GRAYED,0,L"Accounts and subscriptions also alert early");
        AppendMenuW(popup,MF_SEPARATOR,0,NULL);
        for (int i=0;i<4;i++)
            AppendMenuW(popup,MF_STRING|(reminder_days==days[i]?MF_CHECKED:0),i+1,labels[i]);
        POINT pt;
        GetCursorPos(&pt);
        int selected = TrackPopupMenu(popup,TPM_RETURNCMD,pt.x,pt.y,0,frame,NULL);
        DestroyMenu(popup);
        if (selected>=1 && selected<=4) {
            reminder_days = days[selected-1];
            WCHAR value[] = {(WCHAR)(L'0'+reminder_days),0};
            if (!persist || !WritePrivateProfileStringW(L"Alerts",L"Days",value,path))
                MessageBoxW(frame,L"Reminder setting applies to this window only.",L"Reminders",MB_OK);
            if (!reminder_days) tracker_finish();
        }
    }
    return reminder_days;
}

void np_tracker_remind(uint64_t key, const WCHAR *caption, size_t len) {
    if (hidden || !len) return;
    if (*caption) {
        if (!key) key=1;
        for (unsigned i=0;i<min(reminder_count,ARRAYSIZE(reminder_seen));i++)
            if (reminder_seen[i]==key) return;
        reminder_seen[reminder_count++%ARRAYSIZE(reminder_seen)]=key;
        if (!reminder_new++) wcsncpy_s(reminder_icon.szInfo,ARRAYSIZE(reminder_icon.szInfo),caption,_TRUNCATE);
        return;
    }
    if (!reminder_new) return;
    if (!reminder_icon.hWnd) {
        reminder_icon.cbSize=sizeof reminder_icon;
        reminder_icon.hWnd=frame;
        reminder_icon.uID=152;
        reminder_icon.uFlags=NIF_ICON|NIF_TIP;
        reminder_icon.hIcon=LoadIconW(NULL,IDI_INFORMATION);
        wcscpy_s(reminder_icon.szTip,ARRAYSIZE(reminder_icon.szTip),L"Notepad Blood reminders");
        Shell_NotifyIconW(NIM_ADD,&reminder_icon);
    }
    reminder_icon.uFlags=NIF_INFO;
    reminder_icon.dwInfoFlags=NIIF_INFO;
    swprintf_s(reminder_icon.szInfoTitle,ARRAYSIZE(reminder_icon.szInfoTitle),L"Notepad Blood  ·  %u reminder(s)",reminder_new);
    if (!Shell_NotifyIconW(NIM_MODIFY,&reminder_icon)) FlashWindow(frame,TRUE);
    reminder_new=0;
}

typedef struct { WCHAR *due,*title,*actions; size_t index; } TrackerItem;
typedef struct {
    TrackerItem *rows;
    size_t n;
    HWND list,combo,month;
    uint64_t result;
} TrackerView;

static int tracker_compare(const void *a,const void *b) {
    const TrackerItem *x=a,*y=b;
    if (!!*x->due != !!*y->due) return *x->due ? -1 : 1;
    int cmp=wcscmp(x->due,y->due);
    return cmp ? cmp : (x->index>y->index)-(x->index<y->index);
}

static HWND tracker_control(HWND dlg,const WCHAR *cls,const WCHAR *label,DWORD style,int id,int x,int y,int w,int h) {
    HWND control=CreateWindowExW(0,cls,label,WS_CHILD|WS_VISIBLE|WS_TABSTOP|style,
        px(x),px(y),px(w),px(h),dlg,(HMENU)(INT_PTR)id,instance,NULL);
    SendMessageW(control,WM_SETFONT,(WPARAM)ui_font,TRUE);
    return control;
}

static TrackerItem *tracker_selected(TrackerView *v) {
    LRESULT index=SendMessageW(v->list,LB_GETCURSEL,0,0);
    if (index==LB_ERR) return NULL;
    LRESULT row=SendMessageW(v->list,LB_GETITEMDATA,index,0);
    return (size_t)row<v->n ? &v->rows[row] : NULL;
}

static void tracker_actions(TrackerView *v) {
    TrackerItem *row=tracker_selected(v);
    SendMessageW(v->combo,CB_RESETCONTENT,0,0);
    if (row) {
        SendMessageW(v->combo,CB_ADDSTRING,0,(LPARAM)L"Go to source row");
        for (WCHAR *a=row->actions;a && *a;) {
            WCHAR *end=wcschr(a,L'\t');
            if (end) *end=0;
            SendMessageW(v->combo,CB_ADDSTRING,0,(LPARAM)a);
            if (!end) break;
            *end=L'\t';
            a=end+1;
        }
        SendMessageW(v->combo,CB_SETCURSEL,0,0);
    }
}

static void tracker_fill(TrackerView *v,int filter) {
    WCHAR day[32]=L"";
    SYSTEMTIME t;
    if (filter && MonthCal_GetCurSel(v->month,&t))
        swprintf_s(day,32,L"%04d-%02d-%02d",t.wYear,t.wMonth,t.wDay);
    SendMessageW(v->list,LB_RESETCONTENT,0,0);
    for (size_t i=0;i<v->n;i++) {
        TrackerItem row=v->rows[i];
        if (v->month && !*row.due) continue;
        if (*day && wcsncmp(row.due,day,10)) continue;
        WCHAR label[1024];
        _snwprintf_s(label,ARRAYSIZE(label),_TRUNCATE,L"  %ls    %ls",*row.due?row.due:L"—",row.title);
        LRESULT index=SendMessageW(v->list,LB_ADDSTRING,0,(LPARAM)label);
        if (index>=0) SendMessageW(v->list,LB_SETITEMDATA,index,i);
    }
    if (!SendMessageW(v->list,LB_GETCOUNT,0,0)) {
        SendMessageW(v->list,LB_ADDSTRING,0,(LPARAM)(filter?L"  Nothing due this day":L"  No matching rows. Insert a tracker from the menu."));
        SendMessageW(v->list,LB_SETITEMDATA,0,-1);
    }
    SendMessageW(v->list,LB_SETCURSEL,0,0);
    tracker_actions(v);
}

static INT_PTR CALLBACK tracker_proc(HWND dlg,UINT msg,WPARAM wp,LPARAM lp) {
    TrackerView *v=(TrackerView*)GetWindowLongPtrW(dlg,DWLP_USER);
    if (msg==WM_INITDIALOG) {
        v=(TrackerView*)lp;
        int calendar=v->month!=NULL;
        int x=calendar?280:14;
        SetWindowLongPtrW(dlg,DWLP_USER,lp);
        SetWindowTextW(dlg,calendar?L"Due calendar  ·  Current note":L"Manage trackers  ·  Current note");
        RECT rc={0,0,px(x+520),px(340)};
        AdjustWindowRectEx(&rc,GetWindowLongW(dlg,GWL_STYLE),FALSE,GetWindowLongW(dlg,GWL_EXSTYLE));
        SetWindowPos(dlg,NULL,0,0,rc.right-rc.left,rc.bottom-rc.top,SWP_NOMOVE|SWP_NOZORDER);
        if (calendar) {
            v->month=tracker_control(dlg,MONTHCAL_CLASSW,L"",0,4,12,12,260,255);
            tracker_control(dlg,L"BUTTON",L"Show all dates",0,5,14,286,240,32);
        }
        v->list=tracker_control(dlg,L"LISTBOX",L"",LBS_NOTIFY|LBS_NOINTEGRALHEIGHT|WS_BORDER|WS_VSCROLL|WS_HSCROLL,6,x,14,504,255);
        SendMessageW(v->list,LB_SETHORIZONTALEXTENT,px(1300),0);
        v->combo=tracker_control(dlg,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL,7,x,288,280,240);
        tracker_control(dlg,L"BUTTON",L"Apply",BS_DEFPUSHBUTTON,IDOK,x+292,284,100,32);
        tracker_control(dlg,L"BUTTON",L"Close",0,IDCANCEL,x+404,284,100,32);
        tracker_fill(v,0);
        SetFocus(v->list);
        return FALSE;
    }
    if (!v) return FALSE;
    if (msg==WM_NOTIFY && v->list && ((NMHDR*)lp)->code==MCN_SELECT) tracker_fill(v,1);
    if (msg==WM_COMMAND) {
        int id=LOWORD(wp);
        if (id==5) tracker_fill(v,0);
        if (id==6 && HIWORD(wp)==LBN_SELCHANGE) tracker_actions(v);
        if (id==IDCANCEL) EndDialog(dlg,0);
        if (id==IDOK || (id==6 && HIWORD(wp)==LBN_DBLCLK)) {
            TrackerItem *row=tracker_selected(v);
            int action=(int)SendMessageW(v->combo,CB_GETCURSEL,0,0);
            if (row && action>=0 && action<65535) {
                v->result=(uint64_t)row->index*65536+action+1;
                EndDialog(dlg,1);
            }
        }
    }
    return FALSE;
}

uint64_t np_tracker_show(int cmd,const WCHAR *data,size_t len) {
    if (hidden || !len) return 0;
    INITCOMMONCONTROLSEX init={sizeof init,ICC_DATE_CLASSES};
    InitCommonControlsEx(&init);
    size_t n=1;
    for (const WCHAR *p=data;*p;p++) if (*p==L'\n') n++;
    WCHAR *copy=_wcsdup(data);
    TrackerView v={.rows=calloc(n,sizeof(TrackerItem)),.month=cmd==151?frame:NULL};
    if (copy && v.rows) {
        WCHAR *context=NULL;
        for (WCHAR *p=wcstok_s(copy,L"\n",&context);p;p=wcstok_s(NULL,L"\n",&context)) {
            WCHAR *title=wcschr(p,L'\t');
            if (!title) break;
            *title++=0;
            WCHAR *actions=wcschr(title,L'\t');
            if (actions) *actions++=0;
            v.rows[v.n]=(TrackerItem){p,title,actions,v.n};
            v.n++;
        }
        qsort(v.rows,v.n,sizeof(TrackerItem),tracker_compare);
        struct { DLGTEMPLATE d; WORD menu,cls,title; } tpl={0};
        tpl.d.style=WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME|DS_CENTER;
        tpl.d.cx=cmd==151?380:260;
        tpl.d.cy=170;
        DialogBoxIndirectParamW(instance,&tpl.d,frame,tracker_proc,(LPARAM)&v);
    }
    free(v.rows);
    free(copy);
    return v.result;
}

int np_tracker_edit(uint64_t at,const WCHAR *before,size_t n,const WCHAR *after,size_t m) {
    if (!editor || n<2 || !m || at>INT_MAX || n>INT_MAX-at) return 0;
    TEXTRANGEW range={{(LONG)at,(LONG)(at+n-1)},calloc(n,sizeof(WCHAR))};
    if (!range.lpstrText) return 0;
    LRESULT read=SendMessageW(editor,EM_GETTEXTRANGE,0,(LPARAM)&range);
    int matches=read==(LRESULT)n-1 && !wcscmp(range.lpstrText,before);
    free(range.lpstrText);
    if (!matches) return 0;
    SetFocus(editor);
    SendMessageW(editor,EM_STOPGROUPTYPING,0,0);
    SendMessageW(editor,EM_EXSETSEL,0,(LPARAM)&range.chrg);
    if (*after) np_insert(after,m);
    SendMessageW(editor,EM_SCROLLCARET,0,0);
    return 1;
}
