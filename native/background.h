#pragma once
#include <wincodec.h>

// The file is closed as soon as WIC has decoded frame zero. Store only the
// active group's pixels and the current viewport's composited page.
typedef struct {
    WCHAR path[2048];
    int opacity, scale, position, repeat, original;
} Background;
static Background backgrounds[3];
static const WCHAR *background_sections[]={L"Normal image",L"Sticky image",L"Paper image"};
typedef struct { DWORD *pixels; UINT width,height; } BackgroundImage;
static struct {
    int loaded, width, height;
    BackgroundImage image;
    DWORD page, *layer, *pixels;
    HBITMAP bitmap;
} background;

static int background_group(void) { return flags&4 ? 2 : flags&8 ? 1 : 0; }
static int background_active(void) {
    const Background *b=backgrounds+background_group();
    return *b->path && b->opacity>0;
}

static int background_decode(const WCHAR *path, BackgroundImage *out) {
    if (!path[0] || path[1]!=':' || path[2]!='\\') return 0;
    HRESULT hr=CoInitializeEx(NULL,COINIT_APARTMENTTHREADED);
    if (FAILED(hr) && hr!=RPC_E_CHANGED_MODE) return 0;
    IWICImagingFactory *factory=NULL;
    IWICBitmapDecoder *decoder=NULL;
    IWICBitmapFrameDecode *first=NULL;
    IWICFormatConverter *convert=NULL;
    int ok=0;
    UINT w,h;
    if (FAILED(CoCreateInstance(&CLSID_WICImagingFactory,NULL,CLSCTX_INPROC_SERVER,
                                &IID_IWICImagingFactory,(void**)&factory))) goto done;
    if (FAILED(factory->lpVtbl->CreateDecoderFromFilename(factory,path,NULL,GENERIC_READ,
        WICDecodeMetadataCacheOnDemand,&decoder))) goto done;
    GUID format;
    if (FAILED(decoder->lpVtbl->GetContainerFormat(decoder,&format)) ||
        (!IsEqualGUID(&format,&GUID_ContainerFormatPng) && !IsEqualGUID(&format,&GUID_ContainerFormatJpeg) &&
         !IsEqualGUID(&format,&GUID_ContainerFormatGif))) goto done;
    if (FAILED(decoder->lpVtbl->GetFrame(decoder,0,&first)) ||
        FAILED(first->lpVtbl->GetSize(first,&w,&h)) || !w || !h || (uint64_t)w*h>32000000) goto done;
    if (FAILED(factory->lpVtbl->CreateFormatConverter(factory,&convert)) ||
        FAILED(convert->lpVtbl->Initialize(convert,(IWICBitmapSource*)first,&GUID_WICPixelFormat32bppPBGRA,
            WICBitmapDitherTypeNone,NULL,0,WICBitmapPaletteTypeCustom))) goto done;
    DWORD *pixels=malloc(w*h*4);
    if (!pixels) goto done;
    if (FAILED(convert->lpVtbl->CopyPixels(convert,NULL,w*4,w*h*4,(BYTE*)pixels))) { free(pixels); goto done; }
    *out=(BackgroundImage){pixels,w,h};
    ok=1;
done:
    if (convert) convert->lpVtbl->Release(convert);
    if (first) first->lpVtbl->Release(first);
    if (decoder) decoder->lpVtbl->Release(decoder);
    if (factory) factory->lpVtbl->Release(factory);
    if (SUCCEEDED(hr)) CoUninitialize();
    return ok;
}

static void background_finish(void) {
    if (background.bitmap) DeleteObject(background.bitmap);
    free(background.layer);
    free(background.image.pixels);
    memset(&background,0,sizeof background);
}

static int background_read(const WCHAR *section,const WCHAR *name,int def,int low,int high) {
    int value=(int)GetPrivateProfileIntW(section,name,def,pref_file);
    return value>=low && value<=high ? value : def;
}
static void background_init(void) {
    for (int i=0;i<3;i++) {
        Background *b=backgrounds+i;
        *b=(Background){.opacity=20,.scale=100};
        if (!*pref_file) continue;
        const WCHAR *s=background_sections[i];
        GetPrivateProfileStringW(s,L"File",L"",b->path,ARRAYSIZE(b->path),pref_file);
        b->opacity=background_read(s,L"Opacity",20,0,100);
        b->scale=background_read(s,L"Scale",100,1,500);
        b->position=background_read(s,L"Placement",0,0,4);
        b->repeat=background_read(s,L"Repeat",0,0,1);
        b->original=background_read(s,L"Original",0,0,1);
    }
}

static int background_save(int group, const Background *b) {
    const WCHAR *section=background_sections[group];
    const WCHAR *keys[]={L"Opacity",L"Scale",L"Placement",L"Repeat",L"Original"};
    int values[]={b->opacity,b->scale,b->position,b->repeat,b->original};
    for (int i=0;i<5;i++) {
        WCHAR num[16];
        swprintf(num,ARRAYSIZE(num),L"%d",values[i]);
        if (!pref_write(section,keys[i],num)) return 0;
    }
    return pref_write(section,L"File",b->path);
}

// Input is premultiplied BGRA. Compute the page under the image exactly
// once per size, theme or configuration change.
static DWORD background_blend(DWORD image,DWORD page,int opacity) {
    int remain=25500-(image>>24)*opacity;
    DWORD result=0;
    for (int shift=0;shift<=16;shift+=8) {
        int color=(((image>>shift)&255)*opacity*255+((page>>shift)&255)*remain+12750)/25500;
        result|=(DWORD)min(255,color)<<shift;
    }
    return result;
}

static void background_render(const Background *b, BackgroundImage image, DWORD page,
                              DWORD *layer,int width,int height) {
    double ratio=b->original ? 1.0 : min((double)width/image.width,(double)height/image.height);
    ratio*=b->scale/100.0;
    int w=(int)(ratio*image.width+0.5), h=(int)(ratio*image.height+0.5);
    if (w<1) w=1;
    if (h<1) h=1;
    int left=b->position==0?(width-w)/2:(b->position%2?0:width-w);
    int top=b->position==0?(height-h)/2:(b->position<=2?0:height-h);
    for (int y=0;y<height;y++) {
        int dy=b->repeat ? y%h : y-top;
        int row=(dy<0 || dy>=h) ? -1 : (int)((int64_t)dy*image.height/h)*image.width;
        for (int x=0;x<width;x++) {
            int dx=b->repeat ? x%w : x-left;
            DWORD color=page;
            if (row>=0 && dx>=0 && dx<w) {
                int col=(int)((int64_t)dx*image.width/w);
                color=background_blend(image.pixels[row+col],page,b->opacity);
            }
            *layer++=color;
        }
    }
}

static void background_paint(HWND h) {
    if (!background_active()) return;
    RECT r;
    GetClientRect(h,&r);
    int width=r.right,height=r.bottom;
    if (width<=0 || height<=0 || (int64_t)width*height>16000000) return;
    int group=background_group();
    Background *b=backgrounds+group;
    if (background.loaded!=group+1) {
        background_finish();
        background.loaded=group+1;
        background_decode(b->path,&background.image);
    }
    if (!background.image.pixels) return;
    COLORREF c=prefs_colors(colors()).page;
    DWORD page=RGB(GetBValue(c),GetGValue(c),GetRValue(c));
    if (background.width!=width || background.height!=height || background.page!=page) {
        if (background.bitmap) DeleteObject(background.bitmap);
        free(background.layer);
        BITMAPINFO info={.bmiHeader={sizeof(BITMAPINFOHEADER),width,-height,1,32,BI_RGB}};
        background.bitmap=CreateDIBSection(NULL,&info,DIB_RGB_COLORS,(void**)&background.pixels,NULL,0);
        background.layer=malloc(width*height*4);
        if (!background.bitmap || !background.layer) { background_finish(); return; }
        background_render(b,background.image,page,background.layer,width,height);
        background.width=width;
        background.height=height;
        background.page=page;
    }
    HDC dc=GetDC(h);
    if (!dc) return;
    HDC mem=CreateCompatibleDC(dc);
    if (mem) {
        HGDIOBJ old=SelectObject(mem,background.bitmap);
        BOOL caret=GetFocus()==h && HideCaret(h);
        if (BitBlt(mem,0,0,width,height,dc,0,0,SRCCOPY)) {
            GdiFlush();
            // Leave all text, highlighting, and selection pixels intact.
            for (int i=0;i<width*height;i++)
                if ((background.pixels[i]&0xffffff)==page) background.pixels[i]=background.layer[i];
            BitBlt(dc,0,0,width,height,mem,0,0,SRCCOPY);
        }
        if (caret) ShowCaret(h);
        SelectObject(mem,old);
        DeleteDC(mem);
    }
    ReleaseDC(h,dc);
}

static INT_PTR CALLBACK background_window(HWND dlg,UINT msg,WPARAM wp,LPARAM lp) {
    Background *b=(Background*)GetWindowLongPtrW(dlg,DWLP_USER);
    if (msg==WM_INITDIALOG) {
        b=(Background*)lp;
        SetWindowLongPtrW(dlg,DWLP_USER,lp);
        SetWindowTextW(dlg,L"Background image");
        WCHAR *labels[]={L"Applies to normal notes",L"Applies to sticky notes",L"Applies to Paper Mode"};
        search_control(dlg,L"STATIC",labels[background_group()],10,0,10,10,266,12);
        search_control(dlg,L"EDIT",b->path,11,WS_BORDER|ES_READONLY|ES_AUTOHSCROLL,10,26,264,14);
        search_control(dlg,L"BUTTON",L"&Choose image...",12,0,10,45,88,16);
        search_control(dlg,L"BUTTON",L"&Remove",13,0,104,45,55,16);
        search_control(dlg,L"STATIC",L"&Opacity (%)",14,0,10,72,65,13);
        search_control(dlg,L"EDIT",L"",15,WS_BORDER|ES_NUMBER,80,70,40,14);
        SetDlgItemInt(dlg,15,b->opacity,FALSE);
        search_control(dlg,L"STATIC",L"&Size (%)",16,0,149,72,56,13);
        search_control(dlg,L"EDIT",L"",17,WS_BORDER|ES_NUMBER,211,70,63,14);
        SetDlgItemInt(dlg,17,b->scale,FALSE);
        search_control(dlg,L"STATIC",L"&Placement",18,0,10,95,67,13);
        HWND list=search_control(dlg,L"COMBOBOX",L"",19,CBS_DROPDOWNLIST,80,93,117,98);
        const WCHAR *names[]={L"Center",L"Top left",L"Top right",L"Bottom left",L"Bottom right"};
        for (int i=0;i<5;i++) SendMessageW(list,CB_ADDSTRING,0,(LPARAM)names[i]);
        SendMessageW(list,CB_SETCURSEL,b->position,0);
        search_control(dlg,L"BUTTON",L"Repeat &pattern",20,BS_AUTOCHECKBOX,10,116,105,14);
        search_control(dlg,L"BUTTON",L"Use original size before scaling",21,BS_AUTOCHECKBOX,120,116,154,14);
        CheckDlgButton(dlg,20,b->repeat);
        CheckDlgButton(dlg,21,b->original);
        EnableWindow(list,!b->repeat);
        search_control(dlg,L"BUTTON",L"OK",IDOK,BS_DEFPUSHBUTTON,164,139,52,16);
        search_control(dlg,L"BUTTON",L"Cancel",IDCANCEL,0,222,139,52,16);
        SetFocus(GetDlgItem(dlg,12));
        return FALSE;
    }
    if (msg!=WM_COMMAND || !b) return FALSE;
    switch (LOWORD(wp)) {
    case 12: {
        WCHAR path[ARRAYSIZE(b->path)]={0};
        OPENFILENAMEW open={.lStructSize=sizeof open,.hwndOwner=dlg,.lpstrFile=path,.nMaxFile=ARRAYSIZE(path),
            .lpstrFilter=L"Images (PNG, JPEG, GIF)\0*.png;*.jpg;*.jpeg;*.gif\0",
            .Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR|OFN_HIDEREADONLY|OFN_PATHMUSTEXIST};
        if (GetOpenFileNameW(&open)) {
            wcscpy_s(b->path,ARRAYSIZE(b->path),path);
            SetDlgItemTextW(dlg,11,path);
        }
        return TRUE;
    }
    case 13: b->path[0]=0; SetDlgItemTextW(dlg,11,L""); return TRUE;
    case 20: EnableWindow(GetDlgItem(dlg,19),!IsDlgButtonChecked(dlg,20)); return TRUE;
    case IDOK: {
        BOOL valid;
        UINT opacity=GetDlgItemInt(dlg,15,&valid,FALSE);
        UINT scale=GetDlgItemInt(dlg,17,NULL,FALSE);
        if (!valid || opacity>100 || !scale || scale>500) {
            pref_warning(dlg,L"Enter opacity from 0 to 100 and size from 1 to 500.");
            return TRUE;
        }
        b->scale=scale;
        b->opacity=opacity;
        b->repeat=IsDlgButtonChecked(dlg,20);
        b->original=IsDlgButtonChecked(dlg,21);
        b->position=(int)SendDlgItemMessageW(dlg,19,CB_GETCURSEL,0,0);
        BackgroundImage image={0};
        if (*b->path && !background_decode(b->path,&image)) {
            pref_warning(dlg,L"Choose a readable local PNG, JPEG or GIF up to 32 megapixels.");
            return TRUE;
        }
        int group=background_group();
        background_finish();
        background.loaded=group+1;
        background.image=image;
        backgrounds[group]=*b;
        if (!background_save(group,b)) pref_warning(dlg,L"Applied, but the settings could not be saved.");
        if (editor) InvalidateRect(editor,NULL,FALSE);
        EndDialog(dlg,IDOK);
        return TRUE;
    }
    case IDCANCEL: EndDialog(dlg,IDCANCEL); return TRUE;
    }
    return FALSE;
}

static void background_dialog(void) {
    Background b=backgrounds[background_group()];
    struct { DLGTEMPLATE dialog; WORD menu,cls,title; } layout={
        {WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME|DS_CENTER,0,0,0,0,284,165},0,0,0
    };
    DialogBoxIndirectParamW(GetModuleHandleW(NULL),&layout.dialog,frame,background_window,(LPARAM)&b);
}
