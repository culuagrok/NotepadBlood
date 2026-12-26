// .tools/llvm/bin/clang.exe native/tests/background.c -luser32 -lgdi32 -lcomdlg32 -lole32 -lwindowscodecs -o build/background-test.exe
#define UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <wchar.h>
static HWND frame,editor;
static int flags;
static WCHAR pref_file[MAX_PATH];
typedef struct { COLORREF page; } Colors;
static Colors colors(void) { return (Colors){0xffffff}; }
static Colors prefs_colors(Colors c) { return c; }
static int pref_write(const WCHAR *s,const WCHAR *key,const WCHAR *v) {
    return WritePrivateProfileStringW(s,key,v,pref_file);
}
static void pref_warning(HWND h,const WCHAR *msg) { abort(); }
static HWND search_control(HWND h,WCHAR *c,WCHAR *l,int i,DWORD s,int x,int y,int w,int z) { return NULL; }
#include "../background.h"
#define CHECK(x) do { if (!(x)) {fprintf(stderr,"failed line %d: %s\n",__LINE__,#x); exit(1);} } while (0)

int main(void) {
    WCHAR temp[MAX_PATH];
    CHECK(GetTempPathW(MAX_PATH,temp) && GetTempFileNameW(temp,L"nbg",0,pref_file));
    Background b={.opacity=50,.scale=100,.position=4,.original=1};
    CHECK(GetFullPathNameW(L"docs\\editor.png",ARRAYSIZE(b.path),b.path,NULL));
    CHECK(background_save(2,&b));
    background_init();
    CHECK(DeleteFileW(pref_file));
    flags=8;
    CHECK(background_group()==1 && !background_active());
    flags=12;
    CHECK(background_group()==2 && background_active());
    CHECK(backgrounds[2].opacity==50 && backgrounds[2].position==4 && backgrounds[2].original==1);
    CHECK(background_decode(backgrounds[2].path,&background.image));
    CHECK(background.image.width && background.image.height && background.image.pixels);
    background_finish();
    DWORD sample[]={0xffff0000,0xff0000ff}, layer[8];
    BackgroundImage image={sample,2,1};
    background_render(&b,image,0xffffff,layer,4,2);
    CHECK(layer[0]==0xffffff && layer[5]==0xffffff && layer[6]==0xff8080 && layer[7]==0x8080ff);
    b.repeat=1;
    b.opacity=100;
    background_render(&b,image,0xffffff,layer,4,2);
    CHECK(layer[0]==0xff0000 && layer[2]==layer[0] && layer[7]==0xff);
    CHECK(background_blend(0,0x123456,100)==0x123456);
    puts("WIC decoding, mode settings, placement, opacity and repeat passed");
    return 0;
}
