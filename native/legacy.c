#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <limits.h>
#include <stdint.h>

// Code page 50220 requires zero flags and Windows may silently consume
// malformed escapes. Validate the 7-bit stream and JIS pairs first.
static int valid_jis(const unsigned char *s, size_t n) {
    int paired = 0;
    for (size_t i=0; i<n; i++) {
        unsigned char c=s[i];
        if (c==0x1b) {
            if (i+2>=n) return 0;
            unsigned char mode=s[++i], set=s[++i];
            if (mode=='$' && (set=='B' || set=='@')) paired=1;
            else if (mode=='(' && (set=='B' || set=='J')) paired=0;
            else return 0;
        } else if (paired) {
            if (c<0x21 || c>0x7e || ++i>=n || s[i]<0x21 || s[i]>0x7e) return 0;
            // Reject unassigned codes before Windows substitutes '?'.
            if (c>0x74 || (c>=0x29 && c<=0x2f)) return 0;
        } else if (c>=0x80 || c==0x0e || c==0x0f) return 0;
    }
    return 1;
}

// A zero-capacity destination asks Windows for the exact allocation size.
// Blood checks saves by decoding the result to reject best-fit mappings.
uint64_t np_legacy_decode(int cp, const char *src, size_t n, WCHAR *dst, size_t cap) {
    if (!n || n > INT_MAX || cap > INT_MAX) return 0;
    if (cp==50220 && !valid_jis((const unsigned char*)src,n)) return 0;
    return MultiByteToWideChar(cp, cp==50220 ? 0 : MB_ERR_INVALID_CHARS, src, (int)n,
                               cap ? dst : NULL, (int)cap);
}

uint64_t np_legacy_encode(int cp, const WCHAR *src, size_t n, char *dst, size_t cap) {
    if (!n || n > INT_MAX || cap > INT_MAX) return 0;
    BOOL replaced = FALSE;
    // GB18030 and ISO-2022-JP use an explicit round-trip check in Blood.
    int plain = cp == 54936 || cp == 50220;
    int count = WideCharToMultiByte(cp, plain ? 0 : WC_NO_BEST_FIT_CHARS,
                                    src, (int)n, cap ? dst : NULL, (int)cap,
                                    NULL, plain ? NULL : &replaced);
    return replaced ? 0 : count;
}
