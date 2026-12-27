// =====================================================================
//  Part 4: startup, command-line mode, entry point
// =====================================================================
typedef LONG (WINAPI* GetCurrentPackageFullName_t)(UINT32*, PWSTR);

static void InitPaths(bool forcePortable) {
    wchar_t buf[MAX_PATH * 2];
    GetModuleFileNameW(NULL, buf, MAX_PATH * 2);
    g_exePath = buf;
    g_exeDir = g_exePath.substr(0, g_exePath.find_last_of(L'\\'));

    HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
    auto gp = (GetCurrentPackageFullName_t)GetProcAddress(k32, "GetCurrentPackageFullName");
    if (gp) { UINT32 len = 0; LONG rc = gp(&len, NULL); g_store = (rc != 15700 /* APPMODEL_ERROR_NO_PACKAGE */); }

    g_portable = !g_store && (forcePortable || FileExists(Join(g_exeDir, L"portable.flag")));
    if (g_portable) {
        g_dataRoot = Join(g_exeDir, L"PrecisData");
        g_reportRoot = Join(g_dataRoot, L"Reports");
    } else {
        wchar_t pd[MAX_PATH] = L"C:\\ProgramData";
        GetEnvironmentVariableW(L"ProgramData", pd, MAX_PATH);
        g_dataRoot = Join(pd, L"Precis");
        PWSTR docs = NULL;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, NULL, &docs)) && docs) { g_reportRoot = Join(docs, L"Precis Reports"); CoTaskMemFree(docs); }
        else g_reportRoot = Join(g_dataRoot, L"Reports");
    }
    g_backupRoot = Join(g_dataRoot, L"Backups");
    g_logRoot = Join(g_dataRoot, L"Logs");
    g_settingsFile = Join(g_dataRoot, L"settings.ini");
    EnsureDir(g_dataRoot); EnsureDir(g_backupRoot); EnsureDir(g_logRoot);
    g_logFile = Join(g_logRoot, L"precis-" + Stamp(3) + L".log");
    DeleteFileW((g_exePath + L".old").c_str());
}

static bool IsAdmin() {
    BOOL member = FALSE; PSID admins = NULL;
    SID_IDENTIFIER_AUTHORITY nt = SECURITY_NT_AUTHORITY;
    if (AllocateAndInitializeSid(&nt, 2, SECURITY_BUILTIN_DOMAIN_RID, DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0, &admins)) {
        CheckTokenMembership(NULL, admins, &member);
        FreeSid(admins);
    }
    return member != FALSE;
}

// ---------- command-line mode ----------
struct Cli {
    bool scan = false, install = false, report = false, health = false, noBackup = false, noRestore = false, portable = false, help = false;
    bool tray = false, uninstall = false, scheduled = false, startupSet = false, startupOn = false;
    wstring pack;
};
static Cli ParseArgs(int argc, wchar_t** argv) {
    Cli c;
    for (int i = 1; i < argc; i++) {
        wstring a = Lower(argv[i]);
        if (!a.empty() && (a[0] == L'/' || a[0] == L'-')) a = a.substr(a.size() > 1 && a[1] == L'-' ? 2 : 1);
        if (a == L"scan") c.scan = true;
        else if (a == L"install" || a == L"auto" || a == L"update") c.install = true;
        else if (a == L"report") c.report = true;
        else if (a == L"health") c.health = true;
        else if (a == L"silent") g_silent = true;
        else if (a == L"nobackup") c.noBackup = true;
        else if (a == L"norestorepoint") c.noRestore = true;
        else if (a == L"portable") c.portable = true;
        else if (a == L"tray") c.tray = true;
        else if (a == L"uninstall") c.uninstall = true;
        else if (a == L"scheduled") c.scheduled = true;
        else if (a == L"startup" && i + 1 < argc) { c.startupSet = true; c.startupOn = Lower(argv[++i]) == L"on"; }
        else if (a == L"exportpack" && i + 1 < argc) c.pack = argv[++i];
        else if (a == L"?" || a == L"h" || a == L"help") c.help = true;
    }
    return c;
}
static void OpenConsole() {
    if (!AttachConsole(ATTACH_PARENT_PROCESS)) { AllocConsole(); g_conAllocated = true; }
    g_con = CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    ConOut(L"\r\n");
}
static int RunCli(const Cli& c) {
    g_cli = true;
    if (!g_silent || c.help) OpenConsole();
    int code = 0;
    if (c.help) {
        ConOut(L"Precis Driver Suite " + wstring(APP_VERSION) + L"\r\n\r\n"
               L"  Precis.exe -Auto [-NoBackup] [-NoRestorePoint] [-Silent]   scan and install all driver updates\r\n"
               L"  Precis.exe -Scan [-Report]        identify the PC and list driver updates\r\n"
               L"  Precis.exe -Health                PC health check\r\n"
               L"  Precis.exe -ExportPack <folder>   export all drivers to a folder (and ZIP)\r\n"
               L"  Precis.exe -Startup on|off        start Precis when you sign in to Windows\r\n"
               L"  Precis.exe -Tray                  start minimized next to the clock\r\n"
               L"  Precis.exe -Portable              keep data next to the app\r\n"
               L"  Precis.exe -Uninstall [-Silent]   remove Precis from this PC\r\n\r\n"
               L"Exit codes: 0 ok, 1 admin rights required, 2 an install failed, 4 health problem, 3010 restart required\r\n");
    } else if (!g_isAdmin && (c.install || !c.pack.empty())) {
        ConOut(L"Administrator rights are required.\r\n");
        code = 1;
    } else {
        if (c.scheduled) Log(L"סריקה מתוזמנת התחילה");
        DoIdentity();
        int found = 0, installed = 0, failed = 0; bool scanOk = true;
        if (c.install) {
            g_installReq.backup = !c.noBackup; g_installReq.restore = !c.noRestore;
            scanOk = DoScanInstall();
            found = (int)g_updates.size();
            for (auto& kv : g_installRes) { if (kv.second.rfind(L"הותקן", 0) == 0) installed++; else failed++; }
            if (!g_silent) for (auto& u : g_updates) {
                auto it = g_installRes.find(u.id);
                ConOut(F(L"  %-60ls %ls\r\n", u.title.c_str(), it != g_installRes.end() ? it->second.c_str() : L"-"));
            }
            if (failed) code = 2;
            if (g_reboot) code = 3010;
        } else if (c.scan || c.report) {
            wstring err;
            scanOk = DoScan(err);
            found = (int)g_updates.size();
            if (scanOk && !g_silent)
                for (auto& u : g_updates) ConOut(F(L"  %-60ls %-14ls %ls  %.1f MB\r\n", u.title.c_str(), u.cls.c_str(), u.date.c_str(), u.sizeMB));
        }
        if (c.scheduled) {
            WriteLastRun(scanOk, found, installed, failed, g_reboot, c.install);
            Log(F(L"סריקה מתוזמנת הסתיימה: נמצאו %d, הותקנו %d, נכשלו %d", found, installed, failed));
        }
        if (c.health || c.report) {
            DoHealth();
            if (c.health && !g_silent)
                for (auto& h : g_health) ConOut(F(L"  [%ls] %ls: %ls  (%ls)\r\n", h.cat.c_str(), h.item.c_str(), h.value.c_str(), LevelText(h.level).c_str()));
            if (c.health && code == 0) for (auto& h : g_health) if (h.level == 3) code = 4;
        }
        if (!c.pack.empty()) {
            g_packReq.folder = c.pack; g_packReq.zip = true;
            DoPack();
            if (!g_silent) ConOut(L"Driver pack: " + g_packRes.path + L"\r\n");
        }
        if (c.report) { wstring p = ExportReport(); if (!g_silent) ConOut(L"Report: " + p + L"\r\n"); }
    }
    if (g_conAllocated && !g_silent) {
        ConOut(L"\r\nPress Enter to close...");
        wchar_t b[4]; DWORD r; HANDLE in = CreateFileW(L"CONIN$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        if (in != INVALID_HANDLE_VALUE) { ReadConsoleW(in, b, 1, &r, NULL); CloseHandle(in); }
    }
    return code;
}

// ---------- entry point ----------
int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int nShow) {
    g_hInst = hInst;
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    CoInitializeSecurity(NULL, -1, NULL, NULL, RPC_C_AUTHN_LEVEL_DEFAULT, RPC_C_IMP_LEVEL_IMPERSONATE, NULL, EOAC_NONE, NULL);

    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    Cli cli = ParseArgs(argc, argv);
    InitPaths(cli.portable);
    g_isAdmin = IsAdmin();
    LoadSettings();
    DetectInstall();

    if (cli.uninstall) { int rc = DoUninstall(g_silent); CoUninitialize(); return rc; }
    if (cli.startupSet) {   // used by the installer
        wstring err;
        bool ok = SetStartup(cli.startupOn, g_set.startMin, err);
        CoUninitialize();
        return ok ? 0 : 1;
    }
    if (cli.scan || cli.install || cli.report || cli.health || !cli.pack.empty() || cli.help) {
        int code = RunCli(cli);
        CoUninitialize();
        return code;
    }

    g_msgShow = RegisterWindowMessageW(L"PrecisDriverSuite.Show");
    g_msgQuit = RegisterWindowMessageW(L"PrecisDriverSuite.Quit");
    g_mutex = CreateMutexW(NULL, TRUE, L"Local\\PrecisDriverSuite.Instance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND other = FindWindowW(L"PrecisDriverSuiteWnd", NULL);
        if (other && !cli.tray) { AllowSetForegroundWindow(ASFW_ANY); PostMessageW(other, g_msgShow, 0, 0); }
        return 0;
    }
    g_trayMode = cli.tray;

    INITCOMMONCONTROLSEX icc = { sizeof icc, ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);
    HDC sdc = GetDC(NULL); g_dpi = GetDeviceCaps(sdc, LOGPIXELSY); ReleaseDC(NULL, sdc);
    MakeFonts();
    P = g_set.dark ? PAL_DARK : PAL_LIGHT; g_dark = g_set.dark;
    MakeBrushes();
    g_icoLogo = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(1), IMAGE_ICON, S(40), S(40), 0);
    g_icoSmall = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);

    WNDCLASSEXW wc; ZeroMemory(&wc, sizeof wc);
    wc.cbSize = sizeof wc; wc.lpfnWndProc = WndProc; wc.hInstance = hInst; wc.lpszClassName = L"PrecisDriverSuiteWnd";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0);
    wc.hIconSm = g_icoSmall;
    RegisterClassExW(&wc);

    RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int ww = std::min(S(1180), (int)(wa.right - wa.left)), wh = std::min(S(780), (int)(wa.bottom - wa.top));
    g_hwnd = CreateWindowExW(WS_EX_LAYOUTRTL | WS_EX_APPWINDOW, wc.lpszClassName, L"Precis Driver Suite", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                             wa.left + (wa.right - wa.left - ww) / 2, wa.top + (wa.bottom - wa.top - wh) / 2, ww, wh, NULL, NULL, hInst, NULL);
    if (!g_hwnd) { MessageBoxW(NULL, L"Could not create the main window.", APP_NAME, MB_ICONERROR); return 1; }

    BuildUi();
    Log(F(L"%ls %ls הופעלה%ls%ls%ls", APP_NAME, APP_VERSION, g_portable ? L" (מצב נייד)" : L"", g_store ? L" (Microsoft Store)" : L"",
          g_trayMode ? L" (בכניסה ל-Windows)" : L""));
    if (!g_isAdmin) Log(L"התוכנה פועלת ללא הרשאות מנהל - התקנה, גיבוי ושחזור לא יהיו זמינים");
    Layout();
    ShowPage(PG_DASH);
    if (g_trayMode) {
        TrayAdd();
        if (!g_trayIcon) ShowWindow(g_hwnd, SW_SHOWMINNOACTIVE);   // no notification area: fall back to the taskbar
        CheckScheduledResult(true);
    } else {
        ShowWindow(g_hwnd, nShow);
        UpdateWindow(g_hwnd);
        CheckScheduledResult(false);
    }
    StartWork(K_IDENTITY, [] { DoIdentity(); });

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (!IsDialogMessageW(g_hwnd ? g_hwnd : msg.hwnd, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    }
    if (g_mutex) CloseHandle(g_mutex);
    ExitProcess(0);
}
