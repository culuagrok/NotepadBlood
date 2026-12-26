#pragma once
#include <icu.h>

// Resolve Windows ICU lazily so editing still works on older systems.
#define RX_API(X) X(open) X(close) X(setText) X(setTimeLimit) X(findNext) X(start) X(end) X(groupCount)
#define RX_MEMBER(name) __typeof__(&uregex_##name) name;
static struct { RX_API(RX_MEMBER) } rx;
static int regex_available(void) {
    static int loaded;
    if (!loaded) {
        loaded = -1;
        HMODULE lib = LoadLibraryExW(L"icu.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!lib) return 0;
#define RX_LOAD(name) rx.name = (__typeof__(rx.name))GetProcAddress(lib,"uregex_" #name); if (!rx.name) return 0;
        RX_API(RX_LOAD)
        loaded = 1;
    }
    return loaded == 1;
}
#undef RX_LOAD
#undef RX_MEMBER
#undef RX_API

typedef struct {
    URegularExpression *re;
    UErrorCode status;
    int regex, groups;
} Pattern;

static int pattern_open(Pattern *p, const WCHAR *query, int regex, DWORD options) {
    if (!regex_available()) return 0;
    WCHAR expr[4096], *to = expr;
    if (options & FR_WHOLEWORD) { wcscpy_s(expr,ARRAYSIZE(expr),L"\\b(?:"); to += 5; }
    for (; *query; query++) {
        if (to >= expr + ARRAYSIZE(expr) - 8) return 0;
        if (!regex && wcschr(L"\\.^$|?*+()[]{}", *query)) *to++ = '\\';
        *to++ = *query;
    }
    if (options & FR_WHOLEWORD) { *to++ = ')'; *to++ = '\\'; *to++ = 'b'; }
    *to = 0;
    p->regex = regex;
    p->re = rx.open((const UChar *)expr,-1,UREGEX_MULTILINE |
                    (options & FR_MATCHCASE ? 0 : UREGEX_CASE_INSENSITIVE),NULL,&p->status);
    if (!p->re) return 0;
    rx.setTimeLimit(p->re,250,&p->status);
    p->groups = rx.groupCount(p->re,&p->status);
    return 1;
}

static void pattern_text(Pattern *p, WCHAR *text) {
    // Normalize RichEdit's CR to LF without changing character positions.
    for (WCHAR *s = text; *s; s++) if (*s == '\r') *s = '\n';
    rx.setText(p->re,(const UChar *)text,-1,&p->status);
}

static CHARRANGE pattern_group(Pattern *p, int group) {
    LONG a = rx.start(p->re,group,&p->status);
    LONG b = rx.end(p->re,group,&p->status);
    return (CHARRANGE){a,b};
}

static int pattern_next(Pattern *p, CHARRANGE *hit) {
    if (!rx.findNext(p->re,&p->status)) return 0;
    *hit = pattern_group(p,0);
    return U_SUCCESS(p->status);
}

typedef struct { WCHAR *text; size_t len, capacity; } EditBuffer;
static int edit_append(EditBuffer *b, const WCHAR *src, size_t n) {
    if (n > INT_MAX-1-b->len) return 0;
    size_t need = b->len+n+1;
    if (need > b->capacity) {
        size_t grow = max(need,b->capacity*2+128);
        WCHAR *tmp = realloc(b->text,grow*sizeof(WCHAR));
        if (!tmp) return 0;
        b->text = tmp;
        b->capacity = grow;
    }
    wmemcpy(b->text+b->len,src,n);
    b->len += n;
    b->text[b->len] = 0;
    return 1;
}

static int pattern_expand(Pattern *p, EditBuffer *b, WCHAR *src, const WCHAR *replacement) {
    if (!p->regex) return edit_append(b,replacement,wcslen(replacement));
    for (const WCHAR *s = replacement; *s; s++) {
        WCHAR ch = *s;
        if ((ch == '$' || ch == '\\') && s[1] >= '0' && s[1] <= '9') {
            int index = *++s - '0';
            if (s[1] >= '0' && s[1] <= '9' && index*10+s[1]-'0' <= p->groups)
                index = index*10 + (*++s-'0');
            if (index > p->groups) { p->status = U_INDEX_OUTOFBOUNDS_ERROR; return 0; }
            CHARRANGE g = pattern_group(p,index);
            if (U_FAILURE(p->status)) return 0;
            if (g.cpMin >= 0 && !edit_append(b,src+g.cpMin,g.cpMax-g.cpMin)) return 0;
            continue;
        }
        if (ch == '$' && s[1] == '$') ++s;
        if (ch == '\\' && s[1]) {
            ch = *++s;
            if (ch == 'n' || ch == 'r') ch = '\r';
            else if (ch == 't') ch = '\t';
            else if (ch != '$' && ch != '\\' && !edit_append(b,L"\\",1)) return 0;
        }
        if (!edit_append(b,&ch,1)) return 0;
    }
    return 1;
}
