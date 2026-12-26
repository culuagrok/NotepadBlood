// IDs correspond to the code pages in legacy.blood. Keep reload and
// save separate so changing how bytes are read never rewrites the file.
static void legacy_menus(HMENU format) {
    const WCHAR *names[] = {
        L"Western (Windows-1252)", L"Western (ISO-8859-1)", L"Western (ISO-8859-15)",
        L"Central European (Windows-1250)", L"Cyrillic (Windows-1251)", L"Cyrillic (KOI8-R)",
        L"Greek (Windows-1253)", L"Turkish (Windows-1254)", L"Hebrew (Windows-1255)",
        L"Arabic (Windows-1256)", L"Thai (Windows-874)", L"Vietnamese (Windows-1258)",
        L"Japanese (Shift_JIS)", L"Japanese (EUC-JP)", L"Chinese (GBK)", L"Chinese (GB18030)",
        L"Chinese (Big5)", L"Korean (EUC-KR)", L"UTF-7", L"Japanese (ISO-2022-JP)"
    };
    HMENU save = submenu(format, L"Save with legacy encoding");
    HMENU load = submenu(format, L"Reload with legacy encoding");
    for (int i=0; i<ARRAYSIZE(names); i++) {
        item(save, 200+i, names[i]);
        item(load, 300+i, names[i]);
    }
}
