#pragma once
#include <objbase.h>

// A secondary process receives only a decimal session ID. Its file is
// always under our own profile, never a path supplied on the command line.
static uint64_t slot;
static WCHAR mutex_name[96];
uint64_t np_fresh_id(void);
static void lock_name(WCHAR *name, uint64_t id);
static int file_window;

uint64_t np_slot(void) {
    int argc=0;
    WCHAR **args=CommandLineToArgvW(GetCommandLineW(),&argc);
    if (args && argc==3 && !wcscmp(args[1],L"--window") &&
        wcsspn(args[2],L"0123456789")==wcslen(args[2]))
        slot = _wcstoui64(args[2],NULL,10);
    else if (args && argc>1) {
        // An existing primary owns session.json. Open command-line files
        // in a new workspace rather than dropping the second request.
        lock_name(mutex_name,0);
        HANDLE primary=OpenMutexW(SYNCHRONIZE,FALSE,mutex_name);
        if (primary) {
            CloseHandle(primary);
            slot=np_fresh_id();
            file_window=1;
        }
    }
    if (args) LocalFree(args);
    return slot;
}

int np_file_window(void) { return file_window; }

uint64_t np_fresh_id(void) {
    GUID guid;
    uint64_t value=0;
    if (SUCCEEDED(CoCreateGuid(&guid))) memcpy(&value,&guid,sizeof value);
    return value;
}

static void lock_name(WCHAR *name, uint64_t id) {
    if (id) swprintf_s(name,96,L"Local\\NotepadBlood.Window.%llu",(unsigned long long)id);
    else wcscpy_s(name,96,L"Local\\NotepadBlood.Session");
}

int np_spawn(uint64_t id) {
    if (!id || hidden) return 0;
    WCHAR lock[96], exe[32768], args[128];
    lock_name(lock,id);
    HANDLE existing=OpenMutexW(SYNCHRONIZE,FALSE,lock);
    if (existing) { CloseHandle(existing); return 1; }
    DWORD n=GetModuleFileNameW(NULL,exe,ARRAYSIZE(exe));
    if (!n || n>=ARRAYSIZE(exe)) return 0;
    swprintf_s(args,ARRAYSIZE(args),L"NotepadBlood.exe --window %llu",(unsigned long long)id);
    STARTUPINFOW si={.cb=sizeof si};
    PROCESS_INFORMATION pi={0};
    if (!CreateProcessW(exe,args,NULL,NULL,FALSE,0,NULL,NULL,&si,&pi)) return 0;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 1;
}

// Paths follow editor handles when tabs are removed or switched.
static const WCHAR *search_path(int tab) {
    return tab>=0 && tab<count ? (const WCHAR*)GetPropW(edits[tab],L"NotepadBlood.Path") : NULL;
}

static void clear_path(HWND edit) {
    free(RemovePropW(edit,L"NotepadBlood.Path"));
}

void np_tab_path(uint64_t index,const WCHAR *path,size_t len) {
    if (index >= (uint64_t)count || !len) return;
    const WCHAR *old=search_path((int)index);
    if (old && !wcscmp(old,path)) { search_arrived(); return; }
    clear_path(edits[index]);
    WCHAR *copy=_wcsdup(path);
    if (copy && !SetPropW(edits[index],L"NotepadBlood.Path",copy)) free(copy);
    InvalidateRect(edits[index],NULL,FALSE);
    search_arrived();
}
