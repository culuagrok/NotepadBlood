#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <stdio.h>
#include <stdint.h>
#include <wchar.h>
#include <assert.h>
static HWND frame;
static int hidden,slot;
static WCHAR pref_file[MAX_PATH];
static void pref_warning(HWND a,const WCHAR*b) {}
static int pref_write(const WCHAR*a,const WCHAR*b,const WCHAR*c) {return 0;}
#include "../updates.h"
// Run only in the isolated folder created by scripts/test-updates.ps1.
int main(int argc,char **argv) {
    WCHAR expected[MAX_PATH], exe[MAX_PATH];
    assert(argc==2 && !strcmp(argv[1],"--disposable-update-test"));
    assert(GetFullPathNameW(L"update-test.exe",MAX_PATH,expected,NULL)<MAX_PATH);
    assert(GetModuleFileNameW(NULL,exe,MAX_PATH)<MAX_PATH);
    assert(!_wcsicmp(expected,exe));
    assert(wcsstr(exe,L"\\build\\update-test-"));

    UpdateCheck c={0};
    GetFullPathNameW(L"NotepadBlood.exe",MAX_PATH,c.source.path,NULL);
    WCHAR key[MAX_PATH];
    GetFullPathNameW(L"test.pub",MAX_PATH,key,NULL);
    assert(update_read(key,c.source.key,UPDATE_PUBLIC));
    GetFullPathNameW(L"settings.ini",MAX_PATH,pref_file,NULL);
    HANDLE config=CreateFileW(pref_file,GENERIC_WRITE,0,NULL,CREATE_NEW,0,NULL);
    DWORD written;
    assert(WriteFile(config,L"\xfeff",2,&written,NULL));
    CloseHandle(config);
    c.source.automatic=TRUE;
    assert(WritePrivateProfileStructW(L"Updates",L"Source",&c.source,sizeof(c.source),pref_file));
    UpdateSource retrieved={0};
    assert(update_source(&retrieved));
    assert(!memcmp(&retrieved,&c.source,sizeof(retrieved)));
    assert(!update_local(L"\\\\server\\folder\\test"));
    c.current=update_stamp(NULL);
    assert(c.current>0);
    const WCHAR *err=update_check(&c);
    if(err) fwprintf(stderr,L"error: %ls\n",err);
    assert(!err && c.available>c.current);
    UpdateCheck bad={.source=c.source,.current=c.current};
    bad.source.key[50]^=1;
    assert(update_check(&bad));
    free(bad.image);
    // Equal and older builds must leave the on-disk application untouched.
    uint64_t original=c.current;
    c.current=c.available;
    assert(!update_install(exe,&c));
    c.current++;
    assert(!update_install(exe,&c));
    c.current=original;
    assert(update_install(exe,&c));
    // Tamper with the isolated staged copy only after testing installation.
    FILE *changed=NULL;
    fopen_s(&changed,"NotepadBlood.exe","ab");
    assert(changed);
    fputc(42,changed);
    fclose(changed);
    UpdateCheck tampered={.source=c.source,.current=c.current};
    assert(update_check(&tampered));
    free(tampered.image);
    free(c.image);
    puts("Settings, local source, signature, wrong key, tamper, freshness and replacement passed.");
}
