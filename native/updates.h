#pragma once
#include <wincrypt.h>

// A release consists of NotepadBlood.exe plus its detached RSA/SHA-256
// signature. The verification key is pinned separately in the user's profile.
enum { UPDATE_SIGNATURE=384, UPDATE_PUBLIC=sizeof(PUBLICKEYSTRUC)+sizeof(RSAPUBKEY)+UPDATE_SIGNATURE };
typedef struct {
    WCHAR path[MAX_PATH];
    BYTE key[UPDATE_PUBLIC];
    BOOL automatic;
} UpdateSource;
typedef struct {
    UpdateSource source;
    HWND owner;
    int manual;
    LONG done;
    BYTE *image;
    DWORD size;
    uint64_t current, available;
    const WCHAR *error;
} UpdateCheck;
static UpdateCheck *update_pending;
static int update_installed;

// Reject network shares, mounted volumes and links in every path component.
static int update_local(const WCHAR *path) {
    if (!path[0] || path[1]!=L':' || path[2]!=L'\\' || wcspbrk(path+3,L"/:") ||
        wcslen(path)>=MAX_PATH) return 0;
    WCHAR component[MAX_PATH]={path[0],L':',L'\\',0};
    if (GetDriveTypeW(component)!=DRIVE_FIXED) return 0;
    for (int i=3;;++i) {
        if (path[i] && path[i]!=L'\\') { component[i]=path[i]; continue; }
        if (i==3 || path[i-1]==L'.' || path[i-1]==L' ' || path[i-1]==L'\\') return 0;
        DWORD attr=GetFileAttributesW(component);
        if (attr==INVALID_FILE_ATTRIBUTES || (attr&FILE_ATTRIBUTE_REPARSE_POINT)) return 0;
        if (!path[i]) return !(attr&FILE_ATTRIBUTE_DIRECTORY);
        component[i]=L'\\';
    }
}

static int update_read(const WCHAR *path,BYTE *data,DWORD size) {
    if (!update_local(path)) return 0;
    HANDLE f=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    if (f==INVALID_HANDLE_VALUE) return 0;
    DWORD n;
    LARGE_INTEGER length;
    int ok=GetFileSizeEx(f,&length) && length.QuadPart==size && ReadFile(f,data,size,&n,NULL) && n==size;
    CloseHandle(f);
    return ok;
}

static int update_verified(const BYTE *key,const BYTE *data,DWORD size,const BYTE *signature) {
    HCRYPTPROV provider=0;
    HCRYPTKEY pub=0;
    HCRYPTHASH hash=0;
    int valid=key[0]==PUBLICKEYBLOB &&
        CryptAcquireContextW(&provider,NULL,MS_ENH_RSA_AES_PROV_W,PROV_RSA_AES,CRYPT_VERIFYCONTEXT) &&
        CryptImportKey(provider,key,UPDATE_PUBLIC,0,0,&pub) &&
        CryptCreateHash(provider,CALG_SHA_256,0,0,&hash) &&
        CryptHashData(hash,data,size,0) &&
        CryptVerifySignatureW(hash,signature,UPDATE_SIGNATURE,pub,NULL,0);
    if (hash) CryptDestroyHash(hash);
    if (pub) CryptDestroyKey(pub);
    if (provider) CryptReleaseContext(provider,0);
    return valid;
}

static uint64_t update_stamp(HMODULE module) {
    HRSRC id=FindResourceW(module,MAKEINTRESOURCEW(204),RT_RCDATA);
    uint64_t value=0;
    if (id && SizeofResource(module,id)==sizeof(value)) {
        const void *p=LockResource(LoadResource(module,id));
        if (p) memcpy(&value,p,sizeof(value));
    }
    return value;
}

static const WCHAR *update_check(UpdateCheck *check) {
    const WCHAR *path=check->source.path;
    WCHAR sidecar[MAX_PATH];
    BYTE signature[UPDATE_SIGNATURE];
    if (!update_local(path) || wcslen(path)+4>=MAX_PATH)
        return L"The configured release is unavailable or outside a local fixed drive.";
    swprintf(sidecar,MAX_PATH,L"%ls.sig",path);
    if (!update_read(sidecar,signature,sizeof(signature)))
        return L"The detached release signature is missing or invalid.";
    // Keep the source locked while reading the signed bytes and resource.
    HANDLE f=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    if (f==INVALID_HANDLE_VALUE) return L"Cannot open the release.";
    LARGE_INTEGER length;
    DWORD n;
    const WCHAR *error=L"Cannot read the release (limit 64 MiB).";
    if (GetFileSizeEx(f,&length) && length.QuadPart>0 && length.QuadPart<=64*1024*1024 &&
        (check->image=malloc(length.LowPart)) &&
        ReadFile(f,check->image,length.LowPart,&n,NULL) && n==length.LowPart) {
        check->size=n;
        error=L"The release signature does not match the pinned publisher key.";
        if (update_verified(check->source.key,check->image,n,signature)) {
            // Data-only mapping never invokes the staged executable's code.
            HMODULE data=LoadLibraryExW(path,NULL,LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE|LOAD_LIBRARY_AS_IMAGE_RESOURCE);
            if (data) {
                check->available=update_stamp(data);
                FreeLibrary(data);
            }
            error=check->available && check->current ? NULL : L"Missing build timestamp. Use packaged release builds.";
        }
    }
    CloseHandle(f);
    return error;
}

static DWORD WINAPI update_worker(void *param) {
    UpdateCheck *check=param;
    check->error=update_check(check);
    HWND owner=check->owner;
    InterlockedExchange(&check->done,1);
    PostMessageW(owner,WM_APP+218,0,0);
    return 0;
}

// Never execute from the release folder. Write only the authenticated bytes,
// then rename on the same volume. Retain the old image for rollback.
static int update_install(const WCHAR *exe,const UpdateCheck *check) {
    if (check->error || !check->image || check->available<=check->current ||
        wcslen(exe)+40>=MAX_PATH || !update_local(exe)) return 0;
    WCHAR temp[MAX_PATH],backup[MAX_PATH];
    swprintf(temp,MAX_PATH,L"%ls.new-%lu",exe,GetCurrentProcessId());
    swprintf(backup,MAX_PATH,L"%ls.previous-%llu",exe,(unsigned long long)check->current);
    HANDLE f=CreateFileW(temp,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
    if (f==INVALID_HANDLE_VALUE) return 0;
    DWORD n;
    int ok=WriteFile(f,check->image,check->size,&n,NULL) && n==check->size && FlushFileBuffers(f);
    CloseHandle(f);
    if (ok && MoveFileW(exe,backup)) {
        if (MoveFileW(temp,exe)) return 1;
        MoveFileW(backup,exe);
    }
    DeleteFileW(temp);
    return 0;
}

static void updates_ready(void) {
    UpdateCheck *check=update_pending;
    if (!check || !InterlockedCompareExchange(&check->done,0,1) || check->owner!=frame) return;
    check->owner=NULL;
    const WCHAR *error=check->error;
    if (!error && check->available>check->current) {
        FILETIME time;
        SYSTEMTIME utc;

        // Convert .NET ticks since year 1 to Windows ticks since 1601.
        ULARGE_INTEGER ticks={.QuadPart=check->available-504911232000000000ULL};
        time=(FILETIME){ticks.LowPart,ticks.HighPart};
        if (!FileTimeToSystemTime(&time,&utc)) error=L"The release timestamp is invalid.";
        else {
            WCHAR question[512];
            swprintf(question,ARRAYSIZE(question),
                L"Install the verified build from %04d-%02d-%02d %02d:%02d UTC?\n\n%ls\n\n"
                L"The previous executable will be kept. Restart manually to use the new build.",
                utc.wYear,utc.wMonth,utc.wDay,utc.wHour,utc.wMinute,check->source.path);
            if (MessageBoxW(frame,question,L"Notepad Blood update",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)==IDYES) {
                WCHAR exe[MAX_PATH];
                DWORD len=GetModuleFileNameW(NULL,exe,MAX_PATH);
                if (!len || len>=MAX_PATH || !update_install(exe,check))
                    error=L"Could not replace the executable. Check folder permissions and existing .previous backups.";
                else {
                    update_installed=1;
                    MessageBoxW(frame,L"Update installed. Close all windows and reopen Notepad Blood when ready.",L"Updates",MB_OK);
                }
            }
        }
    } else if (!error && check->manual) MessageBoxW(frame,L"No newer build is available.",L"Updates",MB_OK);
    if (error && (check->manual || !check->error)) pref_warning(frame,error);
    free(check->image);
    free(check);
    update_pending=NULL;
}

static int update_source(UpdateSource *source) {
    return *pref_file && GetPrivateProfileStructW(L"Updates",L"Source",source,sizeof(*source),pref_file)
        && source->path[0] && !source->path[MAX_PATH-1];
}

static void update_begin(int manual) {
    if (hidden || slot || update_pending || update_installed) {
        if (manual) pref_warning(frame,L"Check for updates in the main window, once the current check or restart is complete.");
        return;
    }
    UpdateSource source={0};
    if (!update_source(&source)) {
        if (manual) pref_warning(frame,L"Choose a local release and publisher key in Update settings first.");
        return;
    }
    if (!manual && !source.automatic) return;
    UpdateCheck *check=calloc(1,sizeof(*check));
    if (check) {
        check->source=source;
        check->owner=frame;
        check->manual=manual;
        check->current=update_stamp(NULL);
        update_pending=check;
        HANDLE thread=CreateThread(NULL,0,update_worker,check,0,NULL);
        if (thread) { CloseHandle(thread); return; }
        update_pending=NULL;
        free(check);
    }
    if (manual) pref_warning(frame,L"Could not start the update check.");
}
static void updates_start(void) { update_begin(0); }

static void update_command(int cmd) {
    if (cmd==18) { update_begin(1); return; }
    if (hidden) return;
    if (update_pending) { pref_warning(frame,L"An update check is in progress."); return; }
    UpdateSource source={0};
    int configured=update_source(&source);
    WCHAR message[640];
    swprintf(message,ARRAYSIZE(message),L"Local release: %ls\nStartup checks: %ls\n\n"
        L"Yes — choose a local release and trusted publisher key\nNo — remove this source and disable checks\nCancel — keep current settings",
        configured?source.path:L"None",configured && source.automatic?L"On":L"Off");
    int answer=MessageBoxW(frame,message,L"Update settings",MB_YESNOCANCEL|MB_DEFBUTTON3);
    if (answer==IDCANCEL) return;
    if (answer==IDNO) {
        if (!pref_write(L"Updates",L"Source",NULL)) pref_warning(frame,L"Could not remove update settings.");
        return;
    }
    source=(UpdateSource){0};
    OPENFILENAMEW pick={.lStructSize=sizeof(pick),.hwndOwner=frame,.lpstrFile=source.path,.nMaxFile=MAX_PATH,
        .lpstrTitle=L"Choose NotepadBlood.exe in the local release folder",
        .lpstrFilter=L"Release executable\0NotepadBlood.exe\0",.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST};
    if (!GetOpenFileNameW(&pick)) return;
    if (!update_local(source.path) || _wcsicmp(source.path+pick.nFileOffset,L"NotepadBlood.exe")) {
        pref_warning(frame,L"Choose NotepadBlood.exe on a fixed local drive without symbolic links.");
        return;
    }
    if (MessageBoxW(frame,L"Choose a public key obtained independently from a trusted publisher. "
            L"Anyone with its private key can supply executable updates. Continue?",L"Pin publisher key",
            MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)!=IDYES) return;
    WCHAR key[MAX_PATH]=L"";
    pick.lpstrFile=key;
    pick.lpstrTitle=L"Choose independently trusted publisher public key";
    pick.lpstrFilter=L"Publisher key\0*.pub\0";
    if (!GetOpenFileNameW(&pick)) return;
    if (!update_read(key,source.key,sizeof(source.key)) || source.key[0]!=PUBLICKEYBLOB) {
        pref_warning(frame,L"Expected a local RSA-3072 publisher .pub file.");
        return;
    }
    source.automatic=MessageBoxW(frame,L"Check this local release on startup? Installation always requires approval.",
        L"Update settings",MB_YESNO|MB_DEFBUTTON2)==IDYES;
    if (!pref_write(L"Updates",L"Version",L"1") ||
        !WritePrivateProfileStructW(L"Updates",L"Source",&source,sizeof(source),pref_file))
        pref_warning(frame,L"Could not save update settings.");
}
