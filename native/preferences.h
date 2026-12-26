#pragma once

typedef struct {
    WCHAR face[LF_FACESIZE];
    int points, highlight;
    COLORREF page;
} Preferences;

static const Preferences pref_defaults={L"Consolas",12,1,CLR_INVALID};
static Preferences prefs;
static WCHAR pref_file[MAX_PATH];
static void apply_style(HWND edit,int change_font);

static Colors prefs_colors(Colors c) {
    if (prefs.page!=CLR_INVALID && !(flags&4)) {
        c.page=prefs.page;
        c.ink=GetRValue(c.page)*299+GetGValue(c.page)*587+GetBValue(c.page)*114>140000 ?
            HEX(172134) : HEX(f2f5fc);
    }
    return c;
}
#include "syntax.h"

// Keep a single source of truth for defaults, including the keys shown in
// the command palette. System exit and legacy encoding submenus stay fixed.
typedef struct {
    HMENU menu;
    UINT id;
    WCHAR label[100], initial[40], key[40];
    int chord;
} PrefBinding;
static PrefBinding bindings[180];
static int binding_count;
enum { KeyCtrl=256, KeyShift=512, KeyAlt=1024 };

static int pref_chord(const WCHAR *s) {
    int mods=0;
    for (;;) {
        if (!_wcsnicmp(s,L"Ctrl+",5)) { mods|=KeyCtrl; s+=5; }
        else if (!_wcsnicmp(s,L"Shift+",6)) { mods|=KeyShift; s+=6; }
        else if (!_wcsnicmp(s,L"Alt+",4)) { mods|=KeyAlt; s+=4; }
        else break;
    }
    WCHAR c=*s;
    if (c>=L'a' && c<=L'z') c-=32;
    if (c==L'F' && s[1]>=L'1' && s[1]<=L'9') {
        WCHAR *last;
        long n=wcstol(s+1,&last,10);
        if (!*last && n<=24 && !(mods==KeyAlt && n==4)) return mods+(int)n+VK_F1-1;
    }
    if (!mods && !_wcsicmp(s,L"Del")) return VK_DELETE;
    if (!(mods&(KeyCtrl|KeyAlt))) return 0;
    if (c && !s[1] && ((c>=L'A' && c<=L'Z') || (c>=L'0' && c<=L'9'))) return mods+c;
    if (!_wcsicmp(s,L"Tab") && !(mods&KeyAlt)) return mods+VK_TAB;
    static const struct { WCHAR *name; int vk; } keys[]={
        {L"+",VK_OEM_PLUS},{L"-",VK_OEM_MINUS},{L",",VK_OEM_COMMA},{L".",VK_OEM_PERIOD},
        {L"Up",VK_UP},{L"Down",VK_DOWN},{L"Left",VK_LEFT},{L"Right",VK_RIGHT},
        {L"Space",VK_SPACE},{L"/",VK_OEM_2},{L"[",VK_OEM_4},{L"]",VK_OEM_6}
    };
    for (int i=0;i<ARRAYSIZE(keys);++i) if (!_wcsicmp(s,keys[i].name)) return mods+keys[i].vk;
    return 0;
}

static void pref_collect(HMENU menu) {
    for (int i=0;i<GetMenuItemCount(menu);++i) {
        HMENU child=GetSubMenu(menu,i);
        if (child) { pref_collect(child); continue; }
        UINT id=GetMenuItemID(menu,i);
        if (!id || id==10 || id>=200 || binding_count>=ARRAYSIZE(bindings)) continue;
        PrefBinding *b=&bindings[binding_count++];
        *b=(PrefBinding){.id=id,.menu=menu};
        GetMenuStringW(menu,i,b->label,ARRAYSIZE(b->label),MF_BYPOSITION);
        WCHAR *key=wcschr(b->label,L'\t');
        if (key) {
            *key++=0;
            wcscpy_s(b->initial,ARRAYSIZE(b->initial),key);
        }
        WCHAR name[20];
        swprintf(name,ARRAYSIZE(name),L"%u",id);
        GetPrivateProfileStringW(L"Keys",name,b->initial,b->key,ARRAYSIZE(b->key),pref_file);
        if (!wcscmp(b->key,L"none")) b->key[0]=0;
        if (*b->key && !pref_chord(b->key)) wcscpy_s(b->key,ARRAYSIZE(b->key),b->initial);
    }
}

static void pref_labels(void) {
    for (int i=0;i<binding_count;++i) {
        PrefBinding *b=&bindings[i];
        b->chord=pref_chord(b->key);
        WCHAR label[160];
        swprintf(label,ARRAYSIZE(label),L"%ls%ls%ls",b->label,*b->key?L"\t":L"",b->key);
        MENUITEMINFOW info={.cbSize=sizeof(info),.fMask=MIIM_STRING,.dwTypeData=label};
        SetMenuItemInfoW(b->menu,b->id,FALSE,&info);
    }
}

static void preferences_init(void) {
    prefs=pref_defaults;
    binding_count=0;
    pref_file[0]=0;
    if (hidden) return;
    DWORD len=GetEnvironmentVariableW(L"LOCALAPPDATA",pref_file,ARRAYSIZE(pref_file));
    if (!len || len+40>=ARRAYSIZE(pref_file)) { pref_file[0]=0; }
    else {
        wcscat_s(pref_file,ARRAYSIZE(pref_file),L"\\NotepadBlood");
        CreateDirectoryW(pref_file,NULL);
        wcscat_s(pref_file,ARRAYSIZE(pref_file),L"\\preferences.ini");
        GetPrivateProfileStringW(L"Editor",L"Font",pref_defaults.face,prefs.face,LF_FACESIZE,pref_file);
        int pts=GetPrivateProfileIntW(L"Editor",L"Points",12,pref_file);
        if (pts>=6 && pts<=72) prefs.points=pts;
        prefs.highlight=GetPrivateProfileIntW(L"Editor",L"Highlight",1,pref_file)!=0;
        COLORREF page=GetPrivateProfileIntW(L"Editor",L"Background",-1,pref_file);
        if (page<=0xffffff) prefs.page=page;
    }
    pref_collect(menu_bar);
    pref_labels();
}

static int pref_command(int mods,int key) {
    if (key==VK_ADD) key=VK_OEM_PLUS;
    if (key==VK_SUBTRACT) key=VK_OEM_MINUS;
    if (key==VK_NUMPAD0) key=L'0';
    int chord=mods+key;
    for (int i=0;i<binding_count;++i) if (bindings[i].chord==chord) return bindings[i].id;
    // Preserve aliases unless the main command has been rebound.
    int alias=chord==KeyCtrl+'T'?1:chord==KeyCtrl+VK_F4?6:chord==KeyCtrl+KeyShift+'Z'?71:
              chord==KeyCtrl+KeyShift+VK_OEM_PLUS?30:0;
    for (int i=0;alias && i<binding_count;++i)
        if (bindings[i].id==alias && !_wcsicmp(bindings[i].initial,bindings[i].key)) return alias;
    return 0;
}

static int preferences_shortcut(MSG *msg) {
    if ((msg->message!=WM_KEYDOWN && msg->message!=WM_SYSKEYDOWN) ||
        (msg->hwnd!=frame && !IsChild(frame,msg->hwnd))) return 0;
    int mods=(GetKeyState(VK_CONTROL)<0?KeyCtrl:0)|(GetKeyState(VK_MENU)<0?KeyAlt:0)|
             (GetKeyState(VK_SHIFT)<0?KeyShift:0);
    if ((mods&KeyCtrl) && GetKeyState(VK_RMENU)<0) return 0;
    int key=(int)msg->wParam;
    return pref_command(mods,key);
}

static void pref_warning(HWND dlg,const WCHAR *message) {
    MessageBoxW(dlg,message,L"Notepad Blood",MB_OK|MB_ICONWARNING);
}

static int pref_write(const WCHAR *section,const WCHAR *key,const WCHAR *value) {
    if (!*pref_file) return 0;
    // A UTF-16 BOM enables Unicode profile values, including localized font names.
    HANDLE f=CreateFileW(pref_file,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
    if (f!=INVALID_HANDLE_VALUE) {
        DWORD written;
        WriteFile(f,L"\xfeff",2,&written,NULL);
        CloseHandle(f);
    }
    return WritePrivateProfileStringW(section,key,value,pref_file);
}

static int pref_number(const WCHAR *name,int value) {
    WCHAR number[24];
    swprintf(number,ARRAYSIZE(number),L"%d",value);
    return pref_write(L"Editor",name,number);
}

static void pref_show(HWND dlg,Preferences *p) {
    WCHAR name[80];
    swprintf(name,ARRAYSIZE(name),L"%ls, %d pt",p->face,p->points);
    SetDlgItemTextW(dlg,20,name);
    if (p->page==CLR_INVALID) wcscpy_s(name,ARRAYSIZE(name),L"Use theme colors");
    else swprintf(name,ARRAYSIZE(name),L"#%02X%02X%02X   (automatic text color)",
        GetRValue(p->page),GetGValue(p->page),GetBValue(p->page));
    SetDlgItemTextW(dlg,22,name);
    CheckDlgButton(dlg,24,p->highlight?BST_CHECKED:BST_UNCHECKED);
}

static INT_PTR CALLBACK pref_window(HWND dlg,UINT m,WPARAM w,LPARAM l) {
    Preferences *p=(Preferences *)GetWindowLongPtrW(dlg,DWLP_USER);
    if (m==WM_INITDIALOG) {
        SetWindowLongPtrW(dlg,DWLP_USER,l);
        SetWindowTextW(dlg,L"Preferences");
        search_control(dlg,L"BUTTON",L"&Font...",21,0,9,10,72,16);
        search_control(dlg,L"STATIC",L"",20,0,88,13,186,14);
        search_control(dlg,L"BUTTON",L"&Background...",23,0,9,32,72,16);
        search_control(dlg,L"STATIC",L"",22,0,88,35,186,14);
        search_control(dlg,L"BUTTON",L"Use &theme colors",25,0,9,53,92,16);
        search_control(dlg,L"BUTTON",L"Highlight &syntax in code files",24,BS_AUTOCHECKBOX,9,76,246,14);
        search_control(dlg,L"STATIC",L"Paper mode uses its own font and colors.",26,0,9,94,255,14);
        search_control(dlg,L"BUTTON",L"&Defaults",27,0,9,117,62,16);
        search_control(dlg,L"BUTTON",L"OK",IDOK,BS_DEFPUSHBUTTON,158,117,52,16);
        search_control(dlg,L"BUTTON",L"Cancel",IDCANCEL,0,215,117,52,16);
        pref_show(dlg,(Preferences *)l);
        return TRUE;
    }
    if (m!=WM_COMMAND || !p) return FALSE;
    switch (LOWORD(w)) {
    case 21: {
        LOGFONTW font={.lfHeight=-MulDiv(p->points,dpi,72)};
        wcscpy_s(font.lfFaceName,LF_FACESIZE,p->face);
        CHOOSEFONTW spec={.lStructSize=sizeof(spec),.hwndOwner=dlg,.lpLogFont=&font,
            .Flags=CF_SCREENFONTS|CF_INITTOLOGFONTSTRUCT|CF_NOVERTFONTS|CF_NOSTYLESEL|CF_LIMITSIZE,
            .nSizeMin=6,.nSizeMax=72};
        if (ChooseFontW(&spec)) {
            wcscpy_s(p->face,LF_FACESIZE,font.lfFaceName);
            p->points=(spec.iPointSize+5)/10;
        }
        break;
    }
    case 23: {
        static COLORREF custom[16];
        CHOOSECOLORW spec={.lStructSize=sizeof(spec),.hwndOwner=dlg,.lpCustColors=custom,
            .rgbResult=p->page==CLR_INVALID?colors().page:p->page,.Flags=CC_FULLOPEN|CC_RGBINIT};
        if (ChooseColorW(&spec)) p->page=spec.rgbResult;
        break;
    }
    case 24: p->highlight=IsDlgButtonChecked(dlg,24)==BST_CHECKED; break;
    case 25: p->page=CLR_INVALID; break;
    case 27: *p=pref_defaults; break;
    case IDOK: case IDCANCEL: EndDialog(dlg,LOWORD(w)); return TRUE;
    default: return FALSE;
    }
    pref_show(dlg,p);
    return TRUE;
}

static INT_PTR CALLBACK pref_keys(HWND dlg,UINT m,WPARAM w,LPARAM l) {
    if (m==WM_INITDIALOG) {
        SetWindowTextW(dlg,L"Keyboard shortcuts");
        search_control(dlg,L"STATIC",L"&Command",31,0,9,9,245,11);
        HWND list=search_control(dlg,L"COMBOBOX",L"",30,CBS_DROPDOWNLIST|WS_VSCROLL,9,22,258,145);
        for (int i=0;i<binding_count;++i) {
            WCHAR name[100];
            int j=0;
            for (WCHAR *s=bindings[i].label;*s;++s) if (*s!='&') name[j++]=*s;
            name[j]=0;
            SendMessageW(list,CB_ADDSTRING,0,(LPARAM)name);
        }
        SendMessageW(list,CB_SETCURSEL,0,0);
        search_control(dlg,L"STATIC",L"&Shortcut",32,0,9,47,70,11);
        HWND field=search_control(dlg,L"EDIT",bindings[0].key,33,WS_BORDER|ES_AUTOHSCROLL,9,60,157,15);
        SendMessageW(field,EM_SETLIMITTEXT,39,0);
        search_control(dlg,L"BUTTON",L"&Restore default",34,0,171,60,96,15);
        search_control(dlg,L"STATIC",L"Type a combination like Ctrl+Shift+K or F8. Leave blank to remove the app shortcut. Windows editing keys may still work.",35,0,9,82,258,28);
        search_control(dlg,L"BUTTON",L"Save",IDOK,BS_DEFPUSHBUTTON,158,117,52,16);
        search_control(dlg,L"BUTTON",L"Cancel",IDCANCEL,0,215,117,52,16);
        return TRUE;
    }
    if (m!=WM_COMMAND) return FALSE;
    if (LOWORD(w)==IDCANCEL) { EndDialog(dlg,IDCANCEL); return TRUE; }
    int i=(int)SendDlgItemMessageW(dlg,30,CB_GETCURSEL,0,0);
    if (i<0 || i>=binding_count) return FALSE;
    PrefBinding *b=&bindings[i];
    if (LOWORD(w)==30 && HIWORD(w)==CBN_SELCHANGE) SetDlgItemTextW(dlg,33,b->key);
    else if (LOWORD(w)==34) SetDlgItemTextW(dlg,33,b->initial);
    else if (LOWORD(w)==IDOK) {
        WCHAR key[40],name[20];
        GetDlgItemTextW(dlg,33,key,ARRAYSIZE(key));
        int chord=pref_chord(key);
        if (*key && !chord) { pref_warning(dlg,L"Use Ctrl or Alt with a letter, digit or arrow key, or choose F1 through F24."); return TRUE; }
        for (int j=0;chord && j<binding_count;++j) if (i!=j && bindings[j].chord==chord) {
            WCHAR error[180];
            swprintf(error,ARRAYSIZE(error),L"Already assigned to %ls. Clear that shortcut first.",bindings[j].label);
            pref_warning(dlg,error);
            return TRUE;
        }
        swprintf(name,ARRAYSIZE(name),L"%u",b->id);
        if (!pref_write(L"Keys",name,*key?key:L"none")) {
            pref_warning(dlg,L"Unable to save preferences.ini.");
            return TRUE;
        }
        wcscpy_s(b->key,ARRAYSIZE(b->key),key);
        pref_labels();
        DrawMenuBar(frame);
        EndDialog(dlg,IDOK);
    } else return FALSE;
    return TRUE;
}

static void preferences_dialog(int cmd) {
    if (hidden) return;
    Preferences draft=prefs;
    struct { DLGTEMPLATE dlg; WORD menu,cls,title; } layout={
        {WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME|DS_CENTER,0,0,0,0,276,142},0,0,0};
    INT_PTR result=DialogBoxIndirectParamW(instance,&layout.dlg,frame,cmd==130?pref_window:pref_keys,(LPARAM)&draft);
    if (result==-1) pref_warning(frame,L"Unable to open preferences.");
    if (cmd!=130 || result!=IDOK) return;
    if (!pref_write(L"Editor",L"Font",draft.face) || !pref_number(L"Points",draft.points) ||
        !pref_number(L"Background",(int)draft.page) || !pref_number(L"Highlight",draft.highlight))
        pref_warning(frame,L"Settings applied, but preferences.ini could not be saved.");
    prefs=draft;
    for (int i=0;i<count;++i) apply_style(edits[i],1);
}
