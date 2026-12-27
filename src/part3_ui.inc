// =====================================================================
//  Part 3: user interface (Win32, Hebrew right-to-left, light/dark, tray)
// =====================================================================
static HINSTANCE g_hInst;
static int g_dpi = 96;
static int S(int v) { return MulDiv(v, g_dpi, 96); }

struct Pal { COLORREF bg, side, card, fg, sub, line, accent; };
static const Pal PAL_LIGHT = { RGB(0xF4,0xF6,0xF8), RGB(0x0E,0x1A,0x2B), RGB(0xFF,0xFF,0xFF), RGB(0x0E,0x1A,0x2B), RGB(0x6B,0x72,0x80), RGB(0xE3,0xE8,0xEE), RGB(0x2F,0xB5,0xA3) };
static const Pal PAL_DARK  = { RGB(0x0B,0x12,0x20), RGB(0x06,0x0B,0x14), RGB(0x13,0x1D,0x2E), RGB(0xE8,0xED,0xF3), RGB(0x8A,0x99,0xAD), RGB(0x22,0x30,0x4A), RGB(0x34,0xC3,0xB0) };
static Pal P = PAL_LIGHT;
static bool g_dark = false;
static HBRUSH bBg = NULL, bSide = NULL, bCard = NULL, bAccent = NULL;
static const COLORREF C_WARN = RGB(0xD9,0x77,0x06), C_OK = RGB(0x16,0xA3,0x4A), C_BAD = RGB(0xDC,0x26,0x26);
static const COLORREF C_SIDETXT = RGB(0xC9,0xD3,0xDE), C_SIDESUB = RGB(0x6B,0x7C,0x90), C_YELLOW = RGB(0xFF,0xC4,0x39);

static HFONT fBody, fBodyB, fSmall, fTitle, fH2, fH3, fModel, fStat, fScore, fBrand, fBrandSub, fMono;
static HICON g_icoLogo = NULL, g_icoSmall = NULL;

enum { R_NORMAL, R_SUB, R_ACCENT, R_WARN, R_SIDE, R_SIDESUB, R_BANNER };
struct LMeta { int role; bool card; };
static std::map<HWND, LMeta> g_meta;
enum { B_PRIMARY = 1, B_SECONDARY, B_DONATE, B_NAV, B_SIDEBTN, B_BANNER };

static const int NPAGES = 9;
enum { PG_DASH, PG_UPD, PG_DEV, PG_HEALTH, PG_PACK, PG_BACKUP, PG_VENDOR, PG_SCHED, PG_LOG };
static int g_page = 0;
static vector<HWND> g_pages[NPAGES];
static vector<RECT> g_cards[NPAGES];
static RECT g_bannerRect = { 0 }, g_scoreBar = { 0 }, g_progRect = { 0 };
static bool g_bannerVisible = false;
static bool g_busy = false; static int g_busyKind = 0;
static bool g_updChecked = false;
static bool g_trayMode = false, g_trayIcon = false, g_trayHintShown = false;
static wstring g_seenRunStamp;
static HANDLE g_mutex = NULL;

// sidebar
static HWND hNav[NPAGES], hLove, hDonate, hDark, hAutoUpd, hAppUpd, hVer;
// dashboard
static HWND hDTitle, hDSub, hBannerTxt, hBannerBtn, hVendor, hModel, hK[8], hV[8], hScoreLbl, hScore, hWarn, hStatLbl[3], hStat[3], hBScanD, hBReid, hBReport, hBCopyId, hAutoHint;
// updates
static HWND hUTitle, hUDesc, hBAuto, hBScan, hBInstall, hBSelAll, hUCardHdr, hChkRestore, hChkBackup, hSafety, hLvUpd;
// devices
static HWND hVTitle, hSearchLbl, hSearch, hChkProb, hBCopyHw, hLvDev;
// health
static HWND hHTitle, hHDesc, hBHealth, hBBattery, hHSummary, hLvHealth;
// driver pack
static HWND hPTitle, hPDesc, hP1Hdr, hP1Desc, hBPackExp, hChkZip, hPackRes, hP2Hdr, hP2Desc, hBPackInst;
// backup
static HWND hKTitle, hKDesc, hLbBackups, hBBackupNow, hBRestore, hBOpenBk, hBSysRestore;
// vendor
static HWND hTTitle, hTDesc, hVendTitle, hVendInfo, hBVTool, hBVSite, hBVOpt;
// startup & schedule
static HWND hSTitle, hSDesc, hSAHdr, hChkStartup, hChkStartMin, hStartInfo, hSBHdr, hChkSched, hLblFreq, hCbFreq, hLblDay, hCbDay,
            hLblTime, hCbHour, hLblColon, hCbMin, hLblAct, hCbAct, hBSchedSave, hBSchedRun, hSchedInfo, hLastRun, hSCHdr, hInstInfo, hBUninstall;
// log
static HWND hLTitle, hBOpenLog, hLog;
// status
static HWND hStatus;

static void MakeBrushes() {
    HBRUSH* bs[] = { &bBg, &bSide, &bCard, &bAccent };
    for (auto b : bs) if (*b) DeleteObject(*b);
    bBg = CreateSolidBrush(P.bg); bSide = CreateSolidBrush(P.side); bCard = CreateSolidBrush(P.card); bAccent = CreateSolidBrush(P.accent);
}
static HFONT MkFont(int px, int weight, const wchar_t* face = L"Segoe UI") {
    return CreateFontW(-S(px), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
}
static void MakeFonts() {
    fBody = MkFont(13, FW_NORMAL); fBodyB = MkFont(13, FW_SEMIBOLD); fSmall = MkFont(11, FW_NORMAL);
    fTitle = MkFont(26, FW_SEMIBOLD); fH2 = MkFont(16, FW_SEMIBOLD); fH3 = MkFont(18, FW_SEMIBOLD); fModel = MkFont(28, FW_SEMIBOLD);
    fStat = MkFont(30, FW_SEMIBOLD); fScore = MkFont(48, FW_SEMIBOLD); fBrand = MkFont(22, FW_SEMIBOLD); fBrandSub = MkFont(10, FW_BOLD);
    fMono = MkFont(12, FW_NORMAL, L"Consolas");
}

static HWND Reg(int page, HWND h) { if (page >= 0) g_pages[page].push_back(h); return h; }
static HWND MkLabel(int page, const wchar_t* t, HFONT f, int role = R_NORMAL, bool card = false, DWORD extra = SS_LEFT) {
    HWND h = CreateWindowExW(WS_EX_RTLREADING, L"STATIC", t, WS_CHILD | SS_NOPREFIX | extra, 0, 0, 0, 0, g_hwnd, NULL, g_hInst, NULL);
    SendMessageW(h, WM_SETFONT, (WPARAM)f, 0);
    g_meta[h] = { role, card };
    return Reg(page, h);
}
static HWND MkButton(int page, const wchar_t* t, int style, bool card = false) {
    HWND h = CreateWindowExW(WS_EX_RTLREADING, L"BUTTON", t, WS_CHILD | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, NULL, g_hInst, NULL);
    SendMessageW(h, WM_SETFONT, (WPARAM)(style == B_NAV ? fBody : fBodyB), 0);
    SetWindowLongPtrW(h, GWLP_USERDATA, style | (card ? 0x100 : 0));
    return Reg(page, h);
}
static HWND MkCheck(int page, const wchar_t* t, bool card = false, int role = R_NORMAL) {
    HWND h = CreateWindowExW(WS_EX_RTLREADING, L"BUTTON", t, WS_CHILD | WS_TABSTOP | BS_AUTOCHECKBOX, 0, 0, 0, 0, g_hwnd, NULL, g_hInst, NULL);
    SendMessageW(h, WM_SETFONT, (WPARAM)fBody, 0);
    SetWindowTheme(h, L"", L"");
    g_meta[h] = { role, card };
    return Reg(page, h);
}
static HWND MkCombo(int page, std::initializer_list<const wchar_t*> items) {
    HWND h = CreateWindowExW(WS_EX_RTLREADING, WC_COMBOBOXW, L"", WS_CHILD | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, 0, 0, 0, 0, g_hwnd, NULL, g_hInst, NULL);
    SendMessageW(h, WM_SETFONT, (WPARAM)fBody, 0);
    for (auto s : items) SendMessageW(h, CB_ADDSTRING, 0, (LPARAM)s);
    g_meta[h] = { R_NORMAL, true };
    return Reg(page, h);
}
static HWND MkList(int page, bool checks, std::initializer_list<const wchar_t*> cols) {
    HWND h = CreateWindowExW(WS_EX_RTLREADING | WS_EX_LAYOUTRTL, WC_LISTVIEWW, L"", WS_CHILD | WS_TABSTOP | LVS_REPORT | LVS_SHOWSELALWAYS | LVS_SINGLESEL,
                             0, 0, 0, 0, g_hwnd, NULL, g_hInst, NULL);
    SendMessageW(h, WM_SETFONT, (WPARAM)fBody, 0);
    ListView_SetExtendedListViewStyle(h, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | (checks ? LVS_EX_CHECKBOXES : 0));
    int i = 0;
    for (auto c : cols) {
        LVCOLUMNW lc; ZeroMemory(&lc, sizeof lc); lc.mask = LVCF_TEXT | LVCF_WIDTH; lc.pszText = (LPWSTR)c; lc.cx = S(100);
        ListView_InsertColumn(h, i++, &lc);
    }
    return Reg(page, h);
}
static void Pos(HWND h, int x, int y, int w, int hh) { SetWindowPos(h, NULL, x, y, std::max(0, w), std::max(0, hh), SWP_NOZORDER | SWP_NOACTIVATE); }
static int TextW(HWND h, HFONT f) {
    wchar_t t[512]; GetWindowTextW(h, t, 512);
    HDC dc = GetDC(h); HFONT o = (HFONT)SelectObject(dc, f);
    SIZE sz; GetTextExtentPoint32W(dc, t, lstrlenW(t), &sz);
    SelectObject(dc, o); ReleaseDC(h, dc);
    return sz.cx;
}
static int BtnRow(std::initializer_list<HWND> hs, int x, int y) {
    for (HWND b : hs) {
        if (!b) continue;
        bool chk = (GetWindowLongPtrW(b, GWL_STYLE) & BS_TYPEMASK) == BS_AUTOCHECKBOX;
        int w = chk ? TextW(b, fBody) + S(30) : TextW(b, fBodyB) + S(36);
        Pos(b, x, chk ? y + S(9) : y, w, chk ? S(20) : S(38));
        x += w + S(10);
    }
    return x;
}
// label + combo pairs on one line
static int FieldRow(std::initializer_list<std::pair<HWND, int>> items, int x, int y) {
    for (auto& it : items) {
        wchar_t cls[16]; GetClassNameW(it.first, cls, 16);
        if (lstrcmpiW(cls, L"ComboBox") == 0) { Pos(it.first, x, y, S(it.second), S(260)); x += S(it.second) + S(14); }
        else { int w = TextW(it.first, fBody) + S(6); Pos(it.first, x, y + S(5), w, S(22)); x += w + S(6); }
    }
    return x;
}
static RECT Rc(int x, int y, int w, int h) { RECT r = { x, y, x + w, y + h }; return r; }

// ---------- layout ----------
static void Layout() {
    if (!g_hwnd) return;
    RECT cr; GetClientRect(g_hwnd, &cr);
    int W = cr.right, H = cr.bottom;
    int sideW = S(230);
    int x0 = sideW + S(28), y0 = S(24), cw = W - x0 - S(28);
    int bottom = H - S(56);
    for (auto& v : g_cards) v.clear();

    for (int i = 0; i < NPAGES; i++) Pos(hNav[i], S(12), S(100) + i * S(40), sideW - S(24), S(36));
    int by = H - S(22);
    Pos(hVer, S(22), by - S(32), sideW - S(44), S(32)); by -= S(32) + S(8);
    Pos(hAppUpd, S(22), by - S(32), sideW - S(44), S(32)); by -= S(32) + S(10);
    Pos(hAutoUpd, S(22), by - S(22), sideW - S(44), S(22)); by -= S(22) + S(6);
    Pos(hDark, S(22), by - S(22), sideW - S(44), S(22)); by -= S(22) + S(14);
    Pos(hDonate, S(22), by - S(36), sideW - S(44), S(36)); by -= S(36) + S(6);
    Pos(hLove, S(22), by - S(18), sideW - S(44), S(18));

    Pos(hStatus, x0, H - S(36), cw - S(256), S(20));
    g_progRect = Rc(x0 + cw - S(240), H - S(29), S(240), S(6));

    // dashboard
    {
        int y = y0;
        Pos(hDTitle, x0, y, cw, S(36)); y += S(40);
        Pos(hDSub, x0, y, cw, S(20)); y += S(30);
        if (g_bannerVisible) {
            g_bannerRect = Rc(x0, y, cw, S(56));
            int bw = TextW(hBannerBtn, fBodyB) + S(36);
            Pos(hBannerBtn, x0 + cw - S(14) - bw, y + S(9), bw, S(38));
            Pos(hBannerTxt, x0 + S(16), y + S(18), cw - bw - S(48), S(22));
            y += S(56) + S(16);
        } else g_bannerRect = Rc(0, 0, 0, 0);
        int ch = S(256);
        g_cards[PG_DASH].push_back(Rc(x0, y, cw, ch));
        int sx = x0 + cw - S(20) - S(220), lw = cw - S(40) - S(220) - S(20);
        Pos(hVendor, x0 + S(20), y + S(20), lw, S(20));
        Pos(hModel, x0 + S(20), y + S(42), lw, S(40));
        int colK = S(110), colV = std::max(S(60), (lw - 2 * colK) / 2);
        for (int i = 0; i < 8; i++) {
            int r = i / 2, c = i % 2;
            int xx = x0 + S(20) + c * (colK + colV), yy = y + S(96) + r * S(36);
            Pos(hK[i], xx, yy, colK - S(8), S(34));
            Pos(hV[i], xx + colK, yy, colV - S(12), S(34));
        }
        Pos(hScoreLbl, sx, y + S(48), S(220), S(20));
        Pos(hScore, sx, y + S(70), S(220), S(64));
        g_scoreBar = Rc(sx + S(30), y + S(140), S(160), S(6));
        Pos(hWarn, sx + S(10), y + S(154), S(200), S(90));
        y += ch + S(16);
        int sw = (cw - 2 * S(16)) / 3, shh = S(96);
        for (int i = 0; i < 3; i++) {
            int xx = x0 + i * (sw + S(16));
            g_cards[PG_DASH].push_back(Rc(xx, y, sw, shh));
            Pos(hStatLbl[i], xx + S(20), y + S(18), sw - S(40), S(20));
            Pos(hStat[i], xx + S(20), y + S(40), sw - S(40), S(44));
        }
        y += shh + S(18);
        BtnRow({ hBScanD, hBReid, hBReport, hBCopyId }, x0, y);
        Pos(hAutoHint, x0, y + S(46), cw, S(36));
    }
    // driver updates
    {
        int y = y0;
        Pos(hUTitle, x0, y, cw, S(36)); y += S(40);
        Pos(hUDesc, x0, y, cw, S(40)); y += S(48);
        BtnRow({ hBAuto, hBScan, hBInstall, hBSelAll }, x0, y); y += S(48);
        g_cards[PG_UPD].push_back(Rc(x0, y, cw, S(98)));
        Pos(hUCardHdr, x0 + S(16), y + S(12), cw - S(32), S(20));
        BtnRow({ hChkRestore, hChkBackup }, x0 + S(16), y + S(28));
        Pos(hSafety, x0 + S(16), y + S(66), cw - S(32), S(28));
        y += S(98) + S(12);
        g_cards[PG_UPD].push_back(Rc(x0, y, cw, bottom - y));
        Pos(hLvUpd, x0 + S(6), y + S(6), cw - S(12), bottom - y - S(12));
        int lw = cw - S(40);
        int ws[] = { lw * 40 / 100, lw * 13 / 100, lw * 15 / 100, lw * 10 / 100, lw * 7 / 100, lw * 15 / 100 };
        for (int i = 0; i < 6; i++) ListView_SetColumnWidth(hLvUpd, i, ws[i]);
    }
    // devices
    {
        int y = y0;
        Pos(hVTitle, x0, y, cw, S(36)); y += S(46);
        int sl = TextW(hSearchLbl, fBody) + S(8);
        Pos(hSearchLbl, x0, y + S(8), sl, S(20));
        Pos(hSearch, x0 + sl, y + S(2), S(260), S(30));
        BtnRow({ hChkProb, hBCopyHw }, x0 + sl + S(260) + S(14), y - S(3));
        y += S(48);
        g_cards[PG_DEV].push_back(Rc(x0, y, cw, bottom - y));
        Pos(hLvDev, x0 + S(6), y + S(6), cw - S(12), bottom - y - S(12));
        int lw = cw - S(40);
        int ws[] = { lw * 24 / 100, lw * 10 / 100, lw * 13 / 100, lw * 12 / 100, lw * 9 / 100, lw * 9 / 100, lw * 23 / 100 };
        for (int i = 0; i < 7; i++) ListView_SetColumnWidth(hLvDev, i, ws[i]);
    }
    // health
    {
        int y = y0;
        Pos(hHTitle, x0, y, cw, S(36)); y += S(40);
        Pos(hHDesc, x0, y, cw, S(20)); y += S(30);
        int x = BtnRow({ hBHealth, hBBattery }, x0, y);
        Pos(hHSummary, x, y + S(9), std::max(0, x0 + cw - x), S(22));
        y += S(50);
        g_cards[PG_HEALTH].push_back(Rc(x0, y, cw, bottom - y));
        Pos(hLvHealth, x0 + S(6), y + S(6), cw - S(12), bottom - y - S(12));
        int lw = cw - S(40);
        int ws[] = { lw * 11 / 100, lw * 30 / 100, lw * 47 / 100, lw * 12 / 100 };
        for (int i = 0; i < 4; i++) ListView_SetColumnWidth(hLvHealth, i, ws[i]);
    }
    // driver pack
    {
        int y = y0;
        Pos(hPTitle, x0, y, cw, S(36)); y += S(40);
        Pos(hPDesc, x0, y, cw, S(40)); y += S(52);
        g_cards[PG_PACK].push_back(Rc(x0, y, cw, S(196)));
        Pos(hP1Hdr, x0 + S(20), y + S(18), cw - S(40), S(22));
        Pos(hP1Desc, x0 + S(20), y + S(44), cw - S(40), S(40));
        BtnRow({ hBPackExp, hChkZip }, x0 + S(20), y + S(88));
        Pos(hPackRes, x0 + S(20), y + S(134), cw - S(40), S(56));
        y += S(196) + S(16);
        g_cards[PG_PACK].push_back(Rc(x0, y, cw, S(142)));
        Pos(hP2Hdr, x0 + S(20), y + S(18), cw - S(40), S(22));
        Pos(hP2Desc, x0 + S(20), y + S(44), cw - S(40), S(40));
        BtnRow({ hBPackInst }, x0 + S(20), y + S(88));
    }
    // backup
    {
        int y = y0;
        Pos(hKTitle, x0, y, cw, S(36)); y += S(40);
        Pos(hKDesc, x0, y, cw, S(40)); y += S(52);
        int h = std::max(S(120), bottom - y);
        g_cards[PG_BACKUP].push_back(Rc(x0, y, cw, h));
        Pos(hLbBackups, x0 + S(20), y + S(16), cw - S(40), h - S(16) - S(70));
        BtnRow({ hBBackupNow, hBRestore, hBOpenBk, hBSysRestore }, x0 + S(20), y + h - S(56));
    }
    // vendor
    {
        int y = y0;
        Pos(hTTitle, x0, y, cw, S(36)); y += S(40);
        Pos(hTDesc, x0, y, cw, S(20)); y += S(32);
        g_cards[PG_VENDOR].push_back(Rc(x0, y, cw, S(170)));
        Pos(hVendTitle, x0 + S(20), y + S(18), cw - S(40), S(26));
        Pos(hVendInfo, x0 + S(20), y + S(50), cw - S(40), S(44));
        BtnRow({ hBVTool, hBVSite, hBVOpt }, x0 + S(20), y + S(110));
    }
    // startup & schedule
    {
        int y = y0, ix = x0 + S(20), iw = cw - S(40);
        Pos(hSTitle, x0, y, cw, S(36)); y += S(40);
        Pos(hSDesc, x0, y, cw, S(20)); y += S(30);
        g_cards[PG_SCHED].push_back(Rc(x0, y, cw, S(132)));
        Pos(hSAHdr, ix, y + S(14), iw, S(22));
        BtnRow({ hChkStartup }, ix, y + S(34));
        BtnRow({ hChkStartMin }, ix + S(24), y + S(60));
        Pos(hStartInfo, ix, y + S(98), iw, S(30));
        y += S(132) + S(14);
        g_cards[PG_SCHED].push_back(Rc(x0, y, cw, S(272)));
        Pos(hSBHdr, ix, y + S(14), iw, S(22));
        BtnRow({ hChkSched }, ix, y + S(34));
        FieldRow({ { hLblFreq, 0 }, { hCbFreq, 130 }, { hLblDay, 0 }, { hCbDay, 110 }, { hLblTime, 0 }, { hCbHour, 64 }, { hLblColon, 0 }, { hCbMin, 64 } }, ix, y + S(78));
        FieldRow({ { hLblAct, 0 }, { hCbAct, 330 } }, ix, y + S(118));
        BtnRow({ hBSchedSave, hBSchedRun }, ix, y + S(160));
        Pos(hSchedInfo, ix, y + S(208), iw, S(22));
        Pos(hLastRun, ix, y + S(234), iw, S(22));
        y += S(272) + S(14);
        g_cards[PG_SCHED].push_back(Rc(x0, y, cw, S(112)));
        Pos(hSCHdr, ix, y + S(14), iw, S(22));
        Pos(hInstInfo, ix, y + S(40), iw, S(22));
        BtnRow({ hBUninstall }, ix, y + S(66));
    }
    // log
    {
        int y = y0;
        Pos(hLTitle, x0, y, S(120), S(36));
        BtnRow({ hBOpenLog }, x0 + S(130), y);
        y += S(50);
        g_cards[PG_LOG].push_back(Rc(x0, y, cw, bottom - y));
        Pos(hLog, x0 + S(12), y + S(10), cw - S(24), bottom - y - S(20));
    }
    InvalidateRect(g_hwnd, NULL, FALSE);
}

static void ShowPage(int p) {
    g_page = p;
    for (int i = 0; i < NPAGES; i++) {
        for (HWND h : g_pages[i]) {
            bool show = (i == p);
            if ((h == hBannerTxt || h == hBannerBtn) && !g_bannerVisible) show = false;
            if (h == hBUninstall && !g_installed) show = false;
            ShowWindow(h, show ? SW_SHOWNA : SW_HIDE);
        }
        InvalidateRect(hNav[i], NULL, FALSE);
    }
    InvalidateRect(g_hwnd, NULL, FALSE);
}

// ---------- painting ----------
static void RoundFill(HDC dc, const RECT& r, COLORREF fill, COLORREF border, int rad) {
    HBRUSH b = CreateSolidBrush(fill); HPEN p = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, p);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, rad, rad);
    SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(b); DeleteObject(p);
}
static void Paint(HDC dc) {
    RECT cr; GetClientRect(g_hwnd, &cr);
    int sideW = S(230);
    RECT side = { 0, 0, sideW, cr.bottom }, main = { sideW, 0, cr.right, cr.bottom };
    FillRect(dc, &side, bSide);
    FillRect(dc, &main, bBg);
    if (g_icoLogo) DrawIconEx(dc, S(22), S(26), g_icoLogo, S(40), S(40), 0, NULL, DI_NORMAL | 0x0010 /* DI_NOMIRROR */);
    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ of = SelectObject(dc, fBrand);
    SetTextColor(dc, RGB(255, 255, 255));
    RECT t1 = { S(74), S(24), sideW - S(10), S(52) };
    DrawTextW(dc, L"Precis", -1, &t1, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, fBrandSub);
    SetTextColor(dc, RGB(0x2F, 0xB5, 0xA3));
    RECT t2 = { S(75), S(52), sideW - S(10), S(68) };
    DrawTextW(dc, L"DRIVER SUITE", -1, &t2, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, of);
    for (auto& r : g_cards[g_page]) RoundFill(dc, r, P.card, P.line, S(14));
    if (g_page == PG_DASH) {
        if (g_bannerVisible) RoundFill(dc, g_bannerRect, P.accent, P.accent, S(12));
        int score; { Guard g(g_lock); score = g_id.valid ? g_id.confidence : 0; }
        RECT bar = g_scoreBar;
        HBRUSH lb = CreateSolidBrush(P.line); FillRect(dc, &bar, lb); DeleteObject(lb);
        RECT fill = bar; fill.right = bar.left + (bar.right - bar.left) * score / 100; FillRect(dc, &fill, bAccent);
    }
    HBRUSH lb = CreateSolidBrush(P.line); FillRect(dc, &g_progRect, lb); DeleteObject(lb);
    RECT pf = g_progRect; pf.right = pf.left + (pf.right - pf.left) * (int)g_progress / 100; FillRect(dc, &pf, bAccent);
}

static COLORREF Blend(COLORREF a, COLORREF b, int pctA) {
    return RGB((GetRValue(a) * pctA + GetRValue(b) * (100 - pctA)) / 100, (GetGValue(a) * pctA + GetGValue(b) * (100 - pctA)) / 100, (GetBValue(a) * pctA + GetBValue(b) * (100 - pctA)) / 100);
}
static void DrawButton(DRAWITEMSTRUCT* d) {
    LONG_PTR v = GetWindowLongPtrW(d->hwndItem, GWLP_USERDATA);
    int style = (int)(v & 0xFF); bool card = (v & 0x100) != 0;
    bool dis = (d->itemState & ODS_DISABLED) != 0, pressed = (d->itemState & ODS_SELECTED) != 0;
    COLORREF under, bg, fg;
    switch (style) {
        case B_PRIMARY:   under = card ? P.card : P.bg; bg = P.accent; fg = RGB(255, 255, 255); break;
        case B_SECONDARY: under = card ? P.card : P.bg; bg = P.line; fg = P.fg; break;
        case B_DONATE:    under = P.side; bg = C_YELLOW; fg = RGB(0x0E, 0x1A, 0x2B); break;
        case B_SIDEBTN:   under = P.side; bg = RGB(0x1A, 0x2A, 0x40); fg = RGB(0xE8, 0xED, 0xF3); break;
        case B_BANNER:    under = P.accent; bg = RGB(255, 255, 255); fg = RGB(0x0E, 0x1A, 0x2B); break;
        default: {
            int idx = -1; for (int i = 0; i < NPAGES; i++) if (hNav[i] == d->hwndItem) idx = i;
            under = P.side; bg = (idx == g_page) ? RGB(0x22, 0x36, 0x4F) : P.side; fg = (idx == g_page) ? RGB(255, 255, 255) : C_SIDETXT;
        }
    }
    if (pressed) bg = Blend(bg, RGB(0, 0, 0), 88);
    if (dis) { bg = Blend(bg, under, 45); fg = Blend(fg, under, 55); }
    RECT r = d->rcItem;
    HBRUSH ub = CreateSolidBrush(under); FillRect(d->hDC, &r, ub); DeleteObject(ub);
    RoundFill(d->hDC, r, bg, bg, S(style == B_NAV ? 9 : 10));
    wchar_t t[256]; GetWindowTextW(d->hwndItem, t, 256);
    SetBkMode(d->hDC, TRANSPARENT); SetTextColor(d->hDC, fg);
    HGDIOBJ of = SelectObject(d->hDC, (HFONT)SendMessageW(d->hwndItem, WM_GETFONT, 0, 0));
    if (style == B_NAV) { r.left += S(14); DrawTextW(d->hDC, t, -1, &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_RTLREADING | DT_NOPREFIX); }
    else DrawTextW(d->hDC, t, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_RTLREADING | DT_NOPREFIX);
    SelectObject(d->hDC, of);
}

// ---------- theme ----------
static void StyleList(HWND lv) {
    ListView_SetBkColor(lv, P.card); ListView_SetTextBkColor(lv, P.card); ListView_SetTextColor(lv, P.fg);
    SetWindowTheme(lv, g_dark ? L"DarkMode_Explorer" : L"Explorer", NULL);
    HWND hdr = ListView_GetHeader(lv);
    if (hdr) SetWindowTheme(hdr, g_dark ? L"DarkMode_ItemsView" : L"Explorer", NULL);
}
static void ApplyTheme(bool dark) {
    g_dark = dark; P = dark ? PAL_DARK : PAL_LIGHT;
    MakeBrushes();
    BOOL d = dark ? TRUE : FALSE;
    DwmSetWindowAttribute(g_hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &d, sizeof d);
    StyleList(hLvUpd); StyleList(hLvDev); StyleList(hLvHealth);
    for (HWND c : { hCbFreq, hCbDay, hCbHour, hCbMin, hCbAct }) SetWindowTheme(c, dark ? L"DarkMode_CFD" : L"Explorer", NULL);
    RedrawWindow(g_hwnd, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_FRAME);
}

// ---------- dialogs / helpers ----------
static void MsgInfo(const wstring& t) { MessageBoxW(g_hwnd, t.c_str(), APP_NAME, MB_OK | MB_ICONINFORMATION | MB_RTLREADING | MB_RIGHT); }
static bool MsgAsk(const wstring& t) { return MessageBoxW(g_hwnd, t.c_str(), APP_NAME, MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2 | MB_RTLREADING | MB_RIGHT) == IDYES; }
static void SetClip(const wstring& t, const wstring& okMsg) {
    bool ok = false;
    if (OpenClipboard(g_hwnd)) {
        EmptyClipboard();
        HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, (t.size() + 1) * sizeof(wchar_t));
        if (g) { memcpy(GlobalLock(g), t.c_str(), (t.size() + 1) * sizeof(wchar_t)); GlobalUnlock(g); ok = SetClipboardData(CF_UNICODETEXT, g) != NULL; if (!ok) GlobalFree(g); }
        CloseClipboard();
    }
    SetStatus(ok ? okMsg : L"הלוח (Clipboard) תפוס כרגע. נסה שוב.");
}
static void Open(const wstring& target, const wchar_t* args = NULL) { ShellExecuteW(g_hwnd, L"open", target.c_str(), args, NULL, SW_SHOWNORMAL); }
static wstring PickFolder(const wchar_t* title) {
    wstring res;
    IFileOpenDialog* d = NULL;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, IID_IFileOpenDialog, (void**)&d))) {
        DWORD o = 0; d->GetOptions(&o); d->SetOptions(o | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
        d->SetTitle(title);
        if (SUCCEEDED(d->Show(g_hwnd))) {
            IShellItem* it = NULL;
            if (SUCCEEDED(d->GetResult(&it))) {
                PWSTR p = NULL;
                if (SUCCEEDED(it->GetDisplayName(SIGDN_FILESYSPATH, &p))) { res = p; CoTaskMemFree(p); }
                it->Release();
            }
        }
        d->Release();
    }
    return res;
}

// ---------- settings ----------
struct Settings { bool backup = true, restore = true, dark = false, autoUpdate = true, startMin = true; wstring repo, seenRun; };
static Settings g_set;
static void LoadSettings() {
    auto rd = [](const wchar_t* k, bool d) { return GetPrivateProfileIntW(L"Precis", k, d ? 1 : 0, g_settingsFile.c_str()) != 0; };
    g_set.backup = rd(L"Backup", true); g_set.restore = rd(L"RestorePoint", true); g_set.dark = rd(L"Dark", false);
    g_set.autoUpdate = rd(L"AutoUpdate", true); g_set.startMin = rd(L"StartMinimized", true);
    wchar_t buf[512] = L"";
    GetPrivateProfileStringW(L"Precis", L"UpdateRepo", L"", buf, 512, g_settingsFile.c_str()); g_set.repo = Trim(buf);
    GetPrivateProfileStringW(L"Precis", L"SeenScheduledRun", L"", buf, 512, g_settingsFile.c_str()); g_set.seenRun = Trim(buf);
    if (!g_set.repo.empty()) g_updateRepo = g_set.repo;
    LoadSchedule();
}
static bool Checked(HWND h) { return SendMessageW(h, BM_GETCHECK, 0, 0) == BST_CHECKED; }
static void SetChecked(HWND h, bool on) { SendMessageW(h, BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0); }
static void SaveSettings() {
    g_set.backup = Checked(hChkBackup); g_set.restore = Checked(hChkRestore); g_set.dark = Checked(hDark);
    g_set.autoUpdate = Checked(hAutoUpd); g_set.startMin = Checked(hChkStartMin);
    const wchar_t* f = g_settingsFile.c_str();
    WritePrivateProfileStringW(L"Precis", L"Backup", g_set.backup ? L"1" : L"0", f);
    WritePrivateProfileStringW(L"Precis", L"RestorePoint", g_set.restore ? L"1" : L"0", f);
    WritePrivateProfileStringW(L"Precis", L"Dark", g_set.dark ? L"1" : L"0", f);
    WritePrivateProfileStringW(L"Precis", L"AutoUpdate", g_set.autoUpdate ? L"1" : L"0", f);
    WritePrivateProfileStringW(L"Precis", L"StartMinimized", g_set.startMin ? L"1" : L"0", f);
}

// ---------- tray (notification area) ----------
static NOTIFYICONDATAW g_nid;
static void TrayAdd() {
    if (g_trayIcon) return;
    ZeroMemory(&g_nid, sizeof g_nid);
    g_nid.cbSize = sizeof g_nid; g_nid.hWnd = g_hwnd; g_nid.uID = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP; g_nid.uCallbackMessage = WM_APP_TRAY;
    g_nid.hIcon = g_icoSmall;
    lstrcpynW(g_nid.szTip, L"Precis Driver Suite", 64);
    g_trayIcon = Shell_NotifyIconW(NIM_ADD, &g_nid) != FALSE;
}
static void TrayRemove() { if (g_trayIcon) { Shell_NotifyIconW(NIM_DELETE, &g_nid); g_trayIcon = false; } }
static void TrayBalloon(const wstring& title, const wstring& text) {
    if (!g_trayIcon) return;
    g_nid.uFlags = NIF_INFO;
    lstrcpynW(g_nid.szInfoTitle, title.c_str(), 64);
    lstrcpynW(g_nid.szInfo, text.c_str(), 256);
    g_nid.dwInfoFlags = NIIF_INFO;
    Shell_NotifyIconW(NIM_MODIFY, &g_nid);
}
static void ShowFromTray() {
    ShowWindow(g_hwnd, SW_SHOW);
    if (IsIconic(g_hwnd)) ShowWindow(g_hwnd, SW_RESTORE);
    SetForegroundWindow(g_hwnd);
}

// ---------- views ----------
static void SetText(HWND h, const wstring& t) { SetWindowTextW(h, t.c_str()); }
static void ShowIdentity() {
    Identity id; size_t nd, np;
    { Guard g(g_lock); id = g_id; nd = g_drivers.size(); np = g_problems.size(); }
    if (!id.valid) return;
    SetText(hVendor, id.vendor); SetText(hModel, id.model);
    SetText(hK[0], id.keyName.empty() ? L"מזהה דגם" : id.keyName);
    SetText(hV[0], id.key); SetText(hV[1], id.serial); SetText(hV[2], id.family); SetText(hV[3], id.bios);
    SetText(hV[4], id.board); SetText(hV[5], id.cpu); SetText(hV[6], id.os); SetText(hV[7], F(L"%.1f GB", id.ramGB));
    SetText(hScore, F(L"%d%%", id.confidence));
    wstring w;
    if (id.isVm) w += L"זוהתה מכונה וירטואלית - הדרייברים מסופקים בדרך כלל על ידי פלטפורמת הווירטואליזציה.";
    if (id.isCustom) { if (!w.empty()) w += L"\n"; w += L"מחשב בהרכבה עצמית - הזיהוי מבוסס על לוח האם ומזהי החומרה."; }
    SetText(hWarn, w);
    SetText(hStat[0], F(L"%d", (int)nd)); SetText(hStat[1], F(L"%d", (int)np));
    wstring tool = VendorTool(id), url = VendorUrl(id);
    SetText(hVendTitle, id.vendor + L" · " + id.model);
    wstring info = L"מספר סידורי: " + id.serial + L"   ·   " + id.keyName + L": " + id.key + L"\n";
    if (!tool.empty()) info += L"כלי היצרן מותקן: " + tool;
    else if (id.vendor == L"Dell") info += L"הכלי הרשמי (Dell Command | Update) לא מותקן. אפשר להוריד אותו מדף התמיכה הרשמי.";
    else if (id.vendor == L"HP") info += L"הכלי הרשמי (HP Image Assistant / HP Support Assistant) לא מותקן. אפשר להוריד אותו מדף התמיכה הרשמי.";
    else if (id.vendor == L"Lenovo") info += L"הכלי הרשמי (Lenovo System Update) לא מותקן. אפשר להוריד אותו מדף התמיכה הרשמי.";
    else info += L"ליצרן זה אין כלי עדכון נתמך. השתמש בדף הדרייברים הרשמי או בעדכוני Windows.";
    SetText(hVendInfo, info);
    EnableWindow(hBVTool, !tool.empty()); EnableWindow(hBVSite, !url.empty());
    RECT r = g_scoreBar; InvalidateRect(g_hwnd, &r, FALSE);
}
static void LvSet(HWND lv, int row, int col, const wstring& t) { ListView_SetItemText(lv, row, col, (LPWSTR)t.c_str()); }
static int LvAdd(HWND lv, int row, const wstring& first, LPARAM lp) {
    LVITEMW it; ZeroMemory(&it, sizeof it); it.mask = LVIF_TEXT | LVIF_PARAM; it.iItem = row; it.pszText = (LPWSTR)first.c_str(); it.lParam = lp;
    return ListView_InsertItem(lv, &it);
}
static void FillUpdates() {
    vector<UpdItem> u; { Guard g(g_lock); u = g_updates; }
    SendMessageW(hLvUpd, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(hLvUpd);
    for (size_t i = 0; i < u.size(); i++) {
        int r = LvAdd(hLvUpd, (int)i, u[i].title, (LPARAM)i);
        LvSet(hLvUpd, r, 1, u[i].cls); LvSet(hLvUpd, r, 2, u[i].maker); LvSet(hLvUpd, r, 3, u[i].date);
        LvSet(hLvUpd, r, 4, F(L"%.1f", u[i].sizeMB)); LvSet(hLvUpd, r, 5, u[i].status);
        ListView_SetCheckState(hLvUpd, r, u[i].status == L"זמין");
    }
    SendMessageW(hLvUpd, WM_SETREDRAW, TRUE, 0);
    bool anyAvail = false; for (auto& x : u) if (x.status == L"זמין") anyAvail = true;
    EnableWindow(hBInstall, anyAvail && !g_busy);
    SetText(hStat[2], F(L"%d", (int)u.size()));
}
static void FillDevices() {
    vector<DevRow> src;
    { Guard g(g_lock); src = g_problems; if (!Checked(hChkProb)) src.insert(src.end(), g_drivers.begin(), g_drivers.end()); }
    wchar_t q[256] = L""; GetWindowTextW(hSearch, q, 256);
    wstring query = Trim(q);
    SendMessageW(hLvDev, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(hLvDev);
    int row = 0;
    for (auto& d : src) {
        if (!query.empty() && !HasI(d.name + L" " + d.cls + L" " + d.provider + L" " + d.hwid, query)) continue;
        int r = LvAdd(hLvDev, row++, d.name, 0);
        LvSet(hLvDev, r, 1, d.cls); LvSet(hLvDev, r, 2, d.provider); LvSet(hLvDev, r, 3, d.version);
        LvSet(hLvDev, r, 4, d.date); LvSet(hLvDev, r, 5, d.problem); LvSet(hLvDev, r, 6, d.hwid);
    }
    SendMessageW(hLvDev, WM_SETREDRAW, TRUE, 0);
}
static void FillHealth() {
    vector<HealthRow> h; { Guard g(g_lock); h = g_health; }
    ListView_DeleteAllItems(hLvHealth);
    int ok = 0, warn = 0, bad = 0;
    for (size_t i = 0; i < h.size(); i++) {
        int r = LvAdd(hLvHealth, (int)i, h[i].cat, h[i].level);
        LvSet(hLvHealth, r, 1, h[i].item); LvSet(hLvHealth, r, 2, h[i].value); LvSet(hLvHealth, r, 3, LevelText(h[i].level));
        if (h[i].level == 1) ok++;
        if (h[i].level == 2) warn++;
        if (h[i].level == 3) bad++;
    }
    SetText(hHSummary, F(L"%d תקין  ·  %d אזהרות  ·  %d בעיות", ok, warn, bad));
}
static void FillBackups() {
    SendMessageW(hLbBackups, LB_RESETCONTENT, 0, 0);
    vector<wstring> names;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(Join(g_backupRoot, L"*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do { wstring n = fd.cFileName; if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && n != L"." && n != L"..") names.push_back(n); } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    std::sort(names.rbegin(), names.rend());
    for (auto& n : names) {
        wstring t = n + F(L"   ·   %d קובצי INF", CountFiles(Join(g_backupRoot, n), L".inf"));
        SendMessageW(hLbBackups, LB_ADDSTRING, 0, (LPARAM)t.c_str());
    }
}
static wstring ScheduleText(const Schedule& s) {
    wstring when = s.weekly ? F(L"כל יום %ls בשעה %02d:%02d", DAY_HE[s.day], s.hour, s.minute) : F(L"כל יום בשעה %02d:%02d", s.hour, s.minute);
    return when + (s.install ? L" (סריקה והתקנה)" : L" (סריקה בלבד)");
}
static void UpdateSafety() {
    bool nb = !Checked(hChkBackup), nr = !Checked(hChkRestore);
    wstring t;
    if (nb && nr) t = L"דילגת גם על הגיבוי וגם על נקודת השחזור. אם דרייבר חדש יגרום לבעיה, לא תהיה דרך מהירה לחזור אחורה.";
    else if (nb) t = L"דילגת על הגיבוי. ההתקנה תהיה מהירה יותר, אבל לא יהיה אפשר לחזור לדרייבר הקודם מתוך Precis.";
    else if (nr) t = L"דילגת על נקודת השחזור. גיבוי הדרייברים עדיין ייווצר.";
    SetText(hSafety, t);
    wstring hint = L"סרוק ועדכן הכל: סורק את Windows Update ומתקין אוטומטית את כל הדרייברים שנמצאו";
    hint += nb ? (nr ? L" (ללא גיבוי וללא נקודת שחזור)." : L" (ללא גיבוי, עם נקודת שחזור).") : (nr ? L" (עם גיבוי, ללא נקודת שחזור)." : L", אחרי נקודת שחזור וגיבוי.");
    if (g_sched.enabled) hint += L"\nסריקה אוטומטית: " + ScheduleText(g_sched) + L".";
    SetText(hAutoHint, hint);
}
static void SetBanner(bool on, const wstring& text) {
    g_bannerVisible = on;
    SetText(hBannerTxt, text);
    Layout(); ShowPage(g_page);
}

// startup & schedule page
static bool g_sysFeatures = false;   // available only when running as admin from a fixed location
static void UpdateSchedControls() {
    bool en = g_sysFeatures && Checked(hChkSched);
    for (HWND h : { hCbFreq, hCbHour, hCbMin, hCbAct }) EnableWindow(h, en);
    EnableWindow(hCbDay, en && SendMessageW(hCbFreq, CB_GETCURSEL, 0, 0) == 1);
    EnableWindow(hChkStartMin, g_sysFeatures && Checked(hChkStartup));
}
static void RefreshSchedPage() {
    g_sysFeatures = g_isAdmin && !g_portable && !g_store;
    bool startupOn = g_sysFeatures && TaskExists(TASK_STARTUP);
    bool schedOn = g_sysFeatures && TaskExists(TASK_SCAN);
    SetChecked(hChkStartup, startupOn);
    SetChecked(hChkStartMin, g_set.startMin);
    SetChecked(hChkSched, schedOn);
    SendMessageW(hCbFreq, CB_SETCURSEL, g_sched.weekly ? 1 : 0, 0);
    SendMessageW(hCbDay, CB_SETCURSEL, g_sched.day, 0);
    SendMessageW(hCbHour, CB_SETCURSEL, g_sched.hour, 0);
    SendMessageW(hCbMin, CB_SETCURSEL, g_sched.minute / 5, 0);
    SendMessageW(hCbAct, CB_SETCURSEL, g_sched.install ? 0 : 1, 0);
    EnableWindow(hChkStartup, g_sysFeatures); EnableWindow(hChkSched, g_sysFeatures);
    EnableWindow(hBSchedSave, g_sysFeatures); EnableWindow(hBSchedRun, schedOn);
    UpdateSchedControls();

    wstring si;
    if (g_store) si = L"בגרסת Microsoft Store האפשרויות האלה לא זמינות.";
    else if (g_portable) si = L"במצב נייד אין הפעלה אוטומטית ותזמון, כי התוכנה רצה מדיסק נייד.";
    else if (!g_isAdmin) si = L"נדרשות הרשאות מנהל.";
    else if (!g_installed) si = L"התוכנה לא מותקנת. מומלץ להתקין עם PrecisSetup.exe, כדי שההפעלה האוטומטית תמשיך לעבוד גם אם הקובץ הזה יימחק או יועבר.";
    else si = startupOn ? (g_set.startMin ? L"Precis תיפתח ממוזערת ליד השעון בכל כניסה ל-Windows, בלי בקשת הרשאות." : L"Precis תיפתח בכל כניסה ל-Windows, בלי בקשת הרשאות.")
                        : L"Precis לא נפתחת אוטומטית.";
    SetText(hStartInfo, si);
    if (schedOn) {
        g_sched.enabled = true;
        SetText(hSchedInfo, L"מתוזמן: " + ScheduleText(g_sched) + L" · הסריקה הבאה: " + NextRunText(g_sched));
    } else {
        SetText(hSchedInfo, L"לא מוגדרת סריקה אוטומטית. הסריקה רצה ברקע גם כשהתוכנה סגורה, ואם המחשב היה כבוי היא תרוץ כשיופעל.");
    }
    wstring lr = LastRunText();
    SetText(hLastRun, lr.empty() ? L"עדיין לא בוצעה סריקה מתוזמנת." : lr);
    SetText(hInstInfo, g_installed ? L"מותקנת ב: " + g_installDir + L"  ·  גרסה " + APP_VERSION
                                   : (g_installDir.empty() ? L"רצה ללא התקנה מ: " + g_exeDir
                                                           : L"רצה מ: " + g_exeDir + L"  ·  עותק מותקן נמצא ב: " + g_installDir));
    if (g_page == PG_SCHED) ShowWindow(hBUninstall, g_installed ? SW_SHOWNA : SW_HIDE);
}

// ---------- busy state / work ----------
static void SetBusyUi(bool b) {
    HWND hs[] = { hBAuto, hBScan, hBScanD, hBReid, hBInstall, hBBackupNow, hBRestore, hBSelAll, hChkBackup, hChkRestore, hBHealth, hBBattery,
                  hBPackExp, hBPackInst, hAppUpd, hBannerBtn };
    for (HWND h : hs) EnableWindow(h, !b);
    if (!b) {
        bool anyAvail = false;
        { Guard g(g_lock); for (auto& x : g_updates) if (x.status == L"זמין") anyAvail = true; }
        EnableWindow(hBInstall, anyAvail);
    }
}
struct WorkCtx { int kind; std::function<void()> fn; };
static DWORD WINAPI WorkThread(LPVOID p) {
    WorkCtx* c = (WorkCtx*)p;
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    try { c->fn(); } catch (...) { Log(L"[שגיאה לא צפויה בעבודת רקע]"); }
    CoUninitialize();
    if (g_hwnd) PostMessageW(g_hwnd, WM_APP_DONE, (WPARAM)c->kind, 0);
    delete c;
    return 0;
}
static bool StartWork(int kind, std::function<void()> fn, bool background = false) {
    if (!background) {
        if (g_busy) { SetStatus(L"פעולה אחרת עדיין רצה. המתן לסיומה."); return false; }
        g_busy = true; g_busyKind = kind; SetBusyUi(true); InterlockedExchange(&g_progress, 0);
    }
    WorkCtx* c = new WorkCtx{ kind, fn };
    HANDLE t = CreateThread(NULL, 0, WorkThread, c, 0, NULL);
    if (t) CloseHandle(t);
    else { delete c; if (!background) { g_busy = false; SetBusyUi(false); } return false; }
    return true;
}

static void StartScanAndUpdate() {
    if (!g_isAdmin) { MsgInfo(L"עדכון דרייברים דורש הרשאות מנהל. הפעל את התוכנה כמנהל."); return; }
    { Guard g(g_lock); g_installReq.backup = Checked(hChkBackup); g_installReq.restore = Checked(hChkRestore); }
    ShowPage(PG_UPD);
    StartWork(K_SCANINSTALL, [] { DoScanInstall(); });
}
static void StartUpdateCheck(bool silent) {
    StartWork(silent ? K_UPDCHECK_SILENT : K_UPDCHECK, [] { DoUpdateCheck(); }, silent);
}
static void ApplyUpdateFlow() {
    UpdInfo info; { Guard g(g_lock); info = g_updInfo; }
    if (!info.ok || !info.newer) return;
    wstring notes = Trim(info.notes);
    if (notes.size() > 600) notes = notes.substr(0, 600) + L"...";
    wstring m = L"גרסה " + info.latest + L" זמינה (הגרסה שלך: " + APP_VERSION + L").";
    if (!notes.empty()) m += L"\n\nמה חדש:\n" + notes;
    m += L"\n\nלהוריד ולהתקין עכשיו? התוכנה תופעל מחדש. ההגדרות, הגיבויים והיומנים נשמרים.";
    if (info.shaUrl.empty()) m += L"\n\nשים לב: לגרסה זו לא פורסם קובץ SHA-256, ולכן לא ניתן לאמת את הקובץ שיורד.";
    if (!MsgAsk(m)) return;
    StartWork(K_UPDAPPLY, [] { DoUpdateApply(); });
}
static void ApplyInstallResults() {
    Guard g(g_lock);
    for (auto& u : g_updates) {
        auto it = g_installRes.find(u.id);
        if (it != g_installRes.end()) u.status = it->second;
        else if (u.status == L"בתור") u.status = L"לא הותקן";
    }
}
static void AskReboot() {
    bool reboot; { Guard g(g_lock); reboot = g_reboot; }
    if (!reboot || !MsgAsk(L"נדרשת הפעלה מחדש כדי להשלים את התקנת הדרייברים. להפעיל מחדש עכשיו?")) return;
    HANDLE tok; TOKEN_PRIVILEGES tp;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &tok)) {
        LookupPrivilegeValueW(NULL, SE_SHUTDOWN_NAME, &tp.Privileges[0].Luid); tp.PrivilegeCount = 1; tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
        AdjustTokenPrivileges(tok, FALSE, &tp, 0, NULL, NULL); CloseHandle(tok);
    }
    ExitWindowsEx(EWX_REBOOT, SHTDN_REASON_MAJOR_SOFTWARE | SHTDN_REASON_MINOR_INSTALLATION | SHTDN_REASON_FLAG_PLANNED);
}
static void Relaunch(const wstring& exe, const wchar_t* args) {
    if (g_mutex) { CloseHandle(g_mutex); g_mutex = NULL; }   // let the new copy start
    Open(exe, args);
}
static void CheckScheduledResult(bool notify) {
    wstring stamp; wstring text = LastRunText(&stamp);
    if (stamp.empty() || stamp == g_set.seenRun) return;
    g_set.seenRun = stamp;
    WritePrivateProfileStringW(L"Precis", L"SeenScheduledRun", stamp.c_str(), g_settingsFile.c_str());
    if (notify) TrayBalloon(L"Precis - סריקה מתוזמנת", text.substr(text.find(L" · ") == wstring::npos ? 0 : text.find(L" · ") + 3));
    if (hLastRun) SetText(hLastRun, text);
}

static void OnDone(int kind) {
    if (kind != K_UPDCHECK_SILENT) { g_busy = false; g_busyKind = 0; SetBusyUi(false); }
    switch (kind) {
    case K_IDENTITY:
        ShowIdentity(); FillDevices();
        if (!g_updChecked && UpdateConfigured() && Checked(hAutoUpd)) { g_updChecked = true; StartUpdateCheck(true); }
        break;
    case K_SCAN: {
        FillUpdates();
        size_t n; { Guard g(g_lock); n = g_updates.size(); }
        if (n == 0) SetStatus(L"כל הדרייברים מעודכנים לפי Windows Update");
        break; }
    case K_INSTALL:
        ApplyInstallResults(); FillUpdates(); FillBackups(); AskReboot();
        break;
    case K_SCANINSTALL: {
        bool found; { Guard g(g_lock); found = g_autoFound; }
        ApplyInstallResults(); FillUpdates(); FillBackups();
        if (found) {
            int ok = 0, fail = 0;
            { Guard g(g_lock); for (auto& kv : g_installRes) { if (kv.second.rfind(L"הותקן", 0) == 0) ok++; else fail++; } }
            wstring s = F(L"סריקה ועדכון הסתיימו: %d הותקנו, %d לא הותקנו", ok, fail);
            SetStatus(s, 100);
            if (!IsWindowVisible(g_hwnd)) TrayBalloon(L"Precis Driver Suite", s);
            AskReboot();
        } else if (!IsWindowVisible(g_hwnd)) TrayBalloon(L"Precis Driver Suite", L"כל הדרייברים מעודכנים.");
        break; }
    case K_BACKUP: case K_RESTORE: FillBackups(); break;
    case K_PACKINSTALL: break;
    case K_HEALTH: FillHealth(); break;
    case K_BATTERY: { wstring p; { Guard g(g_lock); p = g_batteryReport; } if (!p.empty()) Open(p); break; }
    case K_PACK: {
        PackRes r; { Guard g(g_lock); r = g_packRes; }
        wstring t = L"החבילה נשמרה: " + r.path + F(L"\n%d קובצי INF", r.count);
        if (!r.zip.empty()) t += L"\nקובץ ZIP: " + r.zip;
        if (r.count == 0) t = L"הייצוא נכשל. הפרטים ביומן.";
        SetText(hPackRes, t);
        if (r.count > 0) Open(r.path);
        break; }
    case K_UPDCHECK: case K_UPDCHECK_SILENT: {
        UpdInfo info; { Guard g(g_lock); info = g_updInfo; }
        if (!info.ok) { if (kind == K_UPDCHECK) MsgInfo(L"לא ניתן לבדוק עדכונים כרגע.\n" + info.error); break; }
        if (info.newer) {
            SetBanner(true, L"גרסה חדשה של Precis זמינה: " + info.latest + L" (הגרסה שלך: " + APP_VERSION + L")");
            SetText(hAppUpd, L"עדכון זמין: " + info.latest); InvalidateRect(hAppUpd, NULL, FALSE);
            if (kind == K_UPDCHECK) ApplyUpdateFlow();
        } else {
            SetBanner(false, L"");
            if (kind == K_UPDCHECK) MsgInfo(F(L"יש לך את הגרסה העדכנית ביותר (%ls).", APP_VERSION));
        }
        break; }
    case K_UPDAPPLY: {
        bool ok; wstring err, ver; { Guard g(g_lock); ok = g_updApplied; err = g_updInfo.error; ver = g_updInfo.latest; }
        if (!ok) { MsgInfo(L"העדכון נכשל. הפרטים ביומן.\n" + err); break; }
        MsgInfo(L"Precis עודכנה לגרסה " + ver + L" ותופעל מחדש עכשיו.");
        Relaunch(g_exePath, g_portable ? L"-portable" : NULL);
        TrayRemove();
        DestroyWindow(g_hwnd);
        break; }
    }
}

static bool CanExitNow() {
    if (g_busy && (g_busyKind == K_INSTALL || g_busyKind == K_SCANINSTALL || g_busyKind == K_RESTORE || g_busyKind == K_PACKINSTALL || g_busyKind == K_UPDAPPLY)) {
        ShowFromTray();
        MsgInfo(L"התקנה, שחזור או עדכון בתהליך. סגירה עכשיו עלולה להשאיר את המחשב או את התוכנה במצב לא תקין. המתן לסיום.");
        return false;
    }
    return true;
}

// ---------- commands ----------
enum { ID_TRAY_OPEN = 9001, ID_TRAY_SCAN, ID_TRAY_EXIT };
static void SaveScheduleFromUi() {
    Schedule s;
    s.enabled = Checked(hChkSched);
    s.weekly  = SendMessageW(hCbFreq, CB_GETCURSEL, 0, 0) == 1;
    s.day     = std::max(0, (int)SendMessageW(hCbDay, CB_GETCURSEL, 0, 0));
    s.hour    = std::max(0, (int)SendMessageW(hCbHour, CB_GETCURSEL, 0, 0));
    s.minute  = std::max(0, (int)SendMessageW(hCbMin, CB_GETCURSEL, 0, 0)) * 5;
    s.install = SendMessageW(hCbAct, CB_GETCURSEL, 0, 0) != 1;
    wstring err;
    if (!ApplySchedule(s, Checked(hChkBackup), Checked(hChkRestore), err)) {
        MsgInfo(L"לא ניתן לשמור את התזמון ב-Windows.\n" + err);
        return;
    }
    g_sched = s; SaveSchedule();
    Log(s.enabled ? L"סריקה מתוזמנת נשמרה: " + ScheduleText(s) : L"הסריקה המתוזמנת בוטלה");
    SetStatus(s.enabled ? L"התזמון נשמר. הסריקה הבאה: " + NextRunText(s) : L"הסריקה המתוזמנת בוטלה");
    RefreshSchedPage(); UpdateSafety();
}
static void OnCommand(HWND c, int code) {
    for (int i = 0; i < NPAGES; i++) if (c == hNav[i]) { ShowPage(i); if (i == PG_BACKUP) FillBackups(); if (i == PG_SCHED) RefreshSchedPage(); return; }
    if (c == hSearch && code == EN_CHANGE) { FillDevices(); return; }
    if (code == CBN_SELCHANGE) { UpdateSchedControls(); return; }
    if (code != BN_CLICKED) return;
    if (c == hBReid) StartWork(K_IDENTITY, [] { DoIdentity(); });
    else if (c == hBScanD || c == hBAuto) StartScanAndUpdate();
    else if (c == hBScan) StartWork(K_SCAN, [] { wstring e; DoScan(e); });
    else if (c == hBSelAll) {
        int n = ListView_GetItemCount(hLvUpd); bool all = true;
        for (int i = 0; i < n; i++) if (!ListView_GetCheckState(hLvUpd, i)) all = false;
        for (int i = 0; i < n; i++) ListView_SetCheckState(hLvUpd, i, !all);
    }
    else if (c == hChkBackup) {
        if (!Checked(hChkBackup) && !MsgAsk(L"לדלג על גיבוי הדרייברים לפני ההתקנה?\n\nההתקנה תהיה מהירה יותר, אבל אם דרייבר חדש יגרום לבעיה לא יהיה אפשר לחזור לגרסה הקודמת מתוך Precis.\nההגדרה תישמר להפעלות הבאות."))
            SetChecked(hChkBackup, true);
        UpdateSafety(); SaveSettings();
        if (g_sched.enabled && g_sysFeatures) { wstring e; ApplySchedule(g_sched, Checked(hChkBackup), Checked(hChkRestore), e); }
    }
    else if (c == hChkRestore) {
        UpdateSafety(); SaveSettings();
        if (g_sched.enabled && g_sysFeatures) { wstring e; ApplySchedule(g_sched, Checked(hChkBackup), Checked(hChkRestore), e); }
    }
    else if (c == hBInstall) {
        if (!g_isAdmin) { MsgInfo(L"התקנה דורשת הרשאות מנהל. הפעל את התוכנה כמנהל."); return; }
        vector<wstring> ids;
        { Guard g(g_lock);
          int n = ListView_GetItemCount(hLvUpd);
          for (int i = 0; i < n; i++) {
              LVITEMW it; ZeroMemory(&it, sizeof it); it.mask = LVIF_PARAM; it.iItem = i; ListView_GetItem(hLvUpd, &it);
              size_t idx = (size_t)it.lParam;
              if (ListView_GetCheckState(hLvUpd, i) && idx < g_updates.size() && g_updates[idx].status == L"זמין") ids.push_back(g_updates[idx].id);
          } }
        if (ids.empty()) { MsgInfo(L"לא נבחרו עדכונים."); return; }
        bool b = Checked(hChkBackup), r = Checked(hChkRestore);
        wstring m = F(L"להתקין %d עדכוני דרייברים?\n\n", (int)ids.size());
        m += r ? L"✓ נקודת שחזור\n" : L"✗ ללא נקודת שחזור\n";
        m += b ? L"✓ גיבוי הדרייברים הקיימים" : L"✗ ללא גיבוי הדרייברים הקיימים";
        if (!MsgAsk(m)) return;
        { Guard g(g_lock); g_installReq.ids = ids; g_installReq.backup = b; g_installReq.restore = r; g_installRes.clear(); g_reboot = false;
          for (auto& u : g_updates) if (std::find(ids.begin(), ids.end(), u.id) != ids.end()) u.status = L"בתור"; }
        FillUpdates();
        StartWork(K_INSTALL, [] { DoInstall(); });
    }
    else if (c == hChkProb) FillDevices();
    else if (c == hBCopyHw) {
        int i = ListView_GetNextItem(hLvDev, -1, LVNI_SELECTED);
        if (i < 0) { SetStatus(L"בחר התקן מהטבלה"); return; }
        wchar_t b[1024] = L""; ListView_GetItemText(hLvDev, i, 6, b, 1024);
        if (b[0]) SetClip(b, L"Hardware ID הועתק");
    }
    else if (c == hBReport) {
        if (!g_id.valid) { SetStatus(L"הזיהוי עדיין לא הסתיים"); return; }
        wstring p = ExportReport(); SetStatus(L"הדוח נשמר: " + p); Open(p);
    }
    else if (c == hBCopyId) {
        Identity id; { Guard g(g_lock); id = g_id; }
        if (!id.valid) { SetStatus(L"הזיהוי עדיין לא הסתיים"); return; }
        SetClip(L"Vendor: " + id.vendor + L"\r\nModel: " + id.model + L"\r\n" + id.keyName + L": " + id.key + L"\r\nSerial: " + id.serial + L"\r\nFamily: " + id.family +
                L"\r\nBIOS: " + id.bios + L"\r\nBoard: " + id.board + L"\r\nCPU: " + id.cpu + L"\r\nOS: " + id.os + L"\r\nUUID: " + id.uuid, L"פרטי הזיהוי הועתקו");
    }
    else if (c == hBBackupNow) {
        if (!g_isAdmin) { MsgInfo(L"גיבוי דרייברים דורש הרשאות מנהל."); return; }
        StartWork(K_BACKUP, [] {
            SetStatus(L"מגבה דרייברים...", 40);
            wstring dir = Join(g_backupRoot, Stamp(0)), out;
            DWORD rc = ExportDrivers(dir, out);
            Log(F(L"גיבוי: %ls (קוד %lu)", dir.c_str(), rc));
            SetStatus(L"הגיבוי הושלם", 100);
        });
    }
    else if (c == hBRestore) {
        if (!g_isAdmin) { MsgInfo(L"שחזור דרייברים דורש הרשאות מנהל."); return; }
        int sel = (int)SendMessageW(hLbBackups, LB_GETCURSEL, 0, 0);
        if (sel < 0) { MsgInfo(L"בחר גיבוי מהרשימה."); return; }
        wchar_t t[512]; SendMessageW(hLbBackups, LB_GETTEXT, sel, (LPARAM)t);
        wstring name = t; name = name.substr(0, name.find(L' '));
        wstring dir = Join(g_backupRoot, name);
        if (!DirExists(dir)) { MsgInfo(L"תיקיית הגיבוי לא נמצאה."); FillBackups(); return; }
        if (MsgAsk(L"לשחזר את הדרייברים מהגיבוי " + name + L"?")) StartWork(K_RESTORE, [dir] { DoAddDrivers(dir); });
    }
    else if (c == hBOpenBk) Open(g_backupRoot);
    else if (c == hBSysRestore) Open(Join(SysDir(), L"rstrui.exe"));
    else if (c == hBVTool) { Identity id; { Guard g(g_lock); id = g_id; } wstring t = VendorTool(id); if (!t.empty()) Open(t); }
    else if (c == hBVSite) {
        Identity id; { Guard g(g_lock); id = g_id; }
        wstring u = VendorUrl(id); if (u.empty()) return;
        if (ValidVal(id.serial)) SetClip(id.serial, L"המספר הסידורי הועתק ללוח");
        Open(u);
    }
    else if (c == hBVOpt) Open(L"ms-settings:windowsupdate-optionalupdates");
    else if (c == hBOpenLog) { if (FileExists(g_logFile)) Open(L"notepad.exe", (L"\"" + g_logFile + L"\"").c_str()); }
    else if (c == hDonate) { Open(DONATE_URL); SetStatus(L"תודה על התמיכה!"); }
    else if (c == hDark) { ApplyTheme(Checked(hDark)); SaveSettings(); }
    else if (c == hAutoUpd) SaveSettings();
    else if (c == hBHealth) StartWork(K_HEALTH, [] { DoHealth(); });
    else if (c == hBBattery) {
        if (Wmi(L"ROOT\\CIMV2", L"SELECT Name FROM Win32_Battery", { L"Name" }).empty()) { MsgInfo(L"לא נמצאה סוללה במחשב הזה."); return; }
        StartWork(K_BATTERY, [] { DoBatteryReport(); });
    }
    else if (c == hBPackExp) {
        if (!g_isAdmin) { MsgInfo(L"ייצוא דרייברים דורש הרשאות מנהל."); return; }
        if (!g_id.valid) { SetStatus(L"הזיהוי עדיין לא הסתיים"); return; }
        wstring f = PickFolder(L"בחר היכן לשמור את חבילת הדרייברים (מומלץ: דיסק-און-קי או כונן חיצוני)");
        if (f.empty()) return;
        SetText(hPackRes, L"");
        { Guard g(g_lock); g_packReq.folder = f; g_packReq.zip = Checked(hChkZip); }
        StartWork(K_PACK, [] { DoPack(); });
    }
    else if (c == hBPackInst) {
        if (!g_isAdmin) { MsgInfo(L"התקנת דרייברים דורשת הרשאות מנהל."); return; }
        wstring f = PickFolder(L"בחר את תיקיית חבילת הדרייברים");
        if (f.empty()) return;
        wstring target = DirExists(Join(f, L"Drivers")) ? Join(f, L"Drivers") : f;
        int n = CountFiles(target, L".inf");
        if (n == 0) { MsgInfo(L"לא נמצאו קובצי INF בתיקייה שנבחרה."); return; }
        wstring m = F(L"להתקין %d קובצי דרייברים מהתיקייה?\n", n) + target;
        wstring man = Join(f, L"manifest.json"); if (!FileExists(man)) { size_t sl = f.find_last_of(L'\\'); if (sl != wstring::npos) man = Join(f.substr(0, sl), L"manifest.json"); }
        string mb;
        if (FileExists(man) && ReadBytes(man, mb)) {
            wstring mj = FromUtf8(mb);
            wstring mv = JsonStr(mj, L"Vendor"), mm = JsonStr(mj, L"Model");
            m += L"\n\nהחבילה נוצרה עבור: " + mv + L" " + mm;
            Identity id; { Guard g(g_lock); id = g_id; }
            if (id.valid && mm != id.model) m += L"\nשים לב: המחשב הנוכחי הוא " + id.vendor + L" " + id.model + L". Windows יתקין רק דרייברים שמתאימים לחומרה, אבל עדיף להשתמש בחבילה של אותו דגם.";
        }
        if (MsgAsk(m)) StartWork(K_PACKINSTALL, [target] { DoAddDrivers(target); });
    }
    // startup & schedule
    else if (c == hChkStartup || c == hChkStartMin) {
        SaveSettings();
        wstring err;
        bool on = Checked(hChkStartup);
        if (!SetStartup(on, Checked(hChkStartMin), err)) {
            SetChecked(hChkStartup, false);
            MsgInfo(L"לא ניתן להגדיר הפעלה עם Windows.\n" + err);
        } else {
            Log(on ? L"הפעלה עם Windows הופעלה" : L"הפעלה עם Windows בוטלה");
            SetStatus(on ? L"Precis תיפתח בכניסה הבאה ל-Windows" : L"ההפעלה האוטומטית בוטלה");
        }
        RefreshSchedPage();
    }
    else if (c == hChkSched) UpdateSchedControls();
    else if (c == hBSchedSave) SaveScheduleFromUi();
    else if (c == hBSchedRun) {
        wstring err;
        if (RunScheduledNow(err)) { SetStatus(L"הסריקה המתוזמנת הופעלה ברקע. התוצאה תופיע כאן ובקובץ היומן."); Log(L"הסריקה המתוזמנת הופעלה ידנית"); }
        else MsgInfo(L"לא ניתן להפעיל את הסריקה.\n" + err);
    }
    else if (c == hBUninstall) {
        if (!CanExitNow()) return;
        if (!MsgAsk(L"להסיר את Precis Driver Suite מהמחשב?\nהתוכנה תיסגר וההסרה תתחיל.")) return;
        wchar_t args[] = L"-uninstall";
        Relaunch(g_exePath, args);
        TrayRemove();
        DestroyWindow(g_hwnd);
    }
    else if (c == hAppUpd) {
        if (!UpdateConfigured()) {
            MsgInfo(L"מקור העדכונים עדיין לא הוגדר.\nיש להגדיר את המאגר ב-GitHub (למשל: username/precis-driver-suite) בשדה UpdateRepo בקובץ:\n" + g_settingsFile +
                    L"\n\nדוגמה:\n[Precis]\nUpdateRepo=username/precis-driver-suite");
            return;
        }
        UpdInfo info; { Guard g(g_lock); info = g_updInfo; }
        if (info.ok && info.newer) { ApplyUpdateFlow(); return; }
        StartUpdateCheck(false);
    }
    else if (c == hBannerBtn) ApplyUpdateFlow();
}
static void OnMenu(int id) {
    if (id == ID_TRAY_OPEN) ShowFromTray();
    else if (id == ID_TRAY_SCAN) { ShowFromTray(); StartScanAndUpdate(); }
    else if (id == ID_TRAY_EXIT) { if (CanExitNow()) { TrayRemove(); DestroyWindow(g_hwnd); } }
}

// ---------- window procedure ----------
static UINT g_msgShow = 0, g_msgQuit = 0;
static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (g_msgShow && m == g_msgShow) { ShowFromTray(); return 0; }
    if (g_msgQuit && m == g_msgQuit) {   // sent by the installer / uninstaller
        if (g_busy && (g_busyKind == K_INSTALL || g_busyKind == K_SCANINSTALL || g_busyKind == K_RESTORE || g_busyKind == K_PACKINSTALL || g_busyKind == K_UPDAPPLY)) return 0;
        TrayRemove(); DestroyWindow(h); return 0;
    }
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); Paint(dc); EndPaint(h, &ps); return 0; }
    case WM_SIZE:
        if (w == SIZE_MINIMIZED && g_trayIcon) { ShowWindow(h, SW_HIDE); return 0; }
        Layout(); return 0;
    case WM_GETMINMAXINFO: { MINMAXINFO* mm = (MINMAXINFO*)l; mm->ptMinTrackSize.x = S(980); mm->ptMinTrackSize.y = S(720); return 0; }
    case WM_CTLCOLORSTATIC: case WM_CTLCOLOREDIT: case WM_CTLCOLORLISTBOX: case WM_CTLCOLORBTN: {
        HDC dc = (HDC)w; HWND c = (HWND)l;
        auto it = g_meta.find(c);
        LMeta mt = it == g_meta.end() ? LMeta{ R_NORMAL, true } : it->second;
        if (m == WM_CTLCOLOREDIT || m == WM_CTLCOLORLISTBOX) mt.card = true;
        COLORREF bg = mt.card ? P.card : P.bg; HBRUSH br = mt.card ? bCard : bBg;
        COLORREF fg = P.fg;
        switch (mt.role) {
            case R_SUB: fg = P.sub; break; case R_ACCENT: fg = P.accent; break; case R_WARN: fg = C_WARN; break;
            case R_SIDE: fg = C_SIDETXT; bg = P.side; br = bSide; break; case R_SIDESUB: fg = C_SIDESUB; bg = P.side; br = bSide; break;
            case R_BANNER: fg = RGB(255, 255, 255); bg = P.accent; br = bAccent; break;
        }
        SetTextColor(dc, fg); SetBkColor(dc, bg);
        return (LRESULT)br;
    }
    case WM_DRAWITEM: { DRAWITEMSTRUCT* d = (DRAWITEMSTRUCT*)l; if (d->CtlType == ODT_BUTTON) { DrawButton(d); return TRUE; } break; }
    case WM_COMMAND:
        if (l) OnCommand((HWND)l, HIWORD(w));
        else if (HIWORD(w) == 0) OnMenu(LOWORD(w));
        return 0;
    case WM_APP_TRAY:
        if (LOWORD(l) == WM_LBUTTONUP || LOWORD(l) == WM_LBUTTONDBLCLK || LOWORD(l) == NIN_BALLOONUSERCLICK) { ShowFromTray(); return 0; }
        if (LOWORD(l) == WM_RBUTTONUP || LOWORD(l) == WM_CONTEXTMENU) {
            HMENU menu = CreatePopupMenu();
            AppendMenuW(menu, MF_STRING, ID_TRAY_OPEN, L"פתח את Precis");
            AppendMenuW(menu, MF_STRING | (g_busy ? MF_GRAYED : 0), ID_TRAY_SCAN, L"סרוק ועדכן הכל");
            AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
            AppendMenuW(menu, MF_STRING, ID_TRAY_EXIT, L"יציאה");
            POINT pt; GetCursorPos(&pt);
            SetForegroundWindow(h);
            TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_LAYOUTRTL | TPM_RIGHTALIGN, pt.x, pt.y, 0, h, NULL);
            PostMessageW(h, WM_NULL, 0, 0);
            DestroyMenu(menu);
        }
        return 0;
    case WM_TIMER:
        if (w == 1) CheckScheduledResult(!IsWindowVisible(h) || g_trayIcon);
        return 0;
    case WM_NOTIFY: {
        NMHDR* nh = (NMHDR*)l;
        if (nh->hwndFrom == hLvHealth && nh->code == NM_CUSTOMDRAW) {
            NMLVCUSTOMDRAW* cd = (NMLVCUSTOMDRAW*)l;
            if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
            if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) return CDRF_NOTIFYSUBITEMDRAW;
            if (cd->nmcd.dwDrawStage == (CDDS_ITEMPREPAINT | CDDS_SUBITEM)) {
                int lvl = (int)cd->nmcd.lItemlParam;
                cd->clrText = (cd->iSubItem == 3) ? (lvl == 1 ? C_OK : lvl == 2 ? C_WARN : lvl == 3 ? C_BAD : P.sub) : P.fg;
                cd->clrTextBk = P.card;
                return CDRF_NEWFONT;
            }
        }
        break;
    }
    case WM_APP_LOG: {
        vector<wstring> lines; { Guard g(g_lock); lines.swap(g_logPending); }
        wstring t; for (auto& s : lines) t += s + L"\r\n";
        int len = GetWindowTextLengthW(hLog);
        SendMessageW(hLog, EM_SETSEL, len, len); SendMessageW(hLog, EM_REPLACESEL, FALSE, (LPARAM)t.c_str());
        return 0;
    }
    case WM_APP_STATUS: {
        wstring s; { Guard g(g_lock); s = g_status; }
        SetWindowTextW(hStatus, s.c_str());
        InvalidateRect(h, &g_progRect, FALSE);
        return 0;
    }
    case WM_APP_SCANNED: FillUpdates(); return 0;
    case WM_APP_DONE: OnDone((int)w); return 0;
    case WM_CLOSE:
        if (g_trayIcon) {
            // started with Windows: closing the window keeps Precis next to the clock
            ShowWindow(h, SW_HIDE);
            if (!g_trayHintShown) { g_trayHintShown = true; TrayBalloon(L"Precis Driver Suite", L"Precis ממשיכה לפעול ליד השעון. ליציאה: קליק ימני על הסמל > יציאה."); }
            return 0;
        }
        if (!CanExitNow()) return 0;
        DestroyWindow(h); return 0;
    case WM_DESTROY: TrayRemove(); g_hwnd = NULL; PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

// ---------- building the window ----------
static void BuildUi() {
    const wchar_t* navs[NPAGES] = { L"לוח בקרה", L"עדכוני דרייברים", L"התקנים ודרייברים", L"בריאות המחשב", L"חבילת דרייברים", L"גיבוי ושחזור", L"כלי יצרן", L"הפעלה ותזמון", L"יומן" };
    for (int i = 0; i < NPAGES; i++) hNav[i] = MkButton(-1, navs[i], B_NAV);
    hLove = MkLabel(-1, L"אהבתם את Precis?", fSmall, R_SIDE);
    hDonate = MkButton(-1, L"תמכו בפרויקט ב-PayPal", B_DONATE);
    hDark = MkCheck(-1, L"מצב כהה", false, R_SIDE);
    hAutoUpd = MkCheck(-1, L"בדוק עדכונים בהפעלה", false, R_SIDE);
    hAppUpd = MkButton(-1, L"בדוק עדכונים לתוכנה", B_SIDEBTN);
    wstring ver = wstring(L"גרסה ") + APP_VERSION;
    if (g_store) ver += L"  ·  Microsoft Store";
    if (!g_isAdmin) ver += L"  ·  ללא הרשאות מנהל";
    if (g_portable) ver += L"  ·  מצב נייד";
    hVer = MkLabel(-1, ver.c_str(), fSmall, R_SIDESUB);
    hStatus = MkLabel(-1, L"", fBody, R_SUB, false, SS_LEFT | SS_ENDELLIPSIS);

    // dashboard
    hDTitle = MkLabel(PG_DASH, L"לוח בקרה", fTitle);
    hDSub = MkLabel(PG_DASH, L"זיהוי מדויק של המחשב שעליו התוכנה פועלת", fBody, R_SUB);
    hBannerTxt = MkLabel(PG_DASH, L"", fBodyB, R_BANNER);
    hBannerBtn = MkButton(PG_DASH, L"עדכן עכשיו", B_BANNER);
    hVendor = MkLabel(PG_DASH, L"...", fH2, R_ACCENT, true);
    hModel = MkLabel(PG_DASH, L"מזהה...", fModel, R_NORMAL, true, SS_LEFT | SS_ENDELLIPSIS);
    const wchar_t* keys[8] = { L"מזהה דגם", L"מספר סידורי", L"משפחה", L"BIOS", L"לוח אם", L"מעבד", L"מערכת הפעלה", L"זיכרון" };
    for (int i = 0; i < 8; i++) {
        hK[i] = MkLabel(PG_DASH, keys[i], fBody, R_SUB, true);
        hV[i] = MkLabel(PG_DASH, L"", fBodyB, R_NORMAL, true);
    }
    hScoreLbl = MkLabel(PG_DASH, L"ציון ביטחון בזיהוי", fBody, R_SUB, true, SS_CENTER);
    hScore = MkLabel(PG_DASH, L"--", fScore, R_NORMAL, true, SS_CENTER);
    hWarn = MkLabel(PG_DASH, L"", fSmall, R_WARN, true, SS_CENTER);
    const wchar_t* sl[3] = { L"דרייברים מותקנים", L"התקנים עם בעיה", L"עדכונים שנמצאו" };
    for (int i = 0; i < 3; i++) { hStatLbl[i] = MkLabel(PG_DASH, sl[i], fBody, R_SUB, true); hStat[i] = MkLabel(PG_DASH, i == 2 ? L"לא נסרק" : L"-", fStat, R_NORMAL, true); }
    hBScanD = MkButton(PG_DASH, L"סרוק ועדכן הכל", B_PRIMARY);
    hBReid = MkButton(PG_DASH, L"זהה מחדש", B_SECONDARY);
    hBReport = MkButton(PG_DASH, L"ייצא דוח", B_SECONDARY);
    hBCopyId = MkButton(PG_DASH, L"העתק פרטי זיהוי", B_SECONDARY);
    hAutoHint = MkLabel(PG_DASH, L"", fSmall, R_SUB);

    // updates
    hUTitle = MkLabel(PG_UPD, L"עדכוני דרייברים", fTitle);
    hUDesc = MkLabel(PG_UPD, L"מקור: Windows Update (דרייברים חתומים ומאושרים לחומרה של המחשב). ההתקנה מתבצעת בסדר: Chipset, אחסון, רשת, גרפיקה, שמע ושאר הרכיבים.", fBody, R_SUB);
    hBAuto = MkButton(PG_UPD, L"סרוק ועדכן הכל", B_PRIMARY);
    hBScan = MkButton(PG_UPD, L"סרוק בלבד", B_SECONDARY);
    hBInstall = MkButton(PG_UPD, L"התקן נבחרים", B_SECONDARY);
    hBSelAll = MkButton(PG_UPD, L"בחר / בטל הכל", B_SECONDARY);
    hUCardHdr = MkLabel(PG_UPD, L"לפני ההתקנה", fBodyB, R_NORMAL, true);
    hChkRestore = MkCheck(PG_UPD, L"צור נקודת שחזור של Windows", true);
    hChkBackup = MkCheck(PG_UPD, L"גבה את הדרייברים הקיימים", true);
    hSafety = MkLabel(PG_UPD, L"", fBody, R_WARN, true);
    hLvUpd = MkList(PG_UPD, true, { L"עדכון", L"סוג", L"יצרן", L"תאריך", L"MB", L"סטטוס" });

    // devices
    hVTitle = MkLabel(PG_DEV, L"התקנים ודרייברים", fTitle);
    hSearchLbl = MkLabel(PG_DEV, L"חיפוש:", fBody, R_SUB);
    hSearch = Reg(PG_DEV, CreateWindowExW(WS_EX_RTLREADING | WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 0, 0, g_hwnd, NULL, g_hInst, NULL));
    SendMessageW(hSearch, WM_SETFONT, (WPARAM)fBody, 0);
    SendMessageW(hSearch, EM_SETCUEBANNER, TRUE, (LPARAM)L"שם התקן, יצרן או Hardware ID");
    hChkProb = MkCheck(PG_DEV, L"הצג רק התקנים עם בעיה");
    hBCopyHw = MkButton(PG_DEV, L"העתק Hardware ID", B_SECONDARY);
    hLvDev = MkList(PG_DEV, false, { L"התקן", L"סוג", L"ספק", L"גרסה", L"תאריך", L"בעיה", L"Hardware ID" });

    // health
    hHTitle = MkLabel(PG_HEALTH, L"בריאות המחשב", fTitle);
    hHDesc = MkLabel(PG_HEALTH, L"בדיקה מהירה של סוללה, דיסקים, BIOS, אבטחה ומצב המערכת.", fBody, R_SUB);
    hBHealth = MkButton(PG_HEALTH, L"הרץ בדיקה", B_PRIMARY);
    hBBattery = MkButton(PG_HEALTH, L"דוח סוללה מלא", B_SECONDARY);
    hHSummary = MkLabel(PG_HEALTH, L"", fBodyB);
    hLvHealth = MkList(PG_HEALTH, false, { L"תחום", L"בדיקה", L"תוצאה", L"מצב" });

    // pack
    hPTitle = MkLabel(PG_PACK, L"חבילת דרייברים", fTitle);
    hPDesc = MkLabel(PG_PACK, L"לפני פירמוט: שומרים את כל הדרייברים של המחשב לתיקייה או לדיסק-און-קי, ומתקינים אותם אחרי התקנה נקייה של Windows, גם בלי חיבור לאינטרנט.", fBody, R_SUB);
    hP1Hdr = MkLabel(PG_PACK, L"ייצוא חבילה מהמחשב הזה", fH2, R_NORMAL, true);
    hP1Desc = MkLabel(PG_PACK, L"החבילה כוללת את כל הדרייברים, קובץ פרטי מחשב (manifest.json) וקובץ Install-Drivers.cmd להתקנה בלחיצה.", fBody, R_SUB, true);
    hBPackExp = MkButton(PG_PACK, L"בחר תיקייה וייצא", B_PRIMARY, true);
    hChkZip = MkCheck(PG_PACK, L"צור גם קובץ ZIP", true);
    hPackRes = MkLabel(PG_PACK, L"", fBody, R_NORMAL, true);
    hP2Hdr = MkLabel(PG_PACK, L"התקנה מחבילה", fH2, R_NORMAL, true);
    hP2Desc = MkLabel(PG_PACK, L"בחר תיקיית חבילה שנוצרה ב-Precis, או כל תיקייה עם קובצי INF. Windows מתקין רק דרייברים שמתאימים לחומרה של המחשב.", fBody, R_SUB, true);
    hBPackInst = MkButton(PG_PACK, L"בחר חבילה והתקן", B_PRIMARY, true);

    // backup
    hKTitle = MkLabel(PG_BACKUP, L"גיבוי ושחזור", fTitle);
    hKDesc = MkLabel(PG_BACKUP, L"כברירת מחדל כל התקנה יוצרת גיבוי מלא של הדרייברים הקיימים (אפשר לדלג על כך במסך העדכונים). ניתן לשחזר גיבוי, או לחזור לנקודת שחזור של Windows.", fBody, R_SUB);
    hLbBackups = Reg(PG_BACKUP, CreateWindowExW(WS_EX_RTLREADING | WS_EX_LAYOUTRTL, L"LISTBOX", L"", WS_CHILD | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 0, 0, 0, 0, g_hwnd, NULL, g_hInst, NULL));
    SendMessageW(hLbBackups, WM_SETFONT, (WPARAM)fBody, 0);
    SendMessageW(hLbBackups, LB_SETITEMHEIGHT, 0, S(26));
    hBBackupNow = MkButton(PG_BACKUP, L"גבה עכשיו", B_PRIMARY, true);
    hBRestore = MkButton(PG_BACKUP, L"שחזר גיבוי נבחר", B_SECONDARY, true);
    hBOpenBk = MkButton(PG_BACKUP, L"פתח תיקייה", B_SECONDARY, true);
    hBSysRestore = MkButton(PG_BACKUP, L"שחזור מערכת של Windows", B_SECONDARY, true);

    // vendor
    hTTitle = MkLabel(PG_VENDOR, L"כלי יצרן", fTitle);
    hTDesc = MkLabel(PG_VENDOR, L"לדרייברים ייעודיים לדגם, עדכוני BIOS וקושחה - דרך הכלים והאתרים הרשמיים של היצרן.", fBody, R_SUB);
    hVendTitle = MkLabel(PG_VENDOR, L"", fH3, R_NORMAL, true);
    hVendInfo = MkLabel(PG_VENDOR, L"", fBody, R_SUB, true);
    hBVTool = MkButton(PG_VENDOR, L"פתח את כלי היצרן", B_PRIMARY, true);
    hBVSite = MkButton(PG_VENDOR, L"דף הדרייברים הרשמי", B_SECONDARY, true);
    hBVOpt = MkButton(PG_VENDOR, L"עדכונים אופציונליים ב-Windows", B_SECONDARY, true);

    // startup & schedule
    hSTitle = MkLabel(PG_SCHED, L"הפעלה ותזמון", fTitle);
    hSDesc = MkLabel(PG_SCHED, L"הפעלה אוטומטית עם Windows וסריקת דרייברים קבועה בשעה שתבחר.", fBody, R_SUB);
    hSAHdr = MkLabel(PG_SCHED, L"הפעלה עם Windows", fH2, R_NORMAL, true);
    hChkStartup = MkCheck(PG_SCHED, L"הפעל את Precis אוטומטית בכניסה ל-Windows", true);
    hChkStartMin = MkCheck(PG_SCHED, L"התחל ממוזער ליד השעון (אזור ההודעות)", true);
    hStartInfo = MkLabel(PG_SCHED, L"", fSmall, R_SUB, true);
    hSBHdr = MkLabel(PG_SCHED, L"סריקה מתוזמנת", fH2, R_NORMAL, true);
    hChkSched = MkCheck(PG_SCHED, L"הפעל סריקה אוטומטית", true);
    hLblFreq = MkLabel(PG_SCHED, L"תדירות:", fBody, R_SUB, true);
    hCbFreq = MkCombo(PG_SCHED, { L"כל יום", L"פעם בשבוע" });
    hLblDay = MkLabel(PG_SCHED, L"יום:", fBody, R_SUB, true);
    hCbDay = MkCombo(PG_SCHED, { L"ראשון", L"שני", L"שלישי", L"רביעי", L"חמישי", L"שישי", L"שבת" });
    hLblTime = MkLabel(PG_SCHED, L"שעה:", fBody, R_SUB, true);
    hCbHour = MkCombo(PG_SCHED, {});
    for (int i = 0; i < 24; i++) SendMessageW(hCbHour, CB_ADDSTRING, 0, (LPARAM)F(L"%02d", i).c_str());
    hLblColon = MkLabel(PG_SCHED, L":", fBodyB, R_NORMAL, true);
    hCbMin = MkCombo(PG_SCHED, {});
    for (int i = 0; i < 60; i += 5) SendMessageW(hCbMin, CB_ADDSTRING, 0, (LPARAM)F(L"%02d", i).c_str());
    hLblAct = MkLabel(PG_SCHED, L"פעולה:", fBody, R_SUB, true);
    hCbAct = MkCombo(PG_SCHED, { L"סרוק והתקן את כל העדכונים אוטומטית", L"סרוק בלבד (בלי להתקין)" });
    hBSchedSave = MkButton(PG_SCHED, L"שמור תזמון", B_PRIMARY, true);
    hBSchedRun = MkButton(PG_SCHED, L"הרץ עכשיו לבדיקה", B_SECONDARY, true);
    hSchedInfo = MkLabel(PG_SCHED, L"", fBody, R_ACCENT, true);
    hLastRun = MkLabel(PG_SCHED, L"", fBody, R_SUB, true);
    hSCHdr = MkLabel(PG_SCHED, L"התקנה", fH2, R_NORMAL, true);
    hInstInfo = MkLabel(PG_SCHED, L"", fBody, R_SUB, true, SS_LEFT | SS_PATHELLIPSIS);
    hBUninstall = MkButton(PG_SCHED, L"הסר את Precis מהמחשב", B_SECONDARY, true);

    // log
    hLTitle = MkLabel(PG_LOG, L"יומן", fTitle);
    hBOpenLog = MkButton(PG_LOG, L"פתח קובץ יומן", B_SECONDARY);
    hLog = Reg(PG_LOG, CreateWindowExW(WS_EX_RTLREADING, L"EDIT", L"", WS_CHILD | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY, 0, 0, 0, 0, g_hwnd, NULL, g_hInst, NULL));
    SendMessageW(hLog, WM_SETFONT, (WPARAM)fMono, 0);
    SendMessageW(hLog, EM_SETLIMITTEXT, 0, 0);
    g_meta[hLog] = { R_NORMAL, true };

    SetChecked(hChkBackup, g_set.backup); SetChecked(hChkRestore, g_set.restore);
    SetChecked(hDark, g_set.dark); SetChecked(hAutoUpd, g_set.autoUpdate); SetChecked(hChkZip, true);
    EnableWindow(hBInstall, FALSE); EnableWindow(hBVTool, FALSE); EnableWindow(hBVSite, FALSE);
    HWND always[] = { hNav[0], hNav[1], hNav[2], hNav[3], hNav[4], hNav[5], hNav[6], hNav[7], hNav[8], hLove, hDonate, hDark, hAutoUpd, hAppUpd, hVer, hStatus };
    for (HWND hh : always)
        if (!(g_store && (hh == hAppUpd || hh == hAutoUpd))) ShowWindow(hh, SW_SHOWNA);
    RefreshSchedPage();
    UpdateSafety();
    ApplyTheme(g_set.dark);
    SetTimer(g_hwnd, 1, 60000, NULL);   // watch for results of the scheduled scan
}
