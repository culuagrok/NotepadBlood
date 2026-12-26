#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <limits.h>
#include <stdint.h>

// A zero-capacity destination asks Windows for the exact allocation size.
// Blood checks saves by decoding the result to reject best-fit mappings.
uint64_t np_legacy_decode(int cp, const char *src, size_t n, WCHAR *dst, size_t cap) {
    if (!n || n > INT_MAX || cap > INT_MAX) return 0;
    return MultiByteToWideChar(cp, MB_ERR_INVALID_CHARS, src, (int)n,
                               cap ? dst : NULL, (int)cap);
}

uint64_t np_legacy_encode(int cp, const WCHAR *src, size_t n, char *dst, size_t cap) {
    if (!n || n > INT_MAX || cap > INT_MAX) return 0;
    BOOL replaced = FALSE;
    // GB18030 forbids lpUsedDefaultChar and WC_NO_BEST_FIT_CHARS.
    int count = WideCharToMultiByte(cp, cp == 54936 ? 0 : WC_NO_BEST_FIT_CHARS,
                                    src, (int)n, cap ? dst : NULL, (int)cap,
                                    NULL, cp == 54936 ? NULL : &replaced);
    return replaced ? 0 : count;
}
