#define UNICODE
#define COBJMACROS
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include "vendor/WebView2.h"

// One lazy controller per workspace. Only trusted scripts from the EXE
// execute. Notes cross the boundary as string messages, never as HTML.
static ICoreWebView2Controller *controller;
static ICoreWebView2 *view;
static HWND owner, fallback;
static WCHAR *note;
static RECT bounds;
static BOOL starting, ready, initialized, failed;
static HMODULE loader;

static void fail_preview(void) {
    if (!failed && owner) {
        failed=TRUE;
        if(controller) ICoreWebView2Controller_put_IsVisible(controller,FALSE);
        if (fallback) ShowWindow(fallback,SW_SHOWNA);
        MessageBoxW(owner,L"Diagram and math rendering needs the packaged WebView2Loader.dll and the Microsoft Edge WebView2 Runtime. The text preview is still available.",L"Markdown preview",MB_ICONWARNING);
    }
}
static void web_show(void) {
    BOOL use_web = fallback && note && ready && !failed;
    if (fallback) ShowWindow(fallback,use_web ? SW_HIDE : SW_SHOWNA);
    if (controller) ICoreWebView2Controller_put_IsVisible(controller,use_web);
}
void web_bounds(HWND pane) {
    fallback=pane;
    if (pane) {
        GetWindowRect(pane,&bounds);
        MapWindowPoints(HWND_DESKTOP,GetParent(pane),(POINT*)&bounds,2);
    }
    if (controller) {
        ICoreWebView2Controller_put_Bounds(controller,bounds);
        web_show();
    }
}
static void update(void) {
    if (!ready || !view || failed) return;
    if (FAILED(ICoreWebView2_PostWebMessageAsString(view,note ? note : L""))) {
        fail_preview();
        return;
    }
    ICoreWebView2Controller_put_Bounds(controller,bounds);
    web_show();
}

// These callback objects have static lifetime. The WebView2 runtime
// retains them through asynchronous initialization and navigation.
#define CALLBACK_OBJECT(T,name,uuid) \
    static HRESULT STDMETHODCALLTYPE name##_query(T *self, REFIID iid, void **out) { \
        GUID id; if (!out) return E_POINTER; *out=NULL; \
        if (FAILED(CLSIDFromString(uuid,&id))) return E_FAIL; \
        if (!IsEqualIID(iid,&IID_IUnknown) && !IsEqualIID(iid,&id)) return E_NOINTERFACE; \
        *out=self; return S_OK; \
    } \
    static ULONG STDMETHODCALLTYPE name##_retain(T *self) { (void)self; return 2; } \
    static ULONG STDMETHODCALLTYPE name##_release(T *self) { (void)self; return 1; } \
    static T##Vtbl name##_vtable={name##_query,name##_retain,name##_release,name##_invoke}; \
    static T name={&name##_vtable}

static HRESULT STDMETHODCALLTYPE loaded_invoke(ICoreWebView2ExecuteScriptCompletedHandler *self,HRESULT hr,LPCWSTR response) {
    if (!owner) return S_OK;
    if (FAILED(hr) || !response || wcscmp(response,L"true")) fail_preview();
    else { ready=TRUE; update(); }
    return S_OK;
}
CALLBACK_OBJECT(ICoreWebView2ExecuteScriptCompletedHandler,loaded,L"{49511172-cc67-4bca-9923-137112f4c4cc}");

static HRESULT STDMETHODCALLTYPE block_invoke(ICoreWebView2NavigationStartingEventHandler *self,ICoreWebView2 *sender,ICoreWebView2NavigationStartingEventArgs *args) {
    return ICoreWebView2NavigationStartingEventArgs_put_Cancel(args,TRUE);
}
CALLBACK_OBJECT(ICoreWebView2NavigationStartingEventHandler,block,L"{9adbe429-f36d-432b-9ddc-f8881fbd76e3}");

static HRESULT STDMETHODCALLTYPE navigated_invoke(ICoreWebView2NavigationCompletedEventHandler *self,ICoreWebView2 *sender,ICoreWebView2NavigationCompletedEventArgs *args) {
    if (!owner || ready || sender!=view) return S_OK;
    // The packages are injected into the static, blank document only.
    LPWSTR src=NULL;
    if (FAILED(ICoreWebView2_get_Source(view,&src)) || !src || wcscmp(src,L"about:blank")) {
        CoTaskMemFree(src); fail_preview(); return S_OK;
    }
    CoTaskMemFree(src);
    EventRegistrationToken token;
    if (FAILED(ICoreWebView2_add_NavigationStarting(view,&block,&token))) {
        fail_preview(); return S_OK;
    }
    for (int id=201; id<=203; ++id) {
        HRSRC r=FindResourceW(NULL,MAKEINTRESOURCEW(id),RT_RCDATA);
        if (!r) { fail_preview(); break; }
        const char *js=LockResource(LoadResource(NULL,r));
        DWORD bytes=SizeofResource(NULL,r);
        WCHAR *script=calloc((size_t)bytes+1,sizeof *script);
        if (!script || !MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,js,bytes,script,bytes) ||
            FAILED(ICoreWebView2_ExecuteScript(view,script,id==203 ? &loaded : NULL))) fail_preview();
        free(script);
        if (failed) break;
    }
    return S_OK;
}
CALLBACK_OBJECT(ICoreWebView2NavigationCompletedEventHandler,navigated,L"{d33a35bf-1c49-4f98-93ab-006e0533fe1c}");

static HRESULT STDMETHODCALLTYPE created_invoke(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler *self,HRESULT hr,ICoreWebView2Controller *result) {
    if (!owner) return S_OK;
    if (FAILED(hr) || !result) { fail_preview(); return S_OK; }
    controller=result;
    ICoreWebView2Controller_AddRef(controller);
    ICoreWebView2Controller_put_IsVisible(controller,FALSE);
    if (FAILED(ICoreWebView2Controller_get_CoreWebView2(controller,&view))) { fail_preview(); return S_OK; }
    ICoreWebView2Settings *settings=NULL;
    if (SUCCEEDED(ICoreWebView2_get_Settings(view,&settings))) {
        ICoreWebView2Settings_put_AreDevToolsEnabled(settings,FALSE);
        ICoreWebView2Settings_put_AreDefaultContextMenusEnabled(settings,FALSE);
        ICoreWebView2Settings_put_AreHostObjectsAllowed(settings,FALSE);
        ICoreWebView2Settings_put_AreDefaultScriptDialogsEnabled(settings,FALSE);
        ICoreWebView2Settings_Release(settings);
    }
    EventRegistrationToken token;
    if (FAILED(ICoreWebView2_add_NavigationCompleted(view,&navigated,&token)) ||
        FAILED(ICoreWebView2_NavigateToString(view,L"<!doctype html><meta charset=utf-8><meta http-equiv=\"Content-Security-Policy\" content=\"default-src 'none'; img-src data:; style-src 'unsafe-inline'; base-uri 'none'; form-action 'none'\"><body></body>")))
        fail_preview();
    return S_OK;
}
CALLBACK_OBJECT(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler,created,L"{6c4819f3-c9b7-4260-8127-c9f5bde7f68c}");

static HRESULT STDMETHODCALLTYPE environment_invoke(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler *self,HRESULT hr,ICoreWebView2Environment *env) {
    if (owner && (FAILED(hr) || !env || FAILED(ICoreWebView2Environment_CreateCoreWebView2Controller(env,owner,&created)))) fail_preview();
    return S_OK;
}
CALLBACK_OBJECT(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler,environment,L"{4e8a3389-c9d8-4bd2-b6b5-124fee6cc14d}");

void web_render(HWND host,const WCHAR *text,COLORREF bg,COLORREF fg,int zoom) {
    free(note); note=NULL;
    if (!text || failed) { update(); return; }
    size_t n=wcslen(text)+80;
    note=calloc(n,sizeof *note);
    if (!note) return;
    swprintf_s(note,n,L"#%02x%02x%02x #%02x%02x%02x %d\n%ls",
        GetRValue(bg),GetGValue(bg),GetBValue(bg),GetRValue(fg),GetGValue(fg),GetBValue(fg),zoom,text);
    if (starting) { update(); return; }
    owner=host;
    starting=TRUE;
    initialized=SUCCEEDED(CoInitializeEx(NULL,COINIT_APARTMENTTHREADED));
    WCHAR root[32768];
    DWORD len=GetEnvironmentVariableW(L"LOCALAPPDATA",root,ARRAYSIZE(root));
    loader=LoadLibraryExW(L"WebView2Loader.dll",NULL,LOAD_LIBRARY_SEARCH_APPLICATION_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    typedef HRESULT (STDAPICALLTYPE *CreateEnvironment)(PCWSTR,PCWSTR,ICoreWebView2EnvironmentOptions*,ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler*);
    CreateEnvironment create=loader ? (CreateEnvironment)GetProcAddress(loader,"CreateCoreWebView2EnvironmentWithOptions") : NULL;
    if (!initialized || !create || !len || len>=ARRAYSIZE(root)-40) { fail_preview(); return; }
    wcscat_s(root,ARRAYSIZE(root),L"\\NotepadBlood\\WebView");
    if (FAILED(create(NULL,root,NULL,&environment))) fail_preview();
}
void web_finish(void) {
    owner=fallback=NULL;
    if (controller) ICoreWebView2Controller_Close(controller);
    if (view) ICoreWebView2_Release(view);
    if (controller) ICoreWebView2Controller_Release(controller);
    if (initialized) CoUninitialize();
    controller=NULL; view=NULL;
    free(note); note=NULL;
    starting=initialized=ready=failed=FALSE;
}
