#pragma once

// Keep RichEdit in TM_PLAINTEXT. Tint glyph pixels after painting instead of
// changing the selection, character formatting, undo stack or clipboard data.
enum SyntaxLanguage { SynNone, SynCode, SynHash, SynSQL, SynJSON, SynMarkup };
enum SyntaxToken { SynPlain, SynKeyword, SynString, SynNumber, SynComment, SynKey };

static int syntax_language(const WCHAR *title) {
    const WCHAR *ext = wcsrchr(title,L'.');
    if (!ext || !ext[1] || wcslen(ext)>12) return SynNone;
    static const WCHAR *extensions[] = {
        L"", L".c.h.cc.cpp.hpp.cs.go.rs.java.kt.swift.js.jsx.ts.tsx.mjs.css.php.blood.",
        L".py.rb.sh.ps1.yaml.yml.toml.ini.", L".sql.", L".json.jsonc.", L".html.htm.xml.svg."
    };
    WCHAR name[16];
    swprintf(name,ARRAYSIZE(name),L"%ls.",ext);
    CharLowerBuffW(name,(DWORD)wcslen(name));
    for (int i=1; i<ARRAYSIZE(extensions); ++i)
        if (wcsstr(extensions[i],name)) return i;
    return SynNone;
}

static int syntax_word(WCHAR c) {
    return (c>=L'a' && c<=L'z') || (c>=L'A' && c<=L'Z') || c==L'_' || c>=128;
}

static int syntax_keyword(const WCHAR *start, int len, int lang) {
    if (len>20) return 0;
    WCHAR word[24] = L" ";
    wmemcpy(word+1,start,len);
    word[len+1]=L' ';
    if (lang==SynSQL) CharLowerBuffW(word+1,len);
    const WCHAR *list = lang==SynSQL ?
        L" select from where as by order group join left right inner outer on having distinct limit create "
        L"table drop insert into values update set delete alter index asc desc union not and or null is like in " :
        L" abstract as async await bool boolean break case catch char class const continue def default defer do "
        L"double else elif enum except export extends false False final finally float fn for foreach from func "
        L"function go if implements import in int interface lambda let long match mod mut namespace new nil None "
        L"null package private protected pub public raise return self short static str string struct switch this "
        L"throw true True try type typeof unsigned use var void while with yield and or not needs fails ";
    return wcsstr(list,word)!=NULL;
}

// Input contains RichEdit's single-CR line breaks. The final NUL is a sentinel.
static void syntax_scan(const WCHAR *s, int lang, BYTE *tokens) {
    for (int i=0; s[i]; ) {
        int start=i, type=SynPlain;
        WCHAR c=s[i++], next=s[i];
        if ((c==L'#' && lang==SynHash) || (c==L'-' && next==L'-' && lang==SynSQL)
            || (c==L'/' && next==L'/' && (lang==SynCode || lang==SynJSON))) {
            type=SynComment;
            i+=(int)wcscspn(s+i,L"\r\n");
        } else if ((c==L'/' && next==L'*' && lang!=SynHash) ||
                   (c==L'<' && lang==SynMarkup && !wcsncmp(s+i,L"!--",3))) {
            type=SynComment;
            const WCHAR *end=c==L'<'? L"-->" : L"*/";
            const WCHAR *p=wcsstr(s+i+(c==L'<'?3:1),end);
            i=p ? (int)(p-s+wcslen(end)) : (int)wcslen(s);
        } else if (c==L'"' || c==L'\'' || c==L'`') {
            type=SynString;
            while (s[i] && (c==L'`' || (s[i]!=L'\r' && s[i]!=L'\n'))) {
                if (s[i]==L'\\' && s[i+1]) { i+=2; continue; }
                if (s[i++]==c) break;
            }
            if (lang==SynJSON && s[i+wcsspn(s+i,L" \t")]==L':') type=SynKey;
        } else if (c>=L'0' && c<=L'9') {
            type=SynNumber;
            i+=(int)wcsspn(s+i,L"0123456789abcdefABCDEFxX._");
        } else if (syntax_word(c)) {
            while (syntax_word(s[i]) || (s[i]>=L'0' && s[i]<=L'9')) ++i;
            if (lang==SynMarkup) {
                if (start && (s[start-1]==L'<' || s[start-1]==L'/')) type=SynKeyword;
                else if (s[i]==L'=') type=SynKey;
            } else if (syntax_keyword(s+start,i-start,lang)) type=SynKeyword;
            else if (s[i]==L'(' || (lang==SynHash && s[i]==L':')) type=SynKey;
        }
        memset(tokens+start,type,i-start);
    }
}

static POINTL syntax_pos(HWND h, int at) {
    POINTL pt={0};
    SendMessageW(h,EM_POSFROMCHAR,(WPARAM)&pt,at);
    return pt;
}

static void syntax_tint(DWORD *bits,int stride,RECT r,COLORREF page,COLORREF ink,int kind) {
    static const DWORD light[]={0,0x7435b5,0xa53913,0x0657bb,0x257044,0x006877};
    static const DWORD dark[]={0,0xd2a4ff,0xffb597,0x87c1ff,0x96cb94,0x67dbda};
    int bg=GetGValue(page), delta=GetGValue(ink)-bg;
    if (!delta) return;
    DWORD color=(delta<0?light:dark)[kind];
    int red=GetRValue(page), blue=GetBValue(page);
    for (int y=r.top; y<r.bottom; ++y) {
        DWORD *line=bits+y*stride;
        for (int x=r.left; x<r.right; ++x) {
            DWORD p=line[x];
            int alpha=(GetGValue(p)-bg)*255/delta;
            if (alpha<=0 || alpha>255) continue;
            // Only recolor pixels between the page and normal text colors.
            if (abs((int)GetBValue(p)-red-(GetRValue(ink)-red)*alpha/255)>24 ||
                abs((int)GetRValue(p)-blue-(GetBValue(ink)-blue)*alpha/255)>24) continue;
            line[x]=RGB(blue+(GetRValue(color)-blue)*alpha/255,
                        bg+(GetGValue(color)-bg)*alpha/255,
                        red+(GetBValue(color)-red)*alpha/255);
        }
    }
}

static int syntax_current(HWND h) {
    if (!prefs.highlight || (flags&4) || !IsWindowVisible(h)) return SynNone;
    WCHAR title[512];
    TCITEMW item={.mask=TCIF_TEXT,.pszText=title,.cchTextMax=ARRAYSIZE(title)};
    if (!TabCtrl_GetItem(tabs,TabCtrl_GetCurSel(tabs),&item)) return SynNone;
    return syntax_language(title);
}

static void syntax_changed(HWND h) {
    if (syntax_current(h)) InvalidateRect(h,NULL,FALSE);
}

static void syntax_draw(HWND h,HDC dc,int lang) {
    RECT area;
    GetClientRect(h,&area);
    int width=area.right,height=area.bottom;
    if (!width || !height || (int64_t)width*height>10000000) return;
    // Bound work on giant files and pathological single lines.
    int line=(int)SendMessageW(h,EM_GETFIRSTVISIBLELINE,0,0);
    int start=(int)SendMessageW(h,EM_LINEINDEX,line,0);
    POINTL last={width,height};
    int end=(int)SendMessageW(h,EM_CHARFROMPOS,0,(LPARAM)&last);
    if (start<0 || end<start || end>INT_MAX-256 || end-start>32768) return;
    int from=max(0,start-4096);
    WCHAR *text=calloc(end-from+258,sizeof(WCHAR));
    BYTE *tokens=calloc(end-from+258,1);
    if (!text || !tokens) goto cleanup;
    TEXTRANGEW range={{from,end+256},text};
    int n=(int)SendMessageW(h,EM_GETTEXTRANGE,0,(LPARAM)&range);
    if (n<=0) goto cleanup;
    syntax_scan(text,lang,tokens);
    CHARRANGE selected;
    SendMessageW(h,EM_EXGETSEL,0,(LPARAM)&selected);
    Colors c=prefs_colors(colors());
    HDC buffer=CreateCompatibleDC(dc);
    BITMAPINFO info={.bmiHeader={sizeof(BITMAPINFOHEADER),width,-height,1,32,BI_RGB}};
    DWORD *pixels=NULL;
    HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,(void**)&pixels,NULL,0);
    if (dc && buffer && bitmap) {
        HGDIOBJ old=SelectObject(buffer,bitmap);
        BOOL caret=GetFocus()==h && HideCaret(h);
        if (BitBlt(buffer,0,0,width,height,dc,0,0,SRCCOPY)) {
            GdiFlush();
            int top=start;
            while (top<from+n) {
                POINTL first=syntax_pos(h,top);
                if (first.y>=height) break;
                int next=(int)SendMessageW(h,EM_LINEINDEX,++line,0);
                int bottom=next>top ? syntax_pos(h,next).y : height;
                int stop=next>top ? min(next,from+n) : from+n;
                for (int i=top; i<stop;) {
                    int a=i, kind=tokens[i-from];
                    while (i<stop && tokens[i-from]==kind) ++i;
                    if (!kind || (selected.cpMin!=selected.cpMax && a<selected.cpMax && i>selected.cpMin)) continue;
                    POINTL left=syntax_pos(h,a),right=syntax_pos(h,i);
                    if (left.x>=width) break;
                    RECT r={max(0,left.x),max(0,first.y),right.y==left.y?min(width,right.x):width,min(height,bottom)};
                    if (r.left<r.right) syntax_tint(pixels,width,r,c.page,c.ink,kind);
                }
                if (next<=top) break;
                top=next;
            }
            BitBlt(dc,0,0,width,height,buffer,0,0,SRCCOPY);
        }
        if (caret) ShowCaret(h);
        SelectObject(buffer,old);
    }
    if (bitmap) DeleteObject(bitmap);
    if (buffer) DeleteDC(buffer);

cleanup:
    free(text);
    free(tokens);
}

static void syntax_paint(HWND h) {
    int lang=syntax_current(h);
    if (!lang) return;
    HDC dc=GetDC(h);
    if (dc) {
        syntax_draw(h,dc,lang);
        ReleaseDC(h,dc);
    }
}
