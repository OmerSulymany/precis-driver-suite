// =====================================================================
//  Part 2b: installation info, start with Windows, scheduled scans, uninstall
//  (Windows Task Scheduler tasks under the "Precis Driver Suite" folder)
// =====================================================================
static const wchar_t* UNINSTALL_KEY = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\PrecisDriverSuite";
static const wchar_t* TASK_DIR      = L"Precis Driver Suite";
static const wchar_t* TASK_STARTUP  = L"Startup";
static const wchar_t* TASK_SCAN     = L"Scheduled Scan";
static const wchar_t* DAY_HE[7]     = { L"ראשון", L"שני", L"שלישי", L"רביעי", L"חמישי", L"שישי", L"שבת" };
static const wchar_t* DAY_XML[7]    = { L"Sunday", L"Monday", L"Tuesday", L"Wednesday", L"Thursday", L"Friday", L"Saturday" };

static wstring g_installDir;
static bool    g_installed = false;

static wstring RegStr(HKEY root, const wchar_t* key, const wchar_t* name) {
    wchar_t buf[1024]; DWORD sz = sizeof buf;
    if (RegGetValueW(root, key, name, RRF_RT_REG_SZ, NULL, buf, &sz) == ERROR_SUCCESS) return buf;
    return L"";
}
static void DetectInstall() {
    g_installDir = TrimSlash(RegStr(HKEY_LOCAL_MACHINE, UNINSTALL_KEY, L"InstallLocation"));
    g_installed = !g_installDir.empty() && Lower(g_installDir) == Lower(TrimSlash(g_exeDir));
    // after an in-app update, keep "Apps & features" in sync
    if (g_installed && g_isAdmin && RegStr(HKEY_LOCAL_MACHINE, UNINSTALL_KEY, L"DisplayVersion") != APP_VERSION) {
        HKEY k;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, UNINSTALL_KEY, 0, KEY_SET_VALUE, &k) == ERROR_SUCCESS) {
            RegSetValueExW(k, L"DisplayVersion", 0, REG_SZ, (const BYTE*)APP_VERSION, (DWORD)((wcslen(APP_VERSION) + 1) * sizeof(wchar_t)));
            RegCloseKey(k);
        }
    }
}

// ---------- Task Scheduler (schtasks.exe with XML definitions) ----------
static wstring Schtasks() { return L"\"" + Join(SysDir(), L"schtasks.exe") + L"\""; }
static wstring TaskPath(const wchar_t* name) { return wstring(TASK_DIR) + L"\\" + name; }
static wstring XmlEsc(const wstring& s) {
    wstring o;
    for (wchar_t c : s) {
        switch (c) { case L'<': o += L"&lt;"; break; case L'>': o += L"&gt;"; break; case L'&': o += L"&amp;"; break; case L'"': o += L"&quot;"; break; default: o += c; }
    }
    return o;
}
static wstring CurrentUserSid() {
    wstring sid;
    HANDLE tok;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) {
        DWORD len = 0; GetTokenInformation(tok, TokenUser, NULL, 0, &len);
        vector<BYTE> buf(len ? len : 1);
        if (len && GetTokenInformation(tok, TokenUser, buf.data(), len, &len)) {
            LPWSTR s = NULL;
            if (ConvertSidToStringSidW(((TOKEN_USER*)buf.data())->User.Sid, &s)) { sid = s; LocalFree(s); }
        }
        CloseHandle(tok);
    }
    return sid;
}
static bool TaskExists(const wchar_t* name) {
    wstring out;
    return RunCapture(Schtasks() + L" /Query /TN \"" + TaskPath(name) + L"\"", out) == 0;
}
static bool DeleteTask(const wchar_t* name) {
    wstring out;
    return RunCapture(Schtasks() + L" /Delete /TN \"" + TaskPath(name) + L"\" /F", out) == 0;
}
static bool RegisterTaskXml(const wchar_t* name, const wstring& xml, wstring& err) {
    wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH, tmp);
    wstring file = Join(tmp, L"precis-task-" + Stamp(0) + L".xml");
    string bytes("\xFF\xFE", 2);
    bytes.append((const char*)xml.c_str(), xml.size() * sizeof(wchar_t));
    if (!WriteBytes(file, bytes)) { err = L"לא ניתן לכתוב קובץ זמני"; return false; }
    DWORD c = RunCapture(Schtasks() + L" /Create /TN \"" + TaskPath(name) + L"\" /XML \"" + file + L"\" /F", err);
    DeleteFileW(file.c_str());
    return c == 0;
}
static wstring TaskSettingsXml(const wchar_t* timeLimit, bool needNetwork) {
    return wstring(L"<Settings>"
        L"<MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy>"
        L"<DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>"
        L"<StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>"
        L"<StartWhenAvailable>true</StartWhenAvailable>") +
        (needNetwork ? L"<RunOnlyIfNetworkAvailable>true</RunOnlyIfNetworkAvailable>" : L"") +
        L"<ExecutionTimeLimit>" + timeLimit + L"</ExecutionTimeLimit>"
        L"<Priority>6</Priority><Enabled>true</Enabled></Settings>";
}

// Start with Windows: a logon task for the current user, run with highest privileges (no UAC prompt at sign-in)
static bool SetStartup(bool on, bool minimized, wstring& err) {
    if (!on) { DeleteTask(TASK_STARTUP); return true; }
    wstring sid = CurrentUserSid();
    if (sid.empty()) { err = L"לא ניתן לזהות את המשתמש הנוכחי"; return false; }
    wstring xml = L"<?xml version=\"1.0\" encoding=\"UTF-16\"?>"
        L"<Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">"
        L"<RegistrationInfo><Author>Precis Driver Suite</Author><Description>Starts Precis Driver Suite when you sign in to Windows.</Description></RegistrationInfo>"
        L"<Triggers><LogonTrigger><Enabled>true</Enabled><UserId>" + sid + L"</UserId><Delay>PT20S</Delay></LogonTrigger></Triggers>"
        L"<Principals><Principal id=\"Author\"><UserId>" + sid + L"</UserId><LogonType>InteractiveToken</LogonType><RunLevel>HighestAvailable</RunLevel></Principal></Principals>"
        + TaskSettingsXml(L"PT0S", false) +
        L"<Actions Context=\"Author\"><Exec><Command>" + XmlEsc(g_exePath) + L"</Command><Arguments>" + (minimized ? L"-tray" : L"") + L"</Arguments></Exec></Actions>"
        L"</Task>";
    return RegisterTaskXml(TASK_STARTUP, xml, err);
}

// Scheduled scan: runs as SYSTEM in the background (also when nobody is signed in);
// a missed run starts as soon as the computer is on.
struct Schedule { bool enabled = false, weekly = false, install = true; int day = 0, hour = 3, minute = 0; };
static Schedule g_sched;

static void LoadSchedule() {
    const wchar_t* f = g_settingsFile.c_str();
    g_sched.enabled = GetPrivateProfileIntW(L"Schedule", L"Enabled", 0, f) != 0;
    g_sched.weekly  = GetPrivateProfileIntW(L"Schedule", L"Weekly", 0, f) != 0;
    g_sched.install = GetPrivateProfileIntW(L"Schedule", L"Install", 1, f) != 0;
    g_sched.day     = std::max(0, std::min(6, (int)GetPrivateProfileIntW(L"Schedule", L"Day", 0, f)));
    g_sched.hour    = std::max(0, std::min(23, (int)GetPrivateProfileIntW(L"Schedule", L"Hour", 3, f)));
    g_sched.minute  = std::max(0, std::min(59, (int)GetPrivateProfileIntW(L"Schedule", L"Minute", 0, f)));
}
static void SaveSchedule() {
    const wchar_t* f = g_settingsFile.c_str();
    WritePrivateProfileStringW(L"Schedule", L"Enabled", g_sched.enabled ? L"1" : L"0", f);
    WritePrivateProfileStringW(L"Schedule", L"Weekly", g_sched.weekly ? L"1" : L"0", f);
    WritePrivateProfileStringW(L"Schedule", L"Install", g_sched.install ? L"1" : L"0", f);
    WritePrivateProfileStringW(L"Schedule", L"Day", F(L"%d", g_sched.day).c_str(), f);
    WritePrivateProfileStringW(L"Schedule", L"Hour", F(L"%d", g_sched.hour).c_str(), f);
    WritePrivateProfileStringW(L"Schedule", L"Minute", F(L"%d", g_sched.minute).c_str(), f);
}
static bool ApplySchedule(const Schedule& s, bool backup, bool restore, wstring& err) {
    if (!s.enabled) { DeleteTask(TASK_SCAN); return true; }
    SYSTEMTIME t; GetLocalTime(&t);
    wstring start = F(L"%04d-%02d-%02dT%02d:%02d:00", t.wYear, t.wMonth, t.wDay, s.hour, s.minute);
    wstring when = s.weekly
        ? L"<ScheduleByWeek><DaysOfWeek><" + wstring(DAY_XML[s.day]) + L" /></DaysOfWeek><WeeksInterval>1</WeeksInterval></ScheduleByWeek>"
        : L"<ScheduleByDay><DaysInterval>1</DaysInterval></ScheduleByDay>";
    wstring args = s.install ? L"-Auto" : L"-Scan";
    args += L" -Silent -Scheduled";
    if (s.install && !backup) args += L" -NoBackup";
    if (s.install && !restore) args += L" -NoRestorePoint";
    wstring xml = L"<?xml version=\"1.0\" encoding=\"UTF-16\"?>"
        L"<Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">"
        L"<RegistrationInfo><Author>Precis Driver Suite</Author><Description>Scheduled driver scan by Precis Driver Suite.</Description></RegistrationInfo>"
        L"<Triggers><CalendarTrigger><StartBoundary>" + start + L"</StartBoundary><Enabled>true</Enabled>" + when + L"</CalendarTrigger></Triggers>"
        L"<Principals><Principal id=\"Author\"><UserId>S-1-5-18</UserId><RunLevel>HighestAvailable</RunLevel></Principal></Principals>"
        + TaskSettingsXml(L"PT4H", true) +
        L"<Actions Context=\"Author\"><Exec><Command>" + XmlEsc(g_exePath) + L"</Command><Arguments>" + args + L"</Arguments></Exec></Actions>"
        L"</Task>";
    return RegisterTaskXml(TASK_SCAN, xml, err);
}
static bool RunScheduledNow(wstring& err) {
    return RunCapture(Schtasks() + L" /Run /TN \"" + TaskPath(TASK_SCAN) + L"\"", err) == 0;
}
static wstring NextRunText(const Schedule& s) {
    SYSTEMTIME t; GetLocalTime(&t);
    int nowMin = t.wHour * 60 + t.wMinute, at = s.hour * 60 + s.minute;
    int add = 0;
    if (s.weekly) { add = (s.day - t.wDayOfWeek + 7) % 7; if (add == 0 && at <= nowMin) add = 7; }
    else if (at <= nowMin) add = 1;
    FILETIME ft; SystemTimeToFileTime(&t, &ft);
    ULARGE_INTEGER u; u.LowPart = ft.dwLowDateTime; u.HighPart = ft.dwHighDateTime;
    u.QuadPart += (ULONGLONG)add * 864000000000ULL;
    ft.dwLowDateTime = u.LowPart; ft.dwHighDateTime = u.HighPart;
    SYSTEMTIME n; FileTimeToSystemTime(&ft, &n);
    wstring dayName = add == 0 ? L"היום" : add == 1 ? L"מחר" : L"יום " + wstring(DAY_HE[n.wDayOfWeek]);
    return F(L"%ls %02d/%02d בשעה %02d:%02d", dayName.c_str(), n.wDay, n.wMonth, s.hour, s.minute);
}

// summary of the last scheduled run (written by the background task, shown in the app)
static wstring LastRunFile() { return Join(g_dataRoot, L"last-scheduled-run.ini"); }
static void WriteLastRun(bool scanOk, int found, int installed, int failed, bool reboot, bool installMode) {
    wstring file = LastRunFile();
    WritePrivateProfileStringW(L"Run", L"Time", Stamp(2).c_str(), file.c_str());
    WritePrivateProfileStringW(L"Run", L"Stamp", Stamp(0).c_str(), file.c_str());
    WritePrivateProfileStringW(L"Run", L"ScanOk", scanOk ? L"1" : L"0", file.c_str());
    WritePrivateProfileStringW(L"Run", L"Found", F(L"%d", found).c_str(), file.c_str());
    WritePrivateProfileStringW(L"Run", L"Installed", F(L"%d", installed).c_str(), file.c_str());
    WritePrivateProfileStringW(L"Run", L"Failed", F(L"%d", failed).c_str(), file.c_str());
    WritePrivateProfileStringW(L"Run", L"Reboot", reboot ? L"1" : L"0", file.c_str());
    WritePrivateProfileStringW(L"Run", L"InstallMode", installMode ? L"1" : L"0", file.c_str());
}
static wstring LastRunText(wstring* stampOut = NULL) {
    wstring file = LastRunFile();
    if (!FileExists(file)) return L"";
    wchar_t time[64] = L"", st[64] = L"";
    GetPrivateProfileStringW(L"Run", L"Time", L"", time, 64, file.c_str());
    GetPrivateProfileStringW(L"Run", L"Stamp", L"", st, 64, file.c_str());
    if (stampOut) *stampOut = st;
    int ok = GetPrivateProfileIntW(L"Run", L"ScanOk", 0, file.c_str());
    int found = GetPrivateProfileIntW(L"Run", L"Found", 0, file.c_str());
    int inst = GetPrivateProfileIntW(L"Run", L"Installed", 0, file.c_str());
    int fail = GetPrivateProfileIntW(L"Run", L"Failed", 0, file.c_str());
    int reboot = GetPrivateProfileIntW(L"Run", L"Reboot", 0, file.c_str());
    int mode = GetPrivateProfileIntW(L"Run", L"InstallMode", 1, file.c_str());
    wstring t = L"סריקה מתוזמנת אחרונה: " + wstring(time) + L" · ";
    if (!ok) t += L"הסריקה נכשלה (פרטים ביומן)";
    else if (found == 0) t += L"כל הדרייברים היו מעודכנים";
    else if (!mode) t += F(L"נמצאו %d עדכונים (לא הותקנו - מצב סריקה בלבד)", found);
    else t += F(L"נמצאו %d, הותקנו %d", found, inst) + (fail ? F(L", %d נכשלו", fail) : L"");
    if (reboot) t += L" · נדרשת הפעלה מחדש";
    return t;
}

// ---------- shortcuts / uninstall ----------
static wstring KnownFolder(REFKNOWNFOLDERID id) {
    PWSTR p = NULL; wstring s;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, NULL, &p)) && p) { s = p; CoTaskMemFree(p); }
    return s;
}
static void SpawnHidden(const wstring& cmdline) {
    STARTUPINFOW si; ZeroMemory(&si, sizeof si); si.cb = sizeof si; si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi; ZeroMemory(&pi, sizeof pi);
    vector<wchar_t> cl(cmdline.begin(), cmdline.end()); cl.push_back(0);
    wstring sd = SysDir();
    if (CreateProcessW(NULL, cl.data(), NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, sd.c_str(), &si, &pi)) { CloseHandle(pi.hProcess); CloseHandle(pi.hThread); }
}
static int DoUninstall(bool silent) {
    const UINT rtl = MB_RTLREADING | MB_RIGHT;
    if (!silent && MessageBoxW(NULL, L"להסיר את Precis Driver Suite מהמחשב?\n\nההפעלה עם Windows והסריקה המתוזמנת יבוטלו.", APP_NAME, MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2 | rtl) != IDYES) return 1;
    // close a running copy
    HWND other = FindWindowW(L"PrecisDriverSuiteWnd", NULL);
    if (other) { PostMessageW(other, RegisterWindowMessageW(L"PrecisDriverSuite.Quit"), 0, 0); for (int i = 0; i < 30 && IsWindow(other); i++) Sleep(200); }
    DeleteTask(TASK_STARTUP);
    DeleteTask(TASK_SCAN);
    wstring lnk = L"Precis Driver Suite.lnk";
    DeleteFileW(Join(KnownFolder(FOLDERID_CommonPrograms), lnk).c_str());
    DeleteFileW(Join(KnownFolder(FOLDERID_PublicDesktop), lnk).c_str());
    wstring dir = TrimSlash(RegStr(HKEY_LOCAL_MACHINE, UNINSTALL_KEY, L"InstallLocation"));
    RegDeleteKeyW(HKEY_LOCAL_MACHINE, UNINSTALL_KEY);
    bool delData = !silent && MessageBoxW(NULL, (L"למחוק גם את הגיבויים, היומנים וההגדרות?\n" + g_dataRoot + L"\n\nמומלץ לשמור את הגיבויים אם התקנת דרייברים לאחרונה.").c_str(),
                                         APP_NAME, MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2 | rtl) == IDYES;
    wstring cmd = L"\"" + Join(SysDir(), L"cmd.exe") + L"\" /c ping 127.0.0.1 -n 4 >nul";
    if (!dir.empty() && Lower(dir) == Lower(TrimSlash(g_exeDir))) cmd += L" & rd /s /q \"" + dir + L"\"";
    else DeleteFileW(Join(dir, L"Precis.exe").c_str());
    if (delData) cmd += L" & rd /s /q \"" + g_dataRoot + L"\"";
    SpawnHidden(cmd);
    if (!silent) MessageBoxW(NULL, L"Precis Driver Suite הוסרה מהמחשב.", APP_NAME, MB_OK | MB_ICONINFORMATION | rtl);
    return 0;
}
