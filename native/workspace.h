#pragma once

// One session owner. Resolve relative paths in the launching process and
// deliver them through the same open-file event as Explorer drops.
static const WCHAR mutex_name[] = L"Local\\NotepadBlood.Session";
typedef struct FileRequest {
    struct FileRequest *next;
    WCHAR path[];
} FileRequest;
static FileRequest *first_file, *last_file;

static int queue_file(const COPYDATASTRUCT *data) {
    if (!data || data->dwData!=1 || !data->lpData || data->cbData<4 ||
        data->cbData>sizeof chosen || data->cbData%sizeof(WCHAR)) return 0;
    size_t n=data->cbData/sizeof(WCHAR);
    const WCHAR *path=data->lpData;
    if (wcsnlen(path,n)!=n-1) return 0;
    FileRequest *req=malloc(sizeof *req+data->cbData);
    if (!req) return 0;
    memcpy(req->path,path,data->cbData);
    req->next=NULL;
    if (last_file) last_file->next=req;
    else first_file=req;
    last_file=req;
    PostMessageW(frame,WM_NULL,0,0);
    return 1;
}

static int dequeue_file(void) {
    if (!first_file) return 0;
    FileRequest *req=first_file;
    first_file=req->next;
    if (!first_file) last_file=NULL;
    wcscpy_s(chosen,ARRAYSIZE(chosen),req->path);
    free(req);
    return 1;
}

static void forward_files(HWND previous) {
    int argc=0;
    WCHAR **args=CommandLineToArgvW(GetCommandLineW(),&argc);
    for (int i=1; args && i<argc; i++) {
        if (!wcscmp(args[i],L"--engine") || !wcscmp(args[i],L"--richedit")) continue;
        DWORD n=GetFullPathNameW(args[i],ARRAYSIZE(chosen),chosen,NULL);
        COPYDATASTRUCT data={1,(n+1)*sizeof(WCHAR),chosen};
        DWORD_PTR accepted=0;
        if (!n || n>=ARRAYSIZE(chosen) ||
            !SendMessageTimeoutW(previous,WM_COPYDATA,0,(LPARAM)&data,SMTO_ABORTIFHUNG,5000,&accepted) || !accepted)
            MessageBoxW(NULL,args[i],L"Could not open in Notepad Blood",MB_ICONWARNING);
    }
    if (args) LocalFree(args);
}
