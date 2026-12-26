// Use real Win32 global memory with a process-local clipboard. This exercises
// busy and empty clipboard paths without replacing the interactive clipboard.
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objbase.h>
#include <assert.h>
#include <stdio.h>
#include <wchar.h>

static HGLOBAL stored;
static bool busy;
static BOOL test_empty() {
    if (stored) GlobalFree(stored);
    stored = NULL;
    return TRUE;
}

#define OpenClipboard(owner) (!busy)
#define CloseClipboard() ((void)0)
#define EmptyClipboard() test_empty()
#define SetClipboardData(format, mem) (stored = (mem))
#define GetClipboardData(format) stored
#define IsClipboardFormatAvailable(format) (stored != NULL)
#include "../viewport.cpp"

static void verify_clipboard_unicode(HWND hwnd) {
    const wchar_t *sample = L"H\u1ed9i An \U0001f4dd\r\n\u4e2d\u6587";
    uint32_t slen = (uint32_t)wcslen(sample);
    assert(np_clipboard_set_utf16(hwnd, sample, slen));
    wchar_t buf[128] = { 0 };
    uint32_t got = np_clipboard_get_utf16(hwnd, buf, 128);
    assert(got == slen);
    assert(wcscmp(buf, sample) == 0);
}

int main(void) {
    wchar_t buf[128] = {};
    assert(np_clipboard_get_utf16(NULL, buf, 128) == 0);
    verify_clipboard_unicode(NULL);
    uint32_t length = np_clipboard_get_utf16(NULL, NULL, 0);
    assert(length > 0);
    busy = true;
    assert(np_clipboard_get_utf16(NULL, buf, 128) == 0);
    assert(!np_clipboard_set_utf16(NULL, L"ignored", 7));
    busy = false;
    assert(np_clipboard_get_utf16(NULL, buf, 128) == length);
    test_empty();
    puts("Clipboard adapter Unicode round trip, unavailable and busy cases passed");
    return 0;
}
