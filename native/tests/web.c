// Package this test with scripts/icon.ps1 and place WebView2Loader.dll beside it.
#include "../web.c"

static int success;
static HRESULT STDMETHODCALLTYPE inspected_invoke(ICoreWebView2ExecuteScriptCompletedHandler *self,HRESULT hr,LPCWSTR response) {
    if (response && !wcscmp(response,L"true")) success=1;
    return S_OK;
}
CALLBACK_OBJECT(ICoreWebView2ExecuteScriptCompletedHandler,inspected,L"{49511172-cc67-4bca-9923-137112f4c4cc}");

int main(void) {
    HWND host=CreateWindowExW(0,L"STATIC",L"",WS_OVERLAPPEDWINDOW,0,0,800,600,NULL,NULL,NULL,NULL);
    HWND pane=CreateWindowExW(0,L"STATIC",L"",WS_CHILD|WS_VISIBLE,300,0,450,520,host,NULL,NULL,NULL);
    web_bounds(pane);
    web_render(host,L"# Test\n<img src=x> $x^2$\n$$\\frac{1}{3}$$\n~~~mermaid\ngraph LR\nA-->B\n~~~",0,0xffffff,100);
    for (int i=0;i<500 && !success && !failed;i++) {
        MSG msg;
        while (PeekMessageW(&msg,NULL,0,0,PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (ready && i%10==0)
            ICoreWebView2_ExecuteScript(view,
              L"document.images.length===3 && [...document.images].every(i=>i.naturalWidth>0 && i.src.startsWith('data:image/svg+xml')) && document.body.textContent.includes('<img src=x>')",&inspected);
        Sleep(25);
    }
    printf("WebView2 ready %d, verified SVG images %d\n",ready,success);
    web_finish();
    DestroyWindow(host);
    return !success;
}
