#pragma once

typedef struct {
    WCHAR face[LF_FACESIZE];
    int points, highlight;
} Preferences;

static const Preferences pref_defaults={L"Consolas",12,1};
static Preferences prefs;
static WCHAR pref_file[MAX_PATH];
static void apply_style(HWND edit,int change_font);

#include "syntax.h"

// Derive shortcuts directly from the menu labels.
typedef struct { int id, chord; } PrefBinding;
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
        WCHAR label[128];
        GetMenuStringW(menu,i,label,ARRAYSIZE(label),MF_BYPOSITION);
        WCHAR *key=wcschr(label,L'\t');
        int chord=key ? pref_chord(key+1) : 0;
        if (chord) bindings[binding_count++]=(PrefBinding){id,chord};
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
        wcscat_s(pref_file,ARRAYSIZE(pref_file),L"\\NotepadBlood\\preferences.ini");
        if (GetFileAttributesW(pref_file) != INVALID_FILE_ATTRIBUTES) {
            GetPrivateProfileStringW(L"Editor",L"Font",pref_defaults.face,prefs.face,LF_FACESIZE,pref_file);
            int pts=GetPrivateProfileIntW(L"Editor",L"Points",12,pref_file);
            if (pts>=6 && pts<=72) prefs.points=pts;
            prefs.highlight=GetPrivateProfileIntW(L"Editor",L"Highlight",1,pref_file)!=0;
        }
    }
    pref_collect(menu_bar);
}

static int pref_command(int mods,int key) {
    if (key==VK_ADD) key=VK_OEM_PLUS;
    if (key==VK_SUBTRACT) key=VK_OEM_MINUS;
    if (key==VK_NUMPAD0) key=L'0';
    int chord=mods+key;
    for (int i=0;i<binding_count;++i) if (bindings[i].chord==chord) return bindings[i].id;
    int alias=chord==KeyCtrl+'T'?1:chord==KeyCtrl+VK_F4?6:chord==KeyCtrl+KeyShift+'Z'?71:
              chord==KeyCtrl+KeyShift+VK_OEM_PLUS?30:0;
    return alias;
}

static int preferences_shortcut(MSG *msg) {
    if ((msg->message!=WM_KEYDOWN && msg->message!=WM_SYSKEYDOWN) ||
        (msg->hwnd!=frame && !IsChild(frame,msg->hwnd))) return 0;
    int mods=(GetKeyState(VK_CONTROL)<0?KeyCtrl:0)|(GetKeyState(VK_MENU)<0?KeyAlt:0)|
             (GetKeyState(VK_SHIFT)<0?KeyShift:0);
    if ((mods&KeyCtrl) && GetKeyState(VK_RMENU)<0) return 0;
    int key=(int)msg->wParam;
    int id=pref_command(mods,key);
    if (id && menu_bar && (GetMenuState(menu_bar,(UINT)id,MF_BYCOMMAND) & (MF_GRAYED|MF_DISABLED))) return 0;
    return id;
}

static void pref_warning(HWND dlg,const WCHAR *message) {
    MessageBoxW(dlg,message,L"Notepad Blood",MB_OK|MB_ICONWARNING);
}

static int pref_write(const WCHAR *section,const WCHAR *key,const WCHAR *value) {
    if (!*pref_file) return 0;
    WCHAR dir[MAX_PATH];
    wcscpy_s(dir,ARRAYSIZE(dir),pref_file);
    WCHAR *slash=wcsrchr(dir,L'\\');
    if (slash) { *slash=0; CreateDirectoryW(dir,NULL); }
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
    CheckDlgButton(dlg,24,p->highlight?BST_CHECKED:BST_UNCHECKED);
}

static INT_PTR CALLBACK pref_window(HWND dlg,UINT m,WPARAM w,LPARAM l) {
    Preferences *p=(Preferences *)GetWindowLongPtrW(dlg,DWLP_USER);
    if (m==WM_INITDIALOG) {
        SetWindowLongPtrW(dlg,DWLP_USER,l);
        SetWindowTextW(dlg,L"Preferences");
        search_control(dlg,L"BUTTON",L"&Font...",21,0,9,10,72,16);
        search_control(dlg,L"STATIC",L"",20,0,88,13,186,14);
        search_control(dlg,L"BUTTON",L"Highlight &syntax in code files",24,BS_AUTOCHECKBOX,9,33,246,14);
        search_control(dlg,L"BUTTON",L"&Defaults",27,0,9,59,62,16);
        search_control(dlg,L"BUTTON",L"OK",IDOK,BS_DEFPUSHBUTTON,158,59,52,16);
        search_control(dlg,L"BUTTON",L"Cancel",IDCANCEL,0,215,59,52,16);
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
    case 24: p->highlight=IsDlgButtonChecked(dlg,24)==BST_CHECKED; break;
    case 27: *p=pref_defaults; break;
    case IDOK: case IDCANCEL: EndDialog(dlg,LOWORD(w)); return TRUE;
    default: return FALSE;
    }
    pref_show(dlg,p);
    return TRUE;
}

static void preferences_dialog(void) {
    if (hidden) return;
    Preferences draft=prefs;
    struct { DLGTEMPLATE dlg; WORD menu,cls,title; } layout={
        {WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME|DS_CENTER,0,0,0,0,276,84},0,0,0};
    INT_PTR result=DialogBoxIndirectParamW(instance,&layout.dlg,frame,pref_window,(LPARAM)&draft);
    if (result==-1) pref_warning(frame,L"Unable to open preferences.");
    if (result!=IDOK) return;
    if (!pref_write(L"Editor",L"Font",draft.face) || !pref_number(L"Points",draft.points) ||
        !pref_number(L"Highlight",draft.highlight))
        pref_warning(frame,L"Settings applied, but preferences.ini could not be saved.");
    prefs=draft;
#ifdef NP_HAS_VIEWPORT_ENGINE
    if (engine_mode && engine_vp) {
        np_vp_set_style(engine_vp,prefs.face,(float)prefs.points,(uint32_t)zoom,(uint32_t)dpi,theme,flags&1);
        pending=131;
    } else
#endif
    {
        for (int i=0;i<count;++i) if (edits[i]) apply_style(edits[i],1);
    }
}
