// =====================================================================
//  Precis Driver Suite - Setup (PrecisSetup.exe)
//  Installs Precis.exe (embedded as a resource) to Program Files, creates
//  Start menu / desktop shortcuts, registers in "Apps & features" and can
//  turn on "start with Windows". Silent install: PrecisSetup.exe /S [/STARTUP] [/D=path]
// =====================================================================
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <knownfolders.h>
#include <uxtheme.h>
#include <string>
#include <algorithm>

using std::wstring;

static const wchar_t* VERSION = L"1.4.0";
static const wchar_t* PRODUCT = L"Precis Driver Suite";
static const wchar_t* UNINSTALL_KEY = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\PrecisDriverSuite";

static HINSTANCE g_inst;
static HWND g_wnd, hPathLbl, hPath, hBrowse, hChkDesk, hChkStart, hChkRun, hProg, hStatusTxt, hBtnOk, hBtnCancel, hIntro, hFoot;
static HFONT fN, fB, fT, fS;
static HICON g_icon;
static int g_dpi = 96;
static bool g_done = false, g_update = false, g_silent = false;
static wstring g_dir, g_installedExe;
static int S(int v) { return MulDiv(v, g_dpi, 96); }

static wstring Join(const wstring& a, const wstring& b) { return a.empty() ? b : (a.back() == L'\\' ? a + b : a + L"\\" + b); }
static wstring TrimSlash(wstring s) { while (!s.empty() && (s.back() == L'\\' || s.back() == L'/')) s.pop_back(); return s; }
static wstring Known(REFKNOWNFOLDERID id) { PWSTR p = NULL; wstring s; if (SUCCEEDED(SHGetKnownFolderPath(id, 0, NULL, &p)) && p) { s = p; CoTaskMemFree(p); } return s; }
static wstring RegStr(const wchar_t* name) {
    wchar_t buf[1024]; DWORD sz = sizeof buf;
    return RegGetValueW(HKEY_LOCAL_MACHINE, UNINSTALL_KEY, name, RRF_RT_REG_SZ, NULL, buf, &sz) == ERROR_SUCCESS ? wstring(buf) : L"";
}
static void Status(const wstring& t, int pct) {
    if (g_silent) return;
    SetWindowTextW(hStatusTxt, t.c_str());
    SendMessageW(hProg, PBM_SETPOS, pct, 0);
    UpdateWindow(g_wnd);
    MSG m; while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
}
static void Msg(const wstring& t, UINT icon) { if (!g_silent) MessageBoxW(g_wnd, t.c_str(), PRODUCT, MB_OK | icon | MB_RTLREADING | MB_RIGHT); }

static bool MakeShortcut(const wstring& lnk, const wstring& target, const wstring& dir) {
    IShellLinkW* sl = NULL; bool ok = false;
    if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, IID_IShellLinkW, (void**)&sl))) {
        sl->SetPath(target.c_str()); sl->SetWorkingDirectory(dir.c_str());
        sl->SetDescription(L"Precis Driver Suite - זיהוי והתקנת דרייברים"); sl->SetIconLocation(target.c_str(), 0);
        IPersistFile* pf = NULL;
        if (SUCCEEDED(sl->QueryInterface(IID_IPersistFile, (void**)&pf))) { ok = SUCCEEDED(pf->Save(lnk.c_str(), TRUE)); pf->Release(); }
        sl->Release();
    }
    return ok;
}
static void SetStr(HKEY k, const wchar_t* n, const wstring& v) { RegSetValueExW(k, n, 0, REG_SZ, (const BYTE*)v.c_str(), (DWORD)((v.size() + 1) * sizeof(wchar_t))); }
static void SetDw(HKEY k, const wchar_t* n, DWORD v) { RegSetValueExW(k, n, 0, REG_DWORD, (const BYTE*)&v, sizeof v); }

static DWORD RunWait(const wstring& exe, const wstring& args, DWORD timeoutMs) {
    wstring cl = L"\"" + exe + L"\" " + args;
    STARTUPINFOW si; ZeroMemory(&si, sizeof si); si.cb = sizeof si;
    PROCESS_INFORMATION pi; ZeroMemory(&pi, sizeof pi);
    if (!CreateProcessW(exe.c_str(), &cl[0], NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) return (DWORD)-1;
    WaitForSingleObject(pi.hProcess, timeoutMs);
    DWORD code = (DWORD)-1; GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
    return code;
}

static bool CloseRunningPrecis() {
    HWND w = FindWindowW(L"PrecisDriverSuiteWnd", NULL);
    if (!w) return true;
    if (!g_silent && MessageBoxW(g_wnd, L"Precis פתוחה כרגע. לסגור אותה כדי להמשיך בהתקנה?", PRODUCT, MB_OKCANCEL | MB_ICONQUESTION | MB_RTLREADING | MB_RIGHT) != IDOK) return false;
    PostMessageW(w, RegisterWindowMessageW(L"PrecisDriverSuite.Quit"), 0, 0);
    for (int i = 0; i < 40 && IsWindow(w); i++) Sleep(150);
    if (IsWindow(w)) { Msg(L"לא ניתן לסגור את Precis (ייתכן שמתבצעת התקנת דרייברים). המתן לסיום ונסה שוב.", MB_ICONWARNING); return false; }
    Sleep(400);
    return true;
}

static bool DoInstall(bool desktop, bool startup) {
    Status(L"מכין את ההתקנה...", 5);
    if (!CloseRunningPrecis()) return false;

    // 1. files
    Status(L"מעתיק קבצים...", 25);
    if (SHCreateDirectoryExW(NULL, g_dir.c_str(), NULL) != ERROR_SUCCESS && GetFileAttributesW(g_dir.c_str()) == INVALID_FILE_ATTRIBUTES) {
        Msg(L"לא ניתן ליצור את תיקיית ההתקנה:\n" + g_dir, MB_ICONERROR); return false;
    }
    HRSRC r = FindResourceW(g_inst, MAKEINTRESOURCEW(100), RT_RCDATA);
    HGLOBAL hg = r ? LoadResource(g_inst, r) : NULL;
    const void* data = hg ? LockResource(hg) : NULL;
    DWORD size = r ? SizeofResource(g_inst, r) : 0;
    if (!data || !size) { Msg(L"קובץ ההתקנה פגום.", MB_ICONERROR); return false; }
    wstring exe = Join(g_dir, L"Precis.exe"), tmp = exe + L".new", old = exe + L".old";
    HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD w = 0;
    bool wrote = f != INVALID_HANDLE_VALUE && WriteFile(f, data, size, &w, NULL) && w == size;
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    if (!wrote) { DeleteFileW(tmp.c_str()); Msg(L"לא ניתן לכתוב את קובץ התוכנה.", MB_ICONERROR); return false; }
    DeleteFileW(old.c_str());
    if (GetFileAttributesW(exe.c_str()) != INVALID_FILE_ATTRIBUTES) MoveFileExW(exe.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING);
    if (!MoveFileExW(tmp.c_str(), exe.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        MoveFileExW(old.c_str(), exe.c_str(), MOVEFILE_REPLACE_EXISTING);
        Msg(L"לא ניתן להחליף את קובץ התוכנה. סגור את Precis ונסה שוב.", MB_ICONERROR); return false;
    }
    DeleteFileW(old.c_str());
    g_installedExe = exe;

    // 2. shortcuts
    Status(L"יוצר קיצורי דרך...", 50);
    wstring lnk = L"Precis Driver Suite.lnk";
    MakeShortcut(Join(Known(FOLDERID_CommonPrograms), lnk), exe, g_dir);
    wstring deskLnk = Join(Known(FOLDERID_PublicDesktop), lnk);
    if (desktop) MakeShortcut(deskLnk, exe, g_dir); else DeleteFileW(deskLnk.c_str());

    // 3. Apps & features
    Status(L"רושם את התוכנה ב-Windows...", 65);
    HKEY k;
    if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, UNINSTALL_KEY, 0, NULL, 0, KEY_SET_VALUE, NULL, &k, NULL) == ERROR_SUCCESS) {
        SYSTEMTIME t; GetLocalTime(&t);
        wchar_t date[16]; wsprintfW(date, L"%04d%02d%02d", t.wYear, t.wMonth, t.wDay);
        SetStr(k, L"DisplayName", PRODUCT);
        SetStr(k, L"DisplayVersion", VERSION);
        SetStr(k, L"Publisher", L"Omer Soleimani");
        SetStr(k, L"DisplayIcon", exe + L",0");
        SetStr(k, L"InstallLocation", g_dir);
        SetStr(k, L"InstallDate", date);
        SetStr(k, L"UninstallString", L"\"" + exe + L"\" -uninstall");
        SetStr(k, L"QuietUninstallString", L"\"" + exe + L"\" -uninstall -silent");
        SetStr(k, L"HelpLink", L"https://paypal.me/Omerq1770");
        SetDw(k, L"NoModify", 1); SetDw(k, L"NoRepair", 1);
        SetDw(k, L"EstimatedSize", size / 1024 + 1);
        RegCloseKey(k);
    }

    // 4. start with Windows (done by Precis itself, so the app and the installer share one implementation)
    Status(startup ? L"מגדיר הפעלה עם Windows..." : L"מסיים...", 85);
    if (startup && RunWait(exe, L"-startup on", 60000) != 0) Msg(L"ההתקנה הושלמה, אבל לא ניתן היה להגדיר הפעלה עם Windows. אפשר להפעיל אותה מתוך Precis > הפעלה ותזמון.", MB_ICONWARNING);
    if (!startup && g_update) RunWait(exe, L"-startup off", 60000);

    Status(g_update ? L"העדכון הושלם." : L"ההתקנה הושלמה.", 100);
    return true;
}

static wstring PickFolder() {
    wstring res; IFileOpenDialog* d = NULL;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, IID_IFileOpenDialog, (void**)&d))) {
        DWORD o = 0; d->GetOptions(&o); d->SetOptions(o | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
        d->SetTitle(L"בחר תיקיית התקנה");
        if (SUCCEEDED(d->Show(g_wnd))) {
            IShellItem* it = NULL;
            if (SUCCEEDED(d->GetResult(&it))) { PWSTR p = NULL; if (SUCCEEDED(it->GetDisplayName(SIGDN_FILESYSPATH, &p))) { res = p; CoTaskMemFree(p); } it->Release(); }
        }
        d->Release();
    }
    return res;
}

static HWND Ctl(const wchar_t* cls, const wchar_t* t, DWORD style, HFONT f, DWORD ex = WS_EX_RTLREADING) {
    HWND h = CreateWindowExW(ex, cls, t, WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0, g_wnd, NULL, g_inst, NULL);
    SendMessageW(h, WM_SETFONT, (WPARAM)f, 0);
    return h;
}
static void Pos(HWND h, int x, int y, int w, int hh) { SetWindowPos(h, NULL, S(x), S(y), S(w), S(hh), SWP_NOZORDER); }
static void Layout() {
    Pos(hIntro, 28, 104, 504, 44);
    Pos(hPathLbl, 28, 156, 504, 20);
    Pos(hPath, 28, 178, 400, 26);
    Pos(hBrowse, 436, 177, 96, 28);
    Pos(hChkDesk, 28, 220, 504, 22);
    Pos(hChkStart, 28, 246, 504, 22);
    Pos(hChkRun, 28, 272, 504, 22);
    Pos(hProg, 28, 314, 504, 8);
    Pos(hStatusTxt, 28, 328, 504, 20);
    Pos(hFoot, 28, 378, 300, 18);
    Pos(hBtnOk, 336, 368, 96, 32);
    Pos(hBtnCancel, 436, 368, 96, 32);
}

static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
        RECT rc; GetClientRect(h, &rc);
        RECT hdr = { 0, 0, rc.right, S(84) };
        HBRUSH nb = CreateSolidBrush(RGB(0x0E, 0x1A, 0x2B)); FillRect(dc, &hdr, nb); DeleteObject(nb);
        RECT ac = { 0, S(84), rc.right, S(87) };
        HBRUSH tb = CreateSolidBrush(RGB(0x2F, 0xB5, 0xA3)); FillRect(dc, &ac, tb); DeleteObject(tb);
        DrawIconEx(dc, S(28), S(18), g_icon, S(48), S(48), 0, NULL, DI_NORMAL | 0x0010);
        SetBkMode(dc, TRANSPARENT);
        HGDIOBJ of = SelectObject(dc, fT); SetTextColor(dc, RGB(255, 255, 255));
        RECT t1 = { S(88), S(16), rc.right - S(20), S(48) };
        DrawTextW(dc, PRODUCT, -1, &t1, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(dc, fN); SetTextColor(dc, RGB(0x9F, 0xE0, 0xD6));
        wstring sub = wstring(g_update ? L"עדכון לגרסה " : L"התקנת גרסה ") + VERSION;
        RECT t2 = { S(88), S(50), rc.right - S(20), S(72) };
        DrawTextW(dc, sub.c_str(), -1, &t2, DT_LEFT | DT_SINGLELINE | DT_RTLREADING | DT_NOPREFIX);
        SelectObject(dc, of);
        EndPaint(h, &ps); return 0;
    }
    case WM_CTLCOLORSTATIC: case WM_CTLCOLORBTN: {
        HDC dc = (HDC)w; SetBkColor(dc, RGB(255, 255, 255));
        SetTextColor(dc, ((HWND)l == hFoot || (HWND)l == hStatusTxt) ? RGB(0x6B, 0x72, 0x80) : RGB(0x0E, 0x1A, 0x2B));
        return (LRESULT)GetStockObject(WHITE_BRUSH);
    }
    case WM_COMMAND: {
        HWND c = (HWND)l;
        if (c == hBrowse) {
            wstring p = PickFolder();
            if (!p.empty()) {
                if (_wcsicmp(p.substr(p.size() >= 19 ? p.size() - 19 : 0).c_str(), L"Precis Driver Suite") != 0) p = Join(p, L"Precis Driver Suite");
                g_dir = TrimSlash(p); SetWindowTextW(hPath, g_dir.c_str());
            }
        } else if (c == hBtnCancel) {
            DestroyWindow(h);
        } else if (c == hBtnOk) {
            if (g_done) {
                if (SendMessageW(hChkRun, BM_GETCHECK, 0, 0) == BST_CHECKED) ShellExecuteW(NULL, L"open", g_installedExe.c_str(), NULL, g_dir.c_str(), SW_SHOWNORMAL);
                DestroyWindow(h);
                return 0;
            }
            for (HWND x : { hBtnOk, hBtnCancel, hBrowse, hChkDesk, hChkStart, hChkRun }) EnableWindow(x, FALSE);
            bool ok = DoInstall(SendMessageW(hChkDesk, BM_GETCHECK, 0, 0) == BST_CHECKED, SendMessageW(hChkStart, BM_GETCHECK, 0, 0) == BST_CHECKED);
            if (ok) {
                g_done = true;
                SetWindowTextW(hBtnOk, L"סיום");
                EnableWindow(hBtnOk, TRUE); EnableWindow(hChkRun, TRUE);
                SetWindowTextW(hIntro, (wstring(g_update ? L"Precis עודכנה בהצלחה" : L"Precis הותקנה בהצלחה") + L" ונוספה לתפריט התחל.\nאפשר להסיר אותה בכל עת מ'הגדרות > אפליקציות'.").c_str());
            } else {
                for (HWND x : { hBtnOk, hBtnCancel, hBrowse, hChkDesk, hChkStart, hChkRun }) EnableWindow(x, TRUE);
                if (g_update) EnableWindow(hBrowse, FALSE);
                Status(L"ההתקנה לא הושלמה.", 0);
            }
        }
        return 0;
    }
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE, LPSTR, int show) {
    g_inst = inst;
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    int argc = 0; wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    bool startupArg = false;
    for (int i = 1; i < argc; i++) {
        wstring a = argv[i];
        if (_wcsicmp(a.c_str(), L"/S") == 0) g_silent = true;
        else if (_wcsicmp(a.c_str(), L"/STARTUP") == 0) startupArg = true;
        else if (_wcsnicmp(a.c_str(), L"/D=", 3) == 0) g_dir = TrimSlash(a.substr(3));
    }
    wstring existing = TrimSlash(RegStr(L"InstallLocation"));
    g_update = !existing.empty() && GetFileAttributesW(Join(existing, L"Precis.exe").c_str()) != INVALID_FILE_ATTRIBUTES;
    if (g_dir.empty()) g_dir = g_update ? existing : Join(Known(FOLDERID_ProgramFiles), L"Precis Driver Suite");

    if (g_silent) return DoInstall(true, startupArg) ? 0 : 1;

    INITCOMMONCONTROLSEX icc = { sizeof icc, ICC_STANDARD_CLASSES | ICC_PROGRESS_CLASS };
    InitCommonControlsEx(&icc);
    HDC sdc = GetDC(NULL); g_dpi = GetDeviceCaps(sdc, LOGPIXELSY); ReleaseDC(NULL, sdc);
    auto mk = [](int px, int wt) { return CreateFontW(-S(px), 0, 0, 0, wt, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI"); };
    fN = mk(13, FW_NORMAL); fB = mk(13, FW_SEMIBOLD); fT = mk(24, FW_SEMIBOLD); fS = mk(11, FW_NORMAL);
    g_icon = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, S(48), S(48), 0);

    WNDCLASSEXW wc; ZeroMemory(&wc, sizeof wc);
    wc.cbSize = sizeof wc; wc.lpfnWndProc = WndProc; wc.hInstance = inst; wc.lpszClassName = L"PrecisSetupWnd";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
    wc.hIcon = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, 32, 32, 0);
    wc.hIconSm = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, 16, 16, 0);
    RegisterClassExW(&wc);
    RECT r = { 0, 0, S(560), S(420) };
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRectEx(&r, style, FALSE, WS_EX_LAYOUTRTL);
    int ww = r.right - r.left, wh = r.bottom - r.top;
    g_wnd = CreateWindowExW(WS_EX_LAYOUTRTL, wc.lpszClassName, (wstring(g_update ? L"עדכון " : L"התקנת ") + PRODUCT).c_str(), style,
                            (GetSystemMetrics(SM_CXSCREEN) - ww) / 2, (GetSystemMetrics(SM_CYSCREEN) - wh) / 2, ww, wh, NULL, NULL, inst, NULL);

    hIntro = Ctl(L"STATIC", g_update ? L"נמצאה גרסה מותקנת של Precis. העדכון ישמור את ההגדרות, הגיבויים והתזמונים."
                                     : L"Precis מזהה את היצרן והדגם המדויקים של המחשב ומתקינה את הדרייברים המתאימים ממקורות רשמיים.", SS_LEFT, fN);
    hPathLbl = Ctl(L"STATIC", L"תיקיית ההתקנה:", SS_LEFT, fB);
    hPath = Ctl(L"EDIT", g_dir.c_str(), ES_AUTOHSCROLL | ES_READONLY, fN, WS_EX_CLIENTEDGE);
    hBrowse = Ctl(L"BUTTON", L"שנה...", BS_PUSHBUTTON, fN);
    hChkDesk = Ctl(L"BUTTON", L"צור קיצור דרך בשולחן העבודה", BS_AUTOCHECKBOX, fN);
    hChkStart = Ctl(L"BUTTON", L"הפעל את Precis בכל כניסה ל-Windows (ממוזער ליד השעון)", BS_AUTOCHECKBOX, fN);
    hChkRun = Ctl(L"BUTTON", L"פתח את Precis בסיום", BS_AUTOCHECKBOX, fN);
    hProg = Ctl(PROGRESS_CLASSW, L"", 0, fN, 0);
    hStatusTxt = Ctl(L"STATIC", L"", SS_LEFT, fS);
    hFoot = Ctl(L"STATIC", L"Omer Soleimani  ·  רישיון MIT", SS_LEFT, fS);
    hBtnOk = Ctl(L"BUTTON", g_update ? L"עדכן" : L"התקן", BS_DEFPUSHBUTTON, fB);
    hBtnCancel = Ctl(L"BUTTON", L"ביטול", BS_PUSHBUTTON, fN);
    SendMessageW(hProg, PBM_SETRANGE, 0, MAKELPARAM(0, 100));
    SendMessageW(hChkDesk, BM_SETCHECK, BST_CHECKED, 0);
    SendMessageW(hChkStart, BM_SETCHECK, BST_CHECKED, 0);
    SendMessageW(hChkRun, BM_SETCHECK, BST_CHECKED, 0);
    if (g_update) EnableWindow(hBrowse, FALSE);
    Layout();
    ShowWindow(g_wnd, show); UpdateWindow(g_wnd);
    SetFocus(hBtnOk);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) { if (!IsDialogMessageW(g_wnd, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); } }
    CoUninitialize();
    return 0;
}
