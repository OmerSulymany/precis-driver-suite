// =====================================================================
//  Part 2: health check, driver packs, reports, vendor tools, app updates
// =====================================================================

// ---------- PC health ----------
static void DoHealth() {
    vector<HealthRow> items;
    auto H = [&](const wstring& c, const wstring& i, const wstring& v, int l) { items.push_back({ c, i, v, l }); };
    Log(L"מתחיל בדיקת בריאות המחשב");

    SetStatus(L"בודק סוללה...", 10);
    auto bat = Wmi(L"ROOT\\CIMV2", L"SELECT EstimatedChargeRemaining FROM Win32_Battery", { L"EstimatedChargeRemaining" });
    if (bat.empty()) {
        H(L"סוללה", L"סוללה", L"לא נמצאה (מחשב שולחני או סוללה מנותקת)", 0);
    } else {
        H(L"סוללה", L"טעינה נוכחית", Val(bat[0], L"EstimatedChargeRemaining") + L"%", 0);
        double design = _wtof(Val(Wmi1(L"ROOT\\WMI", L"SELECT DesignedCapacity FROM BatteryStaticData", { L"DesignedCapacity" }), L"DesignedCapacity").c_str());
        double full   = _wtof(Val(Wmi1(L"ROOT\\WMI", L"SELECT FullChargedCapacity FROM BatteryFullChargedCapacity", { L"FullChargedCapacity" }), L"FullChargedCapacity").c_str());
        if (design > 0 && full > 0) {
            int pct = (int)(100.0 * full / design + 0.5);
            H(L"סוללה", L"קיבולת לעומת הקיבולת המקורית", F(L"%d%%  (%.0f מתוך %.0f mWh)", pct, full, design), pct >= 80 ? 1 : pct >= 60 ? 2 : 3);
        } else {
            H(L"סוללה", L"קיבולת", L"לא זמין. אפשר להפיק דוח סוללה מלא.", 0);
        }
        wstring cyc = Val(Wmi1(L"ROOT\\WMI", L"SELECT CycleCount FROM BatteryCycleCount", { L"CycleCount" }), L"CycleCount");
        if (_wtoi(cyc.c_str()) > 0) H(L"סוללה", L"מחזורי טעינה", cyc, 0);
    }

    SetStatus(L"בודק דיסקים...", 30);
    const wchar_t* SNS = L"ROOT\\Microsoft\\Windows\\Storage";
    auto disks = Wmi(SNS, L"SELECT * FROM MSFT_PhysicalDisk", { L"DeviceId", L"FriendlyName", L"Size", L"MediaType", L"HealthStatus" });
    auto rel   = Wmi(SNS, L"SELECT * FROM MSFT_StorageReliabilityCounter", { L"DeviceId", L"Wear", L"Temperature", L"PowerOnHours", L"ReadErrorsUncorrected" });
    for (size_t i = 0; i < disks.size(); i++) {
        auto& d = disks[i];
        int mt = _wtoi(Val(d, L"MediaType").c_str());
        const wchar_t* media = mt == 3 ? L"HDD" : mt == 4 ? L"SSD" : mt == 5 ? L"SCM" : L"Unspecified";
        double gb = _wtof(Val(d, L"Size").c_str()) / 1e9;
        wstring fn = Val(d, L"FriendlyName");
        int hs = _wtoi(Val(d, L"HealthStatus").c_str());
        wstring txt = hs == 0 ? L"תקין" : hs == 1 ? L"אזהרה - מומלץ לגבות" : hs == 2 ? L"לא תקין - מומלץ לגבות ולהחליף" : L"לא ידוע";
        H(L"דיסק", F(L"%ls (%.0f GB, %ls)", fn.c_str(), gb, media), txt, hs == 0 ? 1 : hs == 1 ? 2 : hs == 2 ? 3 : 0);
        const Row* rc = NULL;
        for (auto& r : rel) if (Val(r, L"DeviceId") == Val(d, L"DeviceId")) { rc = &r; break; }
        if (rc) {
            wstring wear = Val(*rc, L"Wear");
            if (!wear.empty()) { int w = _wtoi(wear.c_str()); H(L"דיסק", fn + L": שחיקה", F(L"%d%%", w), w < 70 ? 1 : w < 90 ? 2 : 3); }
            int t = _wtoi(Val(*rc, L"Temperature").c_str());
            if (t > 0) H(L"דיסק", fn + L": טמפרטורה", F(L"%d°C", t), t < 60 ? 1 : t < 70 ? 2 : 3);
            long long poh = _wtoi64(Val(*rc, L"PowerOnHours").c_str());
            if (poh > 0) H(L"דיסק", fn + L": שעות פעולה", F(L"%lld", poh), 0);
            long long re = _wtoi64(Val(*rc, L"ReadErrorsUncorrected").c_str());
            if (re > 0) H(L"דיסק", fn + L": שגיאות קריאה שלא תוקנו", F(L"%lld", re), 3);
        }
    }
    if (disks.empty()) H(L"דיסק", L"דיסקים", L"לא ניתן לקרוא את מצב הדיסקים", 0);
    wchar_t sysdrv[8] = L"C:\\"; GetEnvironmentVariableW(L"SystemDrive", sysdrv, 4); lstrcatW(sysdrv, L"\\");
    ULARGE_INTEGER freeB, totalB, tf;
    if (GetDiskFreeSpaceExW(sysdrv, &freeB, &totalB, &tf) && totalB.QuadPart) {
        int pf = (int)(100.0 * freeB.QuadPart / totalB.QuadPart + 0.5);
        H(L"דיסק", F(L"מקום פנוי בכונן %ls", sysdrv), F(L"%.1f GB (%d%%)", freeB.QuadPart / 1073741824.0, pf), pf >= 20 ? 1 : pf >= 10 ? 2 : 3);
    }

    SetStatus(L"בודק BIOS ואבטחה...", 55);
    Row bios = Wmi1(L"ROOT\\CIMV2", L"SELECT SMBIOSBIOSVersion,ReleaseDate FROM Win32_BIOS", { L"SMBIOSBIOSVersion", L"ReleaseDate" });
    SYSTEMTIME bst;
    if (CimDate(Val(bios, L"ReleaseDate"), bst)) {
        double age = DaysSince(bst) / 365.25;
        wstring v = F(L"%ls  (%02d/%02d/%04d, לפני %.1f שנים)", Val(bios, L"SMBIOSBIOSVersion").c_str(), bst.wDay, bst.wMonth, bst.wYear, age);
        if (age >= 3) v += L" - מומלץ לבדוק עדכון בכלי היצרן";
        H(L"BIOS", L"גרסה ותאריך", v, age < 3 ? 1 : 2);
    }
    FIRMWARE_TYPE ft = FirmwareTypeUnknown;
    GetFirmwareType(&ft);
    if (ft == FirmwareTypeBios) {
        H(L"אבטחה", L"Secure Boot", L"לא נתמך (מצב BIOS Legacy)", 2);
    } else {
        DWORD val = 0, sz = sizeof val;
        LSTATUS r = RegGetValueW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\SecureBoot\\State", L"UEFISecureBootEnabled", RRF_RT_REG_DWORD, NULL, &val, &sz);
        if (r == ERROR_SUCCESS) H(L"אבטחה", L"Secure Boot", val ? L"פעיל" : L"כבוי", val ? 1 : 2);
        else H(L"אבטחה", L"Secure Boot", L"לא ידוע", 0);
    }
    auto tpm = Wmi(L"ROOT\\CIMV2\\Security\\MicrosoftTpm", L"SELECT * FROM Win32_Tpm", { L"SpecVersion", L"IsEnabled_InitialValue" });
    if (!tpm.empty()) {
        wstring ver = Trim(Val(tpm[0], L"SpecVersion"));
        size_t c = ver.find(L','); if (c != wstring::npos) ver = Trim(ver.substr(0, c));
        bool en = Val(tpm[0], L"IsEnabled_InitialValue") == L"True";
        H(L"אבטחה", L"TPM", F(L"גרסה %ls, %ls", ver.c_str(), en ? L"פעיל" : L"כבוי"), (en && !ver.empty() && ver[0] == L'2') ? 1 : 2);
    } else {
        H(L"אבטחה", L"TPM", L"לא נמצא או כבוי", 2);
    }
    wstring drv2 = wstring(sysdrv).substr(0, 2);
    auto bl = Wmi(L"ROOT\\CIMV2\\Security\\MicrosoftVolumeEncryption", (L"SELECT ProtectionStatus FROM Win32_EncryptableVolume WHERE DriveLetter='" + drv2 + L"'").c_str(), { L"ProtectionStatus" });
    if (!bl.empty()) {
        if (Val(bl[0], L"ProtectionStatus") == L"1") H(L"אבטחה", L"BitLocker (" + drv2 + L")", L"פעיל. לפני עדכון BIOS יש להשעות אותו, ומומלץ לוודא שמפתח השחזור שמור.", 1);
        else H(L"אבטחה", L"BitLocker (" + drv2 + L")", L"לא פעיל", 0);
    } else {
        H(L"אבטחה", L"BitLocker", L"לא זמין במהדורה זו של Windows", 0);
    }

    SetStatus(L"בודק מצב מערכת...", 80);
    ULONGLONG up = GetTickCount64() / 1000;
    int days = (int)(up / 86400), hours = (int)((up % 86400) / 3600);
    H(L"מערכת", L"זמן מאז הפעלה מחדש", F(L"%d ימים, %d שעות", days, hours), days < 14 ? 1 : 2);
    HKEY k; bool pending = false;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Component Based Servicing\\RebootPending", 0, KEY_READ, &k) == ERROR_SUCCESS) { pending = true; RegCloseKey(k); }
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\WindowsUpdate\\Auto Update\\RebootRequired", 0, KEY_READ, &k) == ERROR_SUCCESS) { pending = true; RegCloseKey(k); }
    H(L"מערכת", L"הפעלה מחדש ממתינה", pending ? L"כן - מומלץ להפעיל מחדש לפני התקנת דרייברים" : L"לא", pending ? 2 : 1);
    MEMORYSTATUSEX ms; ms.dwLength = sizeof ms;
    if (GlobalMemoryStatusEx(&ms)) H(L"מערכת", L"זיכרון", F(L"%.1f GB, פנוי %.1f GB", ms.ullTotalPhys / 1073741824.0, ms.ullAvailPhys / 1073741824.0), 0);
    int probs = (int)Wmi(L"ROOT\\CIMV2", L"SELECT Name FROM Win32_PnPEntity WHERE ConfigManagerErrorCode <> 0", { L"Name" }).size();
    H(L"מערכת", L"התקנים עם בעיה", F(L"%d", probs), probs == 0 ? 1 : 3);

    int bad = 0, warn = 0;
    for (auto& h : items) { if (h.level == 3) bad++; if (h.level == 2) warn++; }
    { Guard g(g_lock); g_health.swap(items); }
    wstring s = F(L"בדיקת הבריאות הסתיימה: %d בעיות, %d אזהרות", bad, warn);
    Log(s); SetStatus(s, 100);
}

static wstring g_batteryReport;
static void DoBatteryReport() {
    SetStatus(L"מפיק דוח סוללה...", 30);
    EnsureDir(g_reportRoot);
    wstring p = Join(g_reportRoot, L"battery-report-" + Stamp(0) + L".html"), out;
    RunCapture(L"\"" + Join(SysDir(), L"powercfg.exe") + L"\" /batteryreport /output \"" + p + L"\"", out);
    { Guard g(g_lock); g_batteryReport = FileExists(p) ? p : L""; }
    SetStatus(FileExists(p) ? L"דוח הסוללה נשמר: " + p : L"יצירת דוח הסוללה נכשלה", 100);
}

// ---------- driver pack ----------
struct PackReq { wstring folder; bool zip = true; };
struct PackRes { wstring path, zip; int count = 0; bool ok = false; };
static PackReq g_packReq; static PackRes g_packRes;

static void DoPack() {
    PackReq req; Identity id; { Guard g(g_lock); req = g_packReq; id = g_id; }
    PackRes res;
    wstring safe;
    for (wchar_t c : id.vendor + L" " + id.model) {
        if (wcschr(L"\\/:*?\"<>|()", c)) continue;
        safe += (c == L' ') ? L'_' : c;
    }
    while (!safe.empty() && safe.back() == L'_') safe.pop_back();
    if (safe.empty()) { wchar_t n[64]; DWORD l = 64; GetComputerNameW(n, &l); safe = n; }
    wstring root = Join(req.folder, L"Precis-DriverPack-" + safe + L"-" + Stamp(0).substr(0, 13));
    wstring drv = Join(root, L"Drivers");
    SetStatus(L"מייצא את כל הדרייברים של המחשב...", 15);
    Log(L"מייצא חבילת דרייברים אל " + root);
    wstring out;
    DWORD c = ExportDrivers(drv, out);
    if (c != 0) Log(F(L"אזהרה מ-pnputil (קוד %lu): ", c) + out);
    res.count = CountFiles(drv, L".inf");

    SetStatus(L"כותב קובצי עזר...", 70);
    wstring manifest = F(L"{\r\n  \"Tool\": \"%ls %ls\",\r\n  \"Created\": \"%ls\",\r\n  \"Vendor\": \"%ls\",\r\n  \"Model\": \"%ls\",\r\n  \"ModelKeyName\": \"%ls\",\r\n  \"ModelKey\": \"%ls\",\r\n  \"OS\": \"%ls\",\r\n  \"InfCount\": %d\r\n}\r\n",
        APP_NAME, APP_VERSION, Stamp(4).c_str(), JsonEsc(id.vendor).c_str(), JsonEsc(id.model).c_str(), JsonEsc(id.keyName).c_str(), JsonEsc(id.key).c_str(), JsonEsc(id.os).c_str(), res.count);
    WriteUtf8(Join(root, L"manifest.json"), manifest, false);
    string cmd =
        "@echo off\r\n"
        "net session >nul 2>&1\r\n"
        "if errorlevel 1 (\r\n"
        "  echo Please right-click this file and choose \"Run as administrator\".\r\n"
        "  pause\r\n"
        "  exit /b 1\r\n"
        ")\r\n"
        "echo Installing drivers from \"%~dp0Drivers\" ...\r\n"
        "pnputil /add-driver \"%~dp0Drivers\\*.inf\" /subdirs /install\r\n"
        "echo.\r\n"
        "echo Done. A restart may be required.\r\n"
        "pause\r\n";
    WriteBytes(Join(root, L"Install-Drivers.cmd"), cmd);
    wstring readme = L"Precis Driver Pack\r\nמחשב: " + id.vendor + L" " + id.model + L"\r\nנוצר: " + Stamp(2) + F(L"  ·  %d קובצי INF\r\n\r\n", res.count) +
                     L"התקנה אחרי פירמוט:\r\n1. קליק ימני על Install-Drivers.cmd ואז Run as administrator\r\n   או: Precis > חבילת דרייברים > בחר חבילה והתקן\r\n2. הפעלה מחדש של המחשב\r\n";
    WriteUtf8(Join(root, L"README.txt"), readme, true);

    if (req.zip) {
        SetStatus(L"דוחס לקובץ ZIP...", 80);
        wstring tar = Join(SysDir(), L"tar.exe");
        wstring zip = root + L".zip";
        if (FileExists(tar)) {
            size_t sl = root.find_last_of(L'\\');
            wstring parent = root.substr(0, sl), name = root.substr(sl + 1);
            DWORD zc = RunCapture(L"\"" + tar + L"\" -a -c -f \"" + zip + L"\" -C \"" + parent + L"\" \"" + name + L"\"", out);
            if (zc == 0 && FileExists(zip)) res.zip = zip; else Log(L"יצירת קובץ ZIP נכשלה: " + out);
        } else Log(L"יצירת ZIP דורשת Windows 10 גרסה 1803 ומעלה (tar.exe)");
    }
    res.path = root; res.ok = res.count > 0;
    { Guard g(g_lock); g_packRes = res; }
    Log(F(L"חבילה מוכנה: %ls (%d קובצי INF)", root.c_str(), res.count));
    SetStatus(F(L"חבילת הדרייברים מוכנה (%d קובצי INF)", res.count), 100);
}

static void DoAddDrivers(const wstring& dir) {
    SetStatus(L"מתקין דרייברים...", 30);
    wstring out;
    DWORD c = AddDrivers(dir, out);
    Log(F(L"התקנת דרייברים מ-%ls (קוד %lu):\r\n", dir.c_str(), c) + out);
    SetStatus(L"הפעולה הסתיימה. מומלץ להפעיל מחדש.", 100);
}

// ---------- report ----------
static wstring LevelText(int l) { return l == 1 ? L"תקין" : l == 2 ? L"אזהרה" : l == 3 ? L"בעיה" : L"מידע"; }
static wstring ExportReport() {
    Identity id; vector<DevRow> devs; vector<UpdItem> ups; vector<HealthRow> hs;
    { Guard g(g_lock); id = g_id; devs = g_problems; devs.insert(devs.end(), g_drivers.begin(), g_drivers.end()); ups = g_updates; hs = g_health; }
    EnsureDir(g_reportRoot);
    wstring st = Stamp(0);
    wstring html = Join(g_reportRoot, L"Precis-" + st + L".html"), json = Join(g_reportRoot, L"Precis-" + st + L".json");
    wchar_t comp[64]; DWORD cl = 64; GetComputerNameW(comp, &cl);
    std::vector<std::pair<wstring, wstring>> idf = {
        { L"Vendor", id.vendor }, { L"Model", id.model }, { L"ModelKeyName", id.keyName }, { L"ModelKey", id.key }, { L"Family", id.family },
        { L"Serial", id.serial }, { L"UUID", id.uuid }, { L"Board", id.board }, { L"BIOS", id.bios }, { L"OS", id.os }, { L"CPU", id.cpu },
        { L"RAM (GB)", F(L"%.1f", id.ramGB) }, { L"Confidence", F(L"%d%%", id.confidence) } };

    wstring j = L"{\r\n  \"Generated\": \"" + Stamp(4) + L"\",\r\n  \"Tool\": \"" + wstring(APP_NAME) + L" " + APP_VERSION + L"\",\r\n  \"Computer\": \"" + JsonEsc(comp) + L"\",\r\n  \"Identity\": {";
    for (size_t i = 0; i < idf.size(); i++) j += (i ? L"," : L"") + wstring(L"\r\n    \"") + JsonEsc(idf[i].first) + L"\": \"" + JsonEsc(idf[i].second) + L"\"";
    j += L"\r\n  },\r\n  \"Health\": [";
    for (size_t i = 0; i < hs.size(); i++) j += (i ? L"," : L"") + wstring(L"\r\n    {\"Category\": \"") + JsonEsc(hs[i].cat) + L"\", \"Item\": \"" + JsonEsc(hs[i].item) + L"\", \"Value\": \"" + JsonEsc(hs[i].value) + L"\", \"Level\": \"" + LevelText(hs[i].level) + L"\"}";
    j += L"\r\n  ],\r\n  \"AvailableUpdates\": [";
    for (size_t i = 0; i < ups.size(); i++) j += (i ? L"," : L"") + wstring(L"\r\n    {\"Title\": \"") + JsonEsc(ups[i].title) + L"\", \"Class\": \"" + JsonEsc(ups[i].cls) + L"\", \"Date\": \"" + ups[i].date + L"\", \"Status\": \"" + JsonEsc(ups[i].status) + L"\"}";
    j += L"\r\n  ],\r\n  \"Drivers\": [";
    for (size_t i = 0; i < devs.size(); i++) j += (i ? L"," : L"") + wstring(L"\r\n    {\"Name\": \"") + JsonEsc(devs[i].name) + L"\", \"Class\": \"" + JsonEsc(devs[i].cls) + L"\", \"Provider\": \"" + JsonEsc(devs[i].provider) + L"\", \"Version\": \"" + JsonEsc(devs[i].version) + L"\", \"Date\": \"" + devs[i].date + L"\", \"HardwareId\": \"" + JsonEsc(devs[i].hwid) + L"\", \"Problem\": \"" + JsonEsc(devs[i].problem) + L"\"}";
    j += L"\r\n  ]\r\n}\r\n";
    WriteUtf8(json, j, false);

    wstring h = L"<!DOCTYPE html><html dir=\"rtl\" lang=\"he\"><head><meta charset=\"utf-8\"><title>Precis Report</title><style>"
                L"body{font-family:Segoe UI,Arial;margin:32px;color:#0E1A2B;background:#F4F6F8}h1{margin:0}h2{margin-top:28px;color:#2FB5A3}"
                L"table{border-collapse:collapse;width:100%;background:#fff;font-size:13px}th,td{border:1px solid #D5DBE1;padding:6px 10px;text-align:right}"
                L"th{background:#0E1A2B;color:#fff}.ok{color:#16A34A}.warn{color:#D97706}.bad{color:#DC2626}</style></head><body>";
    h += L"<h1>Precis Driver Suite - דוח מחשב</h1><p>" + HtmlEnc(comp) + L" · " + Stamp(2) + L"</p><h2>זיהוי</h2><table>";
    for (auto& f : idf) h += L"<tr><th>" + HtmlEnc(f.first) + L"</th><td>" + HtmlEnc(f.second) + L"</td></tr>";
    h += L"</table>";
    if (!hs.empty()) {
        h += L"<h2>בריאות המחשב</h2><table><tr><th>תחום</th><th>בדיקה</th><th>תוצאה</th><th>מצב</th></tr>";
        for (auto& x : hs) h += L"<tr><td>" + HtmlEnc(x.cat) + L"</td><td>" + HtmlEnc(x.item) + L"</td><td>" + HtmlEnc(x.value) + L"</td><td class=\"" + (x.level == 1 ? L"ok" : x.level == 2 ? L"warn" : x.level == 3 ? L"bad" : L"") + L"\">" + LevelText(x.level) + L"</td></tr>";
        h += L"</table>";
    }
    h += L"<h2>עדכונים</h2><table><tr><th>עדכון</th><th>סוג</th><th>תאריך</th><th>MB</th><th>סטטוס</th></tr>";
    for (auto& u : ups) h += L"<tr><td>" + HtmlEnc(u.title) + L"</td><td>" + HtmlEnc(u.cls) + L"</td><td>" + u.date + F(L"</td><td>%.1f</td><td>", u.sizeMB) + HtmlEnc(u.status) + L"</td></tr>";
    h += L"</table><h2>דרייברים מותקנים</h2><table><tr><th>התקן</th><th>סוג</th><th>ספק</th><th>גרסה</th><th>תאריך</th><th>בעיה</th></tr>";
    for (auto& d : devs) h += L"<tr><td>" + HtmlEnc(d.name) + L"</td><td>" + HtmlEnc(d.cls) + L"</td><td>" + HtmlEnc(d.provider) + L"</td><td>" + HtmlEnc(d.version) + L"</td><td>" + d.date + L"</td><td>" + HtmlEnc(d.problem) + L"</td></tr>";
    h += L"</table></body></html>";
    WriteUtf8(html, h, true);
    return html;
}

// ---------- vendor tools ----------
static wstring VendorTool(const Identity& id) {
    wchar_t pf[MAX_PATH] = L"", pf86[MAX_PATH] = L"";
    GetEnvironmentVariableW(L"ProgramFiles", pf, MAX_PATH); GetEnvironmentVariableW(L"ProgramFiles(x86)", pf86, MAX_PATH);
    vector<wstring> c;
    if (id.vendor == L"Dell")   c = { Join(pf, L"Dell\\CommandUpdate\\DellCommandUpdate.exe"), Join(pf86, L"Dell\\CommandUpdate\\DellCommandUpdate.exe") };
    if (id.vendor == L"Lenovo") c = { Join(pf86, L"Lenovo\\System Update\\tvsu.exe"), Join(pf, L"Lenovo\\System Update\\tvsu.exe") };
    if (id.vendor == L"HP")     c = { L"C:\\SWSetup\\HPImageAssistant\\HPImageAssistant.exe", Join(pf, L"HP\\HPIA\\HPImageAssistant.exe"), Join(pf86, L"HP\\HP Support Framework\\HPSF.exe") };
    for (auto& p : c) if (FileExists(p)) return p;
    return L"";
}
static wstring VendorUrl(const Identity& id) {
    if (id.vendor == L"Dell")      return ValidVal(id.serial) ? L"https://www.dell.com/support/home/product-support/servicetag/" + id.serial + L"/drivers" : L"https://www.dell.com/support/home/drivers";
    if (id.vendor == L"HP")        return L"https://support.hp.com/drivers";
    if (id.vendor == L"Lenovo")    return L"https://pcsupport.lenovo.com/";
    if (id.vendor == L"Microsoft") return L"https://support.microsoft.com/surface";
    if (id.vendor == L"ASUS")      return L"https://www.asus.com/support/download-center/";
    if (id.vendor == L"Acer")      return L"https://www.acer.com/support";
    if (id.vendor == L"MSI")       return L"https://www.msi.com/support/download";
    return L"";
}

// ---------- in-app updates (GitHub Releases) ----------
static wstring g_updateRepo = DEFAULT_REPO;
static bool UpdateConfigured() {
    if (g_store) return false;
    size_t s = g_updateRepo.find(L'/');
    return s != wstring::npos && s > 0 && s + 1 < g_updateRepo.size() && g_updateRepo.find(L' ') == wstring::npos && g_updateRepo.rfind(L"OWNER/", 0) != 0;
}
struct UpdInfo { bool ok = false, newer = false; wstring latest, notes, url, shaUrl, error; };
static UpdInfo g_updInfo;
static bool g_updApplied = false;

static bool HttpGet(const wstring& url, string* body, const wstring* saveTo, wstring& err) {
    URL_COMPONENTS uc; ZeroMemory(&uc, sizeof uc); uc.dwStructSize = sizeof uc;
    wchar_t host[256], path[2048], extra[2048];
    uc.lpszHostName = host; uc.dwHostNameLength = 256; uc.lpszUrlPath = path; uc.dwUrlPathLength = 2048;
    uc.lpszExtraInfo = extra; uc.dwExtraInfoLength = 2048;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc)) { err = L"כתובת לא תקינה"; return false; }
    wstring full = wstring(path) + extra;
    HINTERNET s = WinHttpOpen(L"PrecisDriverSuite", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) s = WinHttpOpen(L"PrecisDriverSuite", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) { err = L"WinHTTP לא זמין"; return false; }
    bool ok = false;
    HINTERNET c = WinHttpConnect(s, host, uc.nPort, 0);
    HINTERNET r = c ? WinHttpOpenRequest(c, L"GET", full.c_str(), NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0) : NULL;
    if (c && r) {
        const wchar_t* hdr = L"Accept: application/vnd.github+json, application/octet-stream, */*";
        if (WinHttpSendRequest(r, hdr, (DWORD)-1L, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) && WinHttpReceiveResponse(r, NULL)) {
            DWORD code = 0, sz = sizeof code;
            WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &sz, WINHTTP_NO_HEADER_INDEX);
            if (code == 200) {
                HANDLE f = INVALID_HANDLE_VALUE;
                if (saveTo) f = CreateFileW(saveTo->c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
                if (!saveTo || f != INVALID_HANDLE_VALUE) {
                    ok = true;
                    for (;;) {
                        DWORD avail = 0;
                        if (!WinHttpQueryDataAvailable(r, &avail)) { ok = false; err = L"שגיאת רשת בזמן ההורדה"; break; }
                        if (avail == 0) break;
                        vector<char> buf(avail); DWORD got = 0;
                        if (!WinHttpReadData(r, buf.data(), avail, &got)) { ok = false; err = L"שגיאת רשת בזמן ההורדה"; break; }
                        if (saveTo) { DWORD w; WriteFile(f, buf.data(), got, &w, NULL); }
                        else body->append(buf.data(), got);
                    }
                    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
                } else err = L"לא ניתן לשמור את הקובץ";
            } else err = code == 404 ? L"לא נמצאה גרסה שפורסמה במאגר (404)" : F(L"השרת החזיר קוד %lu", code);
        } else err = F(L"אין חיבור לשרת (שגיאה %lu)", GetLastError());
    } else err = L"אין חיבור לשרת";
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    WinHttpCloseHandle(s);
    return ok;
}
static wstring JsonStr(const wstring& j, const wstring& key, size_t from = 0, size_t* endPos = NULL) {
    size_t k = j.find(L"\"" + key + L"\"", from);
    if (k == wstring::npos) return L"";
    size_t c = j.find(L':', k); if (c == wstring::npos) return L"";
    size_t q = j.find_first_not_of(L" \t\r\n", c + 1);
    if (q == wstring::npos || j[q] != L'"') return L"";
    wstring out;
    size_t i = q + 1;
    for (; i < j.size() && j[i] != L'"'; i++) {
        if (j[i] == L'\\' && i + 1 < j.size()) {
            wchar_t e = j[++i];
            if (e == L'n') out += L'\n'; else if (e == L'r') {} else if (e == L't') out += L' ';
            else if (e == L'u' && i + 4 < j.size()) { out += (wchar_t)wcstol(j.substr(i + 1, 4).c_str(), NULL, 16); i += 4; }
            else out += e;
        } else out += j[i];
    }
    if (endPos) *endPos = i;
    return out;
}
static bool VersionNewer(const wstring& a, const wstring& b) {
    int x[4] = { 0 }, y[4] = { 0 };
    swscanf(a.c_str(), L"%d.%d.%d.%d", &x[0], &x[1], &x[2], &x[3]);
    swscanf(b.c_str(), L"%d.%d.%d.%d", &y[0], &y[1], &y[2], &y[3]);
    for (int i = 0; i < 4; i++) { if (x[i] != y[i]) return x[i] > y[i]; }
    return false;
}
static void DoUpdateCheck() {
    UpdInfo info; string body; wstring err;
    if (HttpGet(L"https://api.github.com/repos/" + g_updateRepo + L"/releases/latest", &body, NULL, err)) {
        wstring j = FromUtf8(body);
        wstring tag = JsonStr(j, L"tag_name");
        while (!tag.empty() && (tag[0] == L'v' || tag[0] == L'V')) tag.erase(0, 1);
        info.latest = tag;
        info.notes = JsonStr(j, L"body");
        size_t pos = 0, end = 0;
        for (;;) {
            size_t k = j.find(L"\"browser_download_url\"", pos);
            if (k == wstring::npos) break;
            wstring u = JsonStr(j, L"browser_download_url", k, &end);
            if (EndsI(u, L"/Precis.exe")) info.url = u;
            else if (EndsI(u, L"/Precis.exe.sha256")) info.shaUrl = u;
            pos = end + 1;
        }
        if (tag.empty()) info.error = L"לא נמצא מספר גרסה";
        else if (info.url.empty()) info.error = L"בגרסה שפורסמה אין קובץ Precis.exe";
        else { info.ok = true; info.newer = VersionNewer(tag, APP_VERSION); }
    } else info.error = err;
    if (!info.ok) Log(L"בדיקת עדכונים לתוכנה נכשלה: " + info.error);
    else if (info.newer) Log(L"גרסה חדשה זמינה: " + info.latest);
    { Guard g(g_lock); g_updInfo = info; }
}
static wstring Sha256File(const wstring& path) {
    string data; if (!ReadBytes(path, data)) return L"";
    BCRYPT_ALG_HANDLE alg = NULL; BCRYPT_HASH_HANDLE h = NULL; UCHAR hash[32]; wstring out;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, NULL, 0) == 0) {
        if (BCryptCreateHash(alg, &h, NULL, 0, NULL, 0, 0) == 0) {
            BCryptHashData(h, (PUCHAR)data.data(), (ULONG)data.size(), 0);
            if (BCryptFinishHash(h, hash, 32, 0) == 0) for (int i = 0; i < 32; i++) out += F(L"%02X", hash[i]);
            BCryptDestroyHash(h);
        }
        BCryptCloseAlgorithmProvider(alg, 0);
    }
    return out;
}
static void DoUpdateApply() {
    UpdInfo info; { Guard g(g_lock); info = g_updInfo; }
    bool ok = false; wstring err;
    wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH, tmp);
    wstring newExe = Join(tmp, L"Precis-update.exe");
    SetStatus(L"מוריד את גרסה " + info.latest + L"...", 15);
    Log(L"מוריד עדכון: " + info.url);
    if (HttpGet(info.url, NULL, &newExe, err)) {
        string head; ReadBytes(newExe, head);
        if (head.size() < 50000 || head[0] != 'M' || head[1] != 'Z') err = L"הקובץ שירד אינו קובץ תוכנה תקין";
        else {
            bool verified = true;
            if (!info.shaUrl.empty()) {
                SetStatus(L"מאמת את הקובץ (SHA-256)...", 50);
                string sb;
                if (HttpGet(info.shaUrl, &sb, NULL, err)) {
                    wstring expected = Lower(Trim(FromUtf8(sb)));
                    size_t sp = expected.find_first_of(L" \t\r\n"); if (sp != wstring::npos) expected = expected.substr(0, sp);
                    wstring actual = Lower(Sha256File(newExe));
                    if (expected != actual) { verified = false; err = L"בדיקת SHA-256 נכשלה והעדכון בוטל"; }
                    else Log(L"חתימת SHA-256 של העדכון אומתה");
                } else verified = false;
            } else Log(L"לגרסה זו לא פורסם קובץ SHA-256 - הקובץ לא אומת");
            if (verified) {
                SetStatus(L"מתקין את הגרסה החדשה...", 80);
                wstring old = g_exePath + L".old";
                DeleteFileW(old.c_str());
                if (MoveFileExW(g_exePath.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING)) {
                    if (MoveFileExW(newExe.c_str(), g_exePath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED)) ok = true;
                    else { err = F(L"לא ניתן להחליף את הקובץ (שגיאה %lu)", GetLastError()); MoveFileExW(old.c_str(), g_exePath.c_str(), MOVEFILE_REPLACE_EXISTING); }
                } else err = F(L"לא ניתן להחליף את הקובץ (שגיאה %lu). ייתכן שהתיקייה מוגנת.", GetLastError());
            }
        }
    }
    if (!ok) { DeleteFileW(newExe.c_str()); Log(L"העדכון נכשל: " + err); SetStatus(L"העדכון נכשל", 0); }
    else { Log(L"התוכנה עודכנה לגרסה " + info.latest); SetStatus(L"עודכן לגרסה " + info.latest, 100); }
    { Guard g(g_lock); g_updApplied = ok; g_updInfo.error = err; }
}
