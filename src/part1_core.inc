// =====================================================================
//  Precis Driver Suite - native Windows application (C++ / Win32)
//  Part 1: base, utilities, logging, WMI, identification, Windows Update
// =====================================================================
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef WINVER
#define WINVER 0x0A00
#endif
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <knownfolders.h>
#include <objbase.h>
#include <oleauto.h>
#include <sddl.h>
#include <wbemidl.h>
#include <wuapi.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <srrestoreptapi.h>
#include <string>
#include <vector>
#include <map>
#include <functional>
#include <algorithm>
#include <initializer_list>
#include <cstdarg>
#include <cwchar>
#include <cwctype>

using std::wstring;
using std::string;
using std::vector;

#define WM_APP_LOG     (WM_APP + 1)
#define WM_APP_STATUS  (WM_APP + 2)
#define WM_APP_DONE    (WM_APP + 3)
#define WM_APP_SCANNED (WM_APP + 4)
#define WM_APP_TRAY    (WM_APP + 5)

enum Kind { K_IDENTITY = 1, K_SCAN, K_INSTALL, K_BACKUP, K_RESTORE, K_HEALTH, K_PACK, K_PACKINSTALL,
            K_BATTERY, K_UPDCHECK, K_UPDCHECK_SILENT, K_UPDAPPLY, K_SCANINSTALL };

static const wchar_t* APP_NAME     = L"Precis Driver Suite";
static const wchar_t* APP_VERSION  = L"1.4.0";
static const wchar_t* DONATE_URL   = L"https://paypal.me/Omerq1770";
// GitHub repository for in-app updates: "<user>/<repo>". Can also be set as UpdateRepo in settings.ini.
static const wchar_t* DEFAULT_REPO = L"OWNER/precis-driver-suite";

static const GUID MY_CLSID_WbemLocator = {0x4590f811,0x1d3a,0x11d0,{0x89,0x1f,0x00,0xaa,0x00,0x4b,0x2e,0x24}};
static const GUID MY_IID_IWbemLocator  = {0xdc12a687,0x737f,0x11cf,{0x88,0x4d,0x00,0xaa,0x00,0x4b,0x2e,0x24}};
static const GUID MY_IID_IUpdateSession    = {0x816858a4,0x260d,0x4260,{0x93,0x3a,0x25,0x85,0xf1,0xab,0xc7,0x6b}};
static const GUID MY_IID_IUpdateCollection = {0x07f7438c,0x7709,0x4ca5,{0xb5,0x18,0x91,0x27,0x92,0x88,0x13,0x4e}};

// ---------- globals ----------
static HWND    g_hwnd = NULL;
static bool    g_cli = false, g_silent = false, g_conAllocated = false;
static HANDLE  g_con = INVALID_HANDLE_VALUE;
static wstring g_exePath, g_exeDir, g_dataRoot, g_backupRoot, g_logRoot, g_reportRoot, g_settingsFile, g_logFile;
static bool    g_isAdmin = false, g_portable = false, g_store = false;
static wstring g_status;
static volatile LONG g_progress = 0;

struct Lock  { CRITICAL_SECTION cs; Lock() { InitializeCriticalSection(&cs); } };
struct Guard { CRITICAL_SECTION* c; explicit Guard(Lock& l) : c(&l.cs) { EnterCriticalSection(c); } ~Guard() { LeaveCriticalSection(c); } };
static Lock g_lock;
static vector<wstring> g_logPending;

template <class T> struct Ptr {
    T* p = nullptr;
    Ptr() {}
    Ptr(const Ptr&) = delete;
    Ptr& operator=(const Ptr&) = delete;
    ~Ptr() { if (p) p->Release(); }
    T* operator->() const { return p; }
    T** put() { if (p) { p->Release(); p = nullptr; } return &p; }
    explicit operator bool() const { return p != nullptr; }
};

struct Bstr {
    BSTR b;
    explicit Bstr(const wchar_t* s) : b(SysAllocString(s)) {}
    ~Bstr() { SysFreeString(b); }
    operator BSTR() const { return b; }
};

// ---------- string utilities ----------
static wstring F(const wchar_t* fmt, ...) {
    va_list a, b;
    va_start(a, fmt);
    va_copy(b, a);
    int n = _vscwprintf(fmt, a);
    va_end(a);
    if (n <= 0) { va_end(b); return L""; }
    vector<wchar_t> buf(n + 1);
    _vsnwprintf(buf.data(), n + 1, fmt, b);
    va_end(b);
    return wstring(buf.data(), n);
}
static wstring Lower(wstring s) { for (auto& c : s) c = (wchar_t)towlower(c); return s; }
static bool    HasI(const wstring& hay, const wstring& needle) { return Lower(hay).find(Lower(needle)) != wstring::npos; }
static bool    EndsI(const wstring& s, const wstring& suf) { return s.size() >= suf.size() && Lower(s.substr(s.size() - suf.size())) == Lower(suf); }
static wstring Trim(const wstring& s) {
    size_t a = s.find_first_not_of(L" \t\r\n"), b = s.find_last_not_of(L" \t\r\n");
    return a == wstring::npos ? L"" : s.substr(a, b - a + 1);
}
static wstring TrimSlash(wstring s) { while (!s.empty() && (s.back() == L'\\' || s.back() == L'/')) s.pop_back(); return s; }
static wstring Join(const wstring& a, const wstring& b) {
    if (a.empty()) return b;
    return (a.back() == L'\\') ? a + b : a + L"\\" + b;
}
static string ToUtf8(const wstring& w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), NULL, 0, NULL, NULL);
    string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, NULL, NULL);
    return s;
}
static wstring FromCp(const string& s, UINT cp, DWORD flags = 0) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(cp, flags, s.data(), (int)s.size(), NULL, 0);
    if (n <= 0) return L"";
    wstring w(n, L'\0');
    MultiByteToWideChar(cp, flags, s.data(), (int)s.size(), &w[0], n);
    return w;
}
static wstring FromUtf8(const string& s) { return FromCp(s, CP_UTF8); }
static wstring DecodeOutput(const string& b) {
    if (b.size() >= 2 && b.size() % 2 == 0) {
        size_t zeros = 0;
        for (size_t i = 1; i < b.size(); i += 2) if (b[i] == 0) zeros++;
        if (zeros > b.size() / 4) {
            size_t off = ((unsigned char)b[0] == 0xFF && (unsigned char)b[1] == 0xFE) ? 2 : 0;
            return wstring((const wchar_t*)(b.data() + off), (b.size() - off) / 2);
        }
    }
    wstring w = FromCp(b, CP_UTF8, MB_ERR_INVALID_CHARS);
    if (w.empty() && !b.empty()) w = FromCp(b, CP_OEMCP);
    return w;
}
static wstring HtmlEnc(const wstring& s) {
    wstring o;
    for (wchar_t c : s) {
        switch (c) { case L'<': o += L"&lt;"; break; case L'>': o += L"&gt;"; break; case L'&': o += L"&amp;"; break; case L'"': o += L"&quot;"; break; default: o += c; }
    }
    return o;
}
static wstring JsonEsc(const wstring& s) {
    wstring o;
    for (wchar_t c : s) {
        switch (c) {
            case L'"': o += L"\\\""; break; case L'\\': o += L"\\\\"; break;
            case L'\n': o += L"\\n"; break; case L'\r': o += L"\\r"; break; case L'\t': o += L"\\t"; break;
            default: if (c < 0x20) o += F(L"\\u%04x", (unsigned)c); else o += c;
        }
    }
    return o;
}
static wstring Stamp(int kind) {
    SYSTEMTIME t; GetLocalTime(&t);
    switch (kind) {
        case 0:  return F(L"%04d%02d%02d-%02d%02d%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
        case 1:  return F(L"%02d:%02d:%02d", t.wHour, t.wMinute, t.wSecond);
        case 2:  return F(L"%02d/%02d/%04d %02d:%02d", t.wDay, t.wMonth, t.wYear, t.wHour, t.wMinute);
        case 3:  return F(L"%04d%02d%02d", t.wYear, t.wMonth, t.wDay);
        default: return F(L"%04d-%02d-%02dT%02d:%02d:%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    }
}

// ---------- files ----------
static bool FileExists(const wstring& p) { DWORD a = GetFileAttributesW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
static bool DirExists(const wstring& p)  { DWORD a = GetFileAttributesW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY); }
static void EnsureDir(const wstring& p)  { if (!DirExists(p)) SHCreateDirectoryExW(NULL, p.c_str(), NULL); }
static bool WriteBytes(const wstring& path, const string& data) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD w = 0; BOOL ok = WriteFile(h, data.data(), (DWORD)data.size(), &w, NULL);
    CloseHandle(h);
    return ok && w == data.size();
}
static bool WriteUtf8(const wstring& path, const wstring& text, bool bom) {
    string d = bom ? string("\xEF\xBB\xBF") : string();
    d += ToUtf8(text);
    return WriteBytes(path, d);
}
static bool ReadBytes(const wstring& path, string& out) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz; GetFileSizeEx(h, &sz);
    out.assign((size_t)sz.QuadPart, '\0');
    DWORD r = 0; BOOL ok = sz.QuadPart == 0 || ReadFile(h, &out[0], (DWORD)sz.QuadPart, &r, NULL);
    CloseHandle(h);
    return ok != FALSE;
}
static void AppendUtf8(const wstring& path, const wstring& text) {
    HANDLE h = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    string d = ToUtf8(text); DWORD w;
    WriteFile(h, d.data(), (DWORD)d.size(), &w, NULL);
    CloseHandle(h);
}
static int CountFiles(const wstring& dir, const wstring& ext) {
    int n = 0;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(Join(dir, L"*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        wstring name = fd.cFileName;
        if (name == L"." || name == L"..") continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) n += CountFiles(Join(dir, name), ext);
        else if (EndsI(name, ext)) n++;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return n;
}
static wstring SysDir() { wchar_t b[MAX_PATH]; GetSystemDirectoryW(b, MAX_PATH); return b; }

// ---------- console (command-line mode) ----------
static void ConOut(const wstring& s) {
    if (g_con == INVALID_HANDLE_VALUE) return;
    DWORD w;
    if (!WriteConsoleW(g_con, s.c_str(), (DWORD)s.size(), &w, NULL)) {
        string u = ToUtf8(s); WriteFile(g_con, u.data(), (DWORD)u.size(), &w, NULL);
    }
}

// ---------- logging / status ----------
static void Log(const wstring& msg) {
    wstring line = L"[" + Stamp(1) + L"] " + msg;
    {
        Guard g(g_lock);
        g_logPending.push_back(line);
        if (!g_logFile.empty()) AppendUtf8(g_logFile, line + L"\r\n");
    }
    if (g_cli && !g_silent) ConOut(line + L"\r\n");
    if (g_hwnd) PostMessageW(g_hwnd, WM_APP_LOG, 0, 0);
}
static void SetStatus(const wstring& s, int pct = -1) {
    { Guard g(g_lock); g_status = s; }
    if (pct >= 0) InterlockedExchange(&g_progress, pct);
    if (g_hwnd) PostMessageW(g_hwnd, WM_APP_STATUS, 0, 0);
}

// ---------- processes ----------
static DWORD RunCapture(const wstring& cmdline, wstring& out) {
    SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE };
    HANDLE r = NULL, w = NULL;
    if (!CreatePipe(&r, &w, &sa, 0)) { out = L"CreatePipe failed"; return (DWORD)-1; }
    SetHandleInformation(r, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si; ZeroMemory(&si, sizeof si); si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
    si.hStdOutput = w; si.hStdError = w; si.hStdInput = NULL;
    PROCESS_INFORMATION pi; ZeroMemory(&pi, sizeof pi);
    vector<wchar_t> cl(cmdline.begin(), cmdline.end()); cl.push_back(0);
    wstring sd = SysDir();
    if (!CreateProcessW(NULL, cl.data(), NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, sd.c_str(), &si, &pi)) {
        DWORD e = GetLastError(); CloseHandle(r); CloseHandle(w);
        out = F(L"Could not start the process (error %lu)", e); return (DWORD)-1;
    }
    CloseHandle(w);
    string bytes; char buf[8192]; DWORD got = 0;
    while (ReadFile(r, buf, sizeof buf, &got, NULL) && got) bytes.append(buf, got);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 0; GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread); CloseHandle(r);
    out = Trim(DecodeOutput(bytes));
    return code;
}
static wstring Pnputil() { return L"\"" + Join(SysDir(), L"pnputil.exe") + L"\""; }
static DWORD ExportDrivers(const wstring& dir, wstring& out) {
    EnsureDir(dir);
    return RunCapture(Pnputil() + L" /export-driver * \"" + dir + L"\"", out);
}
static DWORD AddDrivers(const wstring& dir, wstring& out) {
    return RunCapture(Pnputil() + L" /add-driver \"" + Join(dir, L"*.inf") + L"\" /subdirs /install", out);
}

// ---------- WMI ----------
typedef std::map<wstring, wstring> Row;
static wstring Val(const Row& r, const wchar_t* k) { auto it = r.find(k); return it == r.end() ? L"" : it->second; }

static wstring VarToStr(VARIANT& v) {
    if (v.vt == VT_NULL || v.vt == VT_EMPTY) return L"";
    if (v.vt & VT_ARRAY) {
        SAFEARRAY* sa = v.parray; LONG lb = 0, ub = -1;
        if (!sa) return L"";
        SafeArrayGetLBound(sa, 1, &lb); SafeArrayGetUBound(sa, 1, &ub);
        if (ub < lb || (v.vt & VT_TYPEMASK) != VT_BSTR) return L"";
        BSTR b = NULL;
        if (FAILED(SafeArrayGetElement(sa, &lb, &b))) return L"";
        wstring s = b ? b : L""; SysFreeString(b); return s;
    }
    if (v.vt == VT_BOOL) return v.boolVal ? L"True" : L"False";
    VARIANT t; VariantInit(&t);
    if (SUCCEEDED(VariantChangeTypeEx(&t, &v, LOCALE_INVARIANT, 0, VT_BSTR))) {
        wstring s = t.bstrVal ? t.bstrVal : L""; VariantClear(&t); return s;
    }
    return L"";
}

static vector<Row> Wmi(const wchar_t* ns, const wchar_t* wql, std::initializer_list<const wchar_t*> props) {
    vector<Row> rows;
    Ptr<IWbemLocator> loc;
    if (FAILED(CoCreateInstance(MY_CLSID_WbemLocator, NULL, CLSCTX_INPROC_SERVER, MY_IID_IWbemLocator, (void**)loc.put()))) return rows;
    Ptr<IWbemServices> svc;
    if (FAILED(loc->ConnectServer(Bstr(ns), NULL, NULL, NULL, 0, NULL, NULL, svc.put()))) return rows;
    CoSetProxyBlanket(svc.p, RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, NULL, RPC_C_AUTHN_LEVEL_CALL, RPC_C_IMP_LEVEL_IMPERSONATE, NULL, EOAC_NONE);
    Ptr<IEnumWbemClassObject> en;
    if (FAILED(svc->ExecQuery(Bstr(L"WQL"), Bstr(wql), WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY, NULL, en.put())) || !en) return rows;
    for (;;) {
        IWbemClassObject* o = NULL; ULONG got = 0;
        HRESULT hr = en->Next(WBEM_INFINITE, 1, &o, &got);
        if (hr != WBEM_S_NO_ERROR || got == 0) { if (o) o->Release(); break; }
        Row r;
        for (auto p : props) {
            VARIANT v; VariantInit(&v);
            if (SUCCEEDED(o->Get(p, 0, &v, NULL, NULL))) r[p] = VarToStr(v);
            VariantClear(&v);
        }
        rows.push_back(r);
        o->Release();
    }
    return rows;
}
static Row Wmi1(const wchar_t* ns, const wchar_t* wql, std::initializer_list<const wchar_t*> props) {
    auto r = Wmi(ns, wql, props);
    return r.empty() ? Row() : r[0];
}
static bool CimDate(const wstring& s, SYSTEMTIME& st) {
    if (s.size() < 8) return false;
    ZeroMemory(&st, sizeof st);
    st.wYear = (WORD)_wtoi(s.substr(0, 4).c_str()); st.wMonth = (WORD)_wtoi(s.substr(4, 2).c_str()); st.wDay = (WORD)_wtoi(s.substr(6, 2).c_str());
    return st.wYear > 1980 && st.wMonth >= 1 && st.wMonth <= 12 && st.wDay >= 1;
}
static wstring CimDateStr(const wstring& s, bool iso) {
    SYSTEMTIME st;
    if (!CimDate(s, st)) return L"";
    return iso ? F(L"%04d-%02d-%02d", st.wYear, st.wMonth, st.wDay) : F(L"%02d/%02d/%04d", st.wDay, st.wMonth, st.wYear);
}
static double DaysSince(const SYSTEMTIME& st) {
    FILETIME a, b; SYSTEMTIME now; GetLocalTime(&now);
    SystemTimeToFileTime(&st, &a); SystemTimeToFileTime(&now, &b);
    ULARGE_INTEGER x, y; x.LowPart = a.dwLowDateTime; x.HighPart = a.dwHighDateTime; y.LowPart = b.dwLowDateTime; y.HighPart = b.dwHighDateTime;
    return ((double)y.QuadPart - (double)x.QuadPart) / 864000000000.0;
}

// ---------- data ----------
struct Identity {
    bool valid = false;
    wstring vendor, rawMan, model, rawModel, family, keyName, key, serial, uuid, board, bios, biosRaw, os, cpu;
    double ramGB = 0; bool isVm = false, isCustom = false; int confidence = 0;
};
struct DevRow    { wstring name, cls, provider, version, date, inf, hwid, problem; };
struct UpdItem   { wstring id, title, cls, maker, date, status; double sizeMB = 0; int order = 9; };
struct HealthRow { wstring cat, item, value; int level = 0; /* 0 info, 1 ok, 2 warn, 3 bad */ };

static Identity           g_id;
static vector<DevRow>     g_drivers, g_problems;
static vector<UpdItem>    g_updates;
static vector<HealthRow>  g_health;

static bool ValidVal(const wstring& v) {
    wstring t = Lower(Trim(v));
    if (t.empty() || t == L"none") return false;
    static const wchar_t* bad[] = { L"to be filled", L"system product name", L"system version", L"default string", L"o.e.m",
                                    L"system manufacturer", L"not applicable", L"not specified", L"invalid" };
    for (auto b : bad) if (t.find(b) != wstring::npos) return false;
    if (t.find_first_not_of(L'0') == wstring::npos) return false;
    return true;
}

// ---------- identification ----------
static void DoIdentity() {
    SetStatus(L"מזהה את המחשב...", 5);
    Log(L"מתחיל זיהוי חומרה");
    const wchar_t* NS = L"ROOT\\CIMV2";
    Row cs   = Wmi1(NS, L"SELECT * FROM Win32_ComputerSystem", { L"Manufacturer", L"Model", L"SystemFamily", L"SystemSKUNumber", L"TotalPhysicalMemory" });
    Row csp  = Wmi1(NS, L"SELECT * FROM Win32_ComputerSystemProduct", { L"Version", L"UUID" });
    Row bios = Wmi1(NS, L"SELECT * FROM Win32_BIOS", { L"SerialNumber", L"SMBIOSBIOSVersion", L"ReleaseDate" });
    Row bb   = Wmi1(NS, L"SELECT * FROM Win32_BaseBoard", { L"Manufacturer", L"Product" });
    Row os   = Wmi1(NS, L"SELECT * FROM Win32_OperatingSystem", { L"Caption", L"BuildNumber", L"OSArchitecture" });
    Row cpu  = Wmi1(NS, L"SELECT * FROM Win32_Processor", { L"Name" });

    Identity id;
    id.rawMan = Trim(Val(cs, L"Manufacturer"));
    struct { const wchar_t* pat; const wchar_t* name; } map[] = {
        { L"dell", L"Dell" }, { L"hewlett", L"HP" }, { L"hp", L"HP" }, { L"lenovo", L"Lenovo" }, { L"microsoft", L"Microsoft" },
        { L"asus", L"ASUS" }, { L"acer", L"Acer" }, { L"micro-star", L"MSI" }, { L"msi", L"MSI" }, { L"samsung", L"Samsung" },
        { L"toshiba", L"Dynabook" }, { L"dynabook", L"Dynabook" }, { L"gigabyte", L"Gigabyte" }, { L"fujitsu", L"Fujitsu" } };
    id.vendor = id.rawMan;
    for (auto& m : map) if (HasI(id.rawMan, m.pat)) { id.vendor = m.name; break; }

    id.rawModel = Trim(Val(cs, L"Model"));
    id.model = id.rawModel;
    id.keyName = L"System SKU";
    wstring sku = Trim(Val(cs, L"SystemSKUNumber"));
    if (!ValidVal(sku)) sku = Trim(Val(Wmi1(L"ROOT\\WMI", L"SELECT * FROM MS_SystemInformation", { L"SystemSKU" }), L"SystemSKU"));
    if (id.vendor == L"Lenovo") {
        wstring ver = Val(csp, L"Version");
        if (ValidVal(ver)) id.model = Trim(ver);
        if (id.rawModel.size() >= 4) { id.key = id.rawModel.substr(0, 4); id.keyName = L"Machine Type"; }
    } else if (id.vendor == L"HP") {
        id.key = Trim(Val(bb, L"Product")); id.keyName = L"Platform ID";
    } else {
        id.key = sku;
    }
    wstring mm = id.rawModel + L" " + id.rawMan;
    id.isVm = HasI(mm, L"virtual") || HasI(mm, L"vmware") || HasI(mm, L"kvm") || HasI(mm, L"qemu") ||
              HasI(mm, L"virtualbox") || HasI(mm, L"innotek") || HasI(mm, L"xen") || HasI(mm, L"parallels");
    id.isCustom = !ValidVal(id.rawMan) || !ValidVal(id.rawModel);
    if (id.isCustom && ValidVal(Val(bb, L"Manufacturer"))) {
        id.vendor = Trim(Val(bb, L"Manufacturer")) + L" (לוח אם)";
        id.model = Trim(Val(bb, L"Product"));
    }
    int score = 0;
    if (ValidVal(id.rawMan)) score += 25;
    if (ValidVal(id.rawModel)) score += 25;
    if (ValidVal(id.key)) score += 20;
    if (ValidVal(Val(bios, L"SerialNumber"))) score += 15;
    if (ValidVal(Val(bb, L"Product"))) score += 15;
    if (id.isVm) score = std::min(score, 40);
    id.confidence = score;
    id.family = Trim(Val(cs, L"SystemFamily"));
    id.serial = Trim(Val(bios, L"SerialNumber"));
    id.uuid   = Val(csp, L"UUID");
    id.board  = Trim(Val(bb, L"Manufacturer") + L" " + Val(bb, L"Product"));
    id.biosRaw = Val(bios, L"ReleaseDate");
    id.bios   = Trim(Val(bios, L"SMBIOSBIOSVersion")) + L"  (" + CimDateStr(id.biosRaw, false) + L")";
    id.os     = Val(os, L"Caption") + L"  build " + Val(os, L"BuildNumber") + L"  " + Val(os, L"OSArchitecture");
    id.cpu    = Trim(Val(cpu, L"Name"));
    id.ramGB  = _wtof(Val(cs, L"TotalPhysicalMemory").c_str()) / (1024.0 * 1024 * 1024);
    id.valid  = true;
    Log(F(L"זוהה: %ls %ls | %ls: %ls | ביטחון %d%%", id.vendor.c_str(), id.model.c_str(), id.keyName.c_str(), id.key.c_str(), score));

    SetStatus(L"קורא דרייברים מותקנים...", 40);
    vector<DevRow> drivers, problems;
    for (auto& r : Wmi(NS, L"SELECT DeviceName,DeviceClass,DriverProviderName,DriverVersion,DriverDate,InfName,HardWareID FROM Win32_PnPSignedDriver",
                       { L"DeviceName", L"DeviceClass", L"DriverProviderName", L"DriverVersion", L"DriverDate", L"InfName", L"HardWareID" })) {
        if (Val(r, L"DeviceName").empty()) continue;
        DevRow d;
        d.name = Val(r, L"DeviceName"); d.cls = Val(r, L"DeviceClass"); d.provider = Val(r, L"DriverProviderName");
        d.version = Val(r, L"DriverVersion"); d.date = CimDateStr(Val(r, L"DriverDate"), true); d.inf = Val(r, L"InfName"); d.hwid = Val(r, L"HardWareID");
        drivers.push_back(d);
    }
    std::sort(drivers.begin(), drivers.end(), [](const DevRow& a, const DevRow& b) { return a.cls == b.cls ? a.name < b.name : a.cls < b.cls; });
    for (auto& r : Wmi(NS, L"SELECT Name,PNPClass,HardwareID,ConfigManagerErrorCode FROM Win32_PnPEntity WHERE ConfigManagerErrorCode <> 0",
                       { L"Name", L"PNPClass", L"HardwareID", L"ConfigManagerErrorCode" })) {
        DevRow d;
        d.name = Val(r, L"Name"); if (d.name.empty()) d.name = L"התקן לא מזוהה";
        d.cls = Val(r, L"PNPClass"); d.provider = d.version = d.date = d.inf = L"-"; d.hwid = Val(r, L"HardwareID");
        d.problem = L"קוד שגיאה " + Val(r, L"ConfigManagerErrorCode");
        problems.push_back(d);
    }
    Log(F(L"נמצאו %d דרייברים מותקנים, %d התקנים עם בעיה", (int)drivers.size(), (int)problems.size()));
    {
        Guard g(g_lock);
        g_id = id; g_drivers.swap(drivers); g_problems.swap(problems);
    }
    SetStatus(L"הזיהוי הושלם", 100);
}

// ---------- Windows Update (drivers) ----------
static bool DispGet(IDispatch* d, const wchar_t* name, VARIANT& out) {
    VariantInit(&out);
    DISPID id; LPOLESTR n = (LPOLESTR)name;
    if (FAILED(d->GetIDsOfNames(IID_NULL, &n, 1, LOCALE_USER_DEFAULT, &id))) return false;
    DISPPARAMS dp = { NULL, NULL, 0, 0 };
    return SUCCEEDED(d->Invoke(id, IID_NULL, LOCALE_USER_DEFAULT, DISPATCH_PROPERTYGET, &dp, &out, NULL, NULL));
}
static wstring DispStr(IDispatch* d, const wchar_t* name) {
    VARIANT v; if (!DispGet(d, name, v)) return L"";
    wstring s = VarToStr(v); VariantClear(&v); return s;
}
static wstring DispDate(IDispatch* d, const wchar_t* name) {
    VARIANT v; if (!DispGet(d, name, v)) return L"";
    wstring s;
    if (v.vt == VT_DATE) { SYSTEMTIME st; if (VariantTimeToSystemTime(v.date, &st)) s = F(L"%04d-%02d-%02d", st.wYear, st.wMonth, st.wDay); }
    VariantClear(&v); return s;
}
static HRESULT CreateByProgId(const wchar_t* progId, REFIID iid, void** out) {
    CLSID clsid;
    HRESULT hr = CLSIDFromProgID(progId, &clsid);
    if (FAILED(hr)) return hr;
    return CoCreateInstance(clsid, NULL, CLSCTX_INPROC_SERVER, iid, out);
}
static bool WuSearch(Ptr<IUpdateSession>& sess, Ptr<IUpdateCollection>& coll, wstring& err) {
    HRESULT hr = CreateByProgId(L"Microsoft.Update.Session", MY_IID_IUpdateSession, (void**)sess.put());
    if (FAILED(hr)) { err = F(L"לא ניתן להתחבר לשירות Windows Update (0x%08X)", (unsigned)hr); return false; }
    sess->put_ClientApplicationID(Bstr(APP_NAME));
    Ptr<IUpdateSearcher> s;
    hr = sess->CreateUpdateSearcher(s.put());
    if (FAILED(hr)) { err = F(L"לא ניתן ליצור חיפוש עדכונים (0x%08X)", (unsigned)hr); return false; }
    Bstr crit(L"IsInstalled=0 and Type='Driver' and IsHidden=0");
    Ptr<ISearchResult> res;
    s->put_ServerSelection(ssWindowsUpdate);
    hr = s->Search(crit, res.put());
    if (FAILED(hr)) {
        Log(F(L"חיפוש ישיר ב-Windows Update נכשל (0x%08X). מנסה דרך שרת העדכונים שמוגדר במחשב", (unsigned)hr));
        s->put_ServerSelection(ssDefault);
        hr = s->Search(crit, res.put());
    }
    if (FAILED(hr)) { err = F(L"החיפוש ב-Windows Update נכשל (0x%08X)", (unsigned)hr); return false; }
    hr = res->get_Updates(coll.put());
    if (FAILED(hr) || !coll) { err = L"לא התקבלה רשימת עדכונים"; return false; }
    return true;
}
static int DriverOrder(const wstring& cls) {
    struct { const wchar_t* k; int o; } m[] = { { L"system", 1 }, { L"hdc", 2 }, { L"scsiadapter", 2 }, { L"net", 3 }, { L"bluetooth", 3 },
                                                 { L"display", 4 }, { L"media", 5 }, { L"audioendpoint", 5 } };
    for (auto& x : m) if (HasI(cls, x.k)) return x.o;
    return 9;
}
static bool DoScan(wstring& err) {
    SetStatus(L"מחפש עדכוני דרייברים ב-Windows Update...", 10);
    Log(L"מתחבר לשירות Windows Update (חיפוש דרייברים)");
    Ptr<IUpdateSession> sess; Ptr<IUpdateCollection> coll;
    if (!WuSearch(sess, coll, err)) { Log(err); SetStatus(err, 0); return false; }
    LONG n = 0; coll->get_Count(&n);
    vector<UpdItem> items;
    for (LONG i = 0; i < n; i++) {
        Ptr<IUpdate> u;
        if (FAILED(coll->get_Item(i, u.put())) || !u) continue;
        UpdItem it;
        BSTR t = NULL; if (SUCCEEDED(u->get_Title(&t)) && t) { it.title = t; SysFreeString(t); }
        Ptr<IUpdateIdentity> ident;
        if (SUCCEEDED(u->get_Identity(ident.put())) && ident) { BSTR b = NULL; if (SUCCEEDED(ident->get_UpdateID(&b)) && b) { it.id = b; SysFreeString(b); } }
        DECIMAL dec; double sz = 0;
        if (SUCCEEDED(u->get_MaxDownloadSize(&dec))) VarR8FromDec(&dec, &sz);
        it.sizeMB = sz / (1024.0 * 1024.0);
        it.cls   = DispStr(u.p, L"DriverClass");
        it.maker = DispStr(u.p, L"DriverManufacturer");
        it.date  = DispDate(u.p, L"DriverVerDate");
        it.order = DriverOrder(it.cls);
        it.status = L"זמין";
        if (!it.id.empty()) items.push_back(it);
    }
    std::sort(items.begin(), items.end(), [](const UpdItem& a, const UpdItem& b) { return a.order == b.order ? a.title < b.title : a.order < b.order; });
    Log(F(L"נמצאו %d עדכוני דרייברים זמינים", (int)items.size()));
    size_t cnt = items.size();
    { Guard g(g_lock); g_updates.swap(items); }
    SetStatus(F(L"נמצאו %d עדכונים", (int)cnt), 100);
    return true;
}

// restore point (System Restore API)
typedef BOOL (WINAPI* SRSetRestorePointW_t)(PRESTOREPOINTINFOW, PSTATEMGRSTATUS);
static void CreateRestorePoint() {
    SetStatus(L"יוצר נקודת שחזור...", 5);
    HMODULE m = LoadLibraryW(L"srclient.dll");
    SRSetRestorePointW_t fn = m ? (SRSetRestorePointW_t)GetProcAddress(m, "SRSetRestorePointW") : NULL;
    if (!fn) { Log(L"שחזור המערכת לא זמין במחשב זה"); return; }
    RESTOREPOINTINFOW ri; ZeroMemory(&ri, sizeof ri);
    ri.dwEventType = BEGIN_SYSTEM_CHANGE; ri.dwRestorePtType = MODIFY_SETTINGS; ri.llSequenceNumber = 0;
    lstrcpynW(ri.szDescription, L"Precis Driver Suite - before driver update", MAX_DESC_W);
    STATEMGRSTATUS st; ZeroMemory(&st, sizeof st);
    if (fn(&ri, &st)) {
        ri.dwEventType = END_SYSTEM_CHANGE; ri.llSequenceNumber = st.llSequenceNumber;
        fn(&ri, &st);
        Log(L"נקודת שחזור נוצרה (Windows יוצר נקודה אחת לכל היותר ב-24 שעות)");
    } else {
        Log(F(L"לא ניתן ליצור נקודת שחזור (קוד %lu). ייתכן ש'הגנת מערכת' כבויה בכונן המערכת.", st.nStatus));
    }
}

struct InstallReq { vector<wstring> ids; bool backup = true, restore = true; };
static InstallReq g_installReq;
static std::map<wstring, wstring> g_installRes;
static bool g_reboot = false;

static void DoInstall() {
    InstallReq req; { Guard g(g_lock); req = g_installReq; }
    std::map<wstring, wstring> res; bool reboot = false;
    if (req.restore) CreateRestorePoint(); else Log(L"דילוג על נקודת שחזור לפי בחירת המשתמש");
    if (req.backup) {
        SetStatus(L"מגבה דרייברים קיימים...", 15);
        wstring dir = Join(g_backupRoot, Stamp(0)), out;
        DWORD c = ExportDrivers(dir, out);
        if (c == 0) Log(L"גיבוי נשמר: " + dir); else Log(F(L"אזהרה בגיבוי (קוד %lu): ", c) + out);
    } else Log(L"דילוג על גיבוי הדרייברים לפי בחירת המשתמש");

    SetStatus(L"מכין את העדכונים...", 25);
    Ptr<IUpdateSession> sess; Ptr<IUpdateCollection> coll; wstring err;
    if (!WuSearch(sess, coll, err)) {
        Log(err);
        for (auto& id : req.ids) res[id] = L"נכשל";
    } else {
        LONG n = 0; coll->get_Count(&n);
        std::map<wstring, IUpdate*> map;
        for (LONG i = 0; i < n; i++) {
            IUpdate* u = NULL;
            if (FAILED(coll->get_Item(i, &u)) || !u) continue;
            Ptr<IUpdateIdentity> ident; BSTR b = NULL;
            if (SUCCEEDED(u->get_Identity(ident.put())) && ident && SUCCEEDED(ident->get_UpdateID(&b)) && b) { map[b] = u; SysFreeString(b); }
            else u->Release();
        }
        int i = 0, total = (int)req.ids.size();
        for (auto& id : req.ids) {
            i++;
            auto it = map.find(id);
            if (it == map.end()) { res[id] = L"לא זמין"; Log(L"העדכון כבר לא זמין: " + id); continue; }
            IUpdate* u = it->second;
            BSTR t = NULL; wstring title; if (SUCCEEDED(u->get_Title(&t)) && t) { title = t; SysFreeString(t); }
            int pct = 25 + 70 * (i - 1) / std::max(1, total);
            VARIANT_BOOL eula = VARIANT_FALSE; u->get_EulaAccepted(&eula); if (!eula) u->AcceptEula();
            Ptr<IUpdateCollection> one;
            if (FAILED(CreateByProgId(L"Microsoft.Update.UpdateColl", MY_IID_IUpdateCollection, (void**)one.put()))) { res[id] = L"נכשל"; continue; }
            LONG idx; one->Add(u, &idx);
            SetStatus(F(L"מוריד (%d/%d): %ls", i, total, title.c_str()), pct);
            Log(L"מוריד: " + title);
            Ptr<IUpdateDownloader> dl; Ptr<IDownloadResult> dr; OperationResultCode rc = orcNotStarted;
            HRESULT hr = sess->CreateUpdateDownloader(dl.put());
            if (SUCCEEDED(hr)) { dl->put_Updates(one.p); hr = dl->Download(dr.put()); }
            if (SUCCEEDED(hr) && dr) dr->get_ResultCode(&rc);
            if (FAILED(hr) || (rc != orcSucceeded && rc != orcSucceededWithErrors)) {
                res[id] = L"נכשל"; Log(F(L"ההורדה נכשלה (0x%08X, קוד %d)", (unsigned)hr, (int)rc)); continue;
            }
            SetStatus(F(L"מתקין (%d/%d): %ls", i, total, title.c_str()), pct);
            Log(L"מתקין: " + title);
            Ptr<IUpdateInstaller> ins; Ptr<IInstallationResult> ir;
            hr = sess->CreateUpdateInstaller(ins.put());
            if (SUCCEEDED(hr)) { ins->put_Updates(one.p); hr = ins->Install(ir.put()); }
            if (FAILED(hr) || !ir) { res[id] = L"נכשל"; Log(F(L"ההתקנה נכשלה (0x%08X)", (unsigned)hr)); continue; }
            VARIANT_BOOL rb = VARIANT_FALSE; ir->get_RebootRequired(&rb); if (rb) reboot = true;
            Ptr<IUpdateInstallationResult> ur; OperationResultCode urc = orcFailed; LONG uhr = 0;
            if (SUCCEEDED(ir->GetUpdateResult(0, ur.put())) && ur) { ur->get_ResultCode(&urc); ur->get_HResult(&uhr); }
            if (urc == orcSucceeded) { res[id] = L"הותקן"; Log(L"הותקן בהצלחה"); }
            else if (urc == orcSucceededWithErrors) { res[id] = L"הותקן עם אזהרות"; Log(L"הותקן עם אזהרות"); }
            else { res[id] = L"נכשל"; Log(F(L"ההתקנה נכשלה (קוד %d, HResult 0x%08X)", (int)urc, (unsigned)uhr)); }
        }
        for (auto& kv : map) kv.second->Release();
    }
    int ok = 0; for (auto& kv : res) if (kv.second.rfind(L"הותקן", 0) == 0) ok++;
    if (reboot) Log(L"נדרשת הפעלה מחדש כדי להשלים את ההתקנה");
    { Guard g(g_lock); g_installRes = res; g_reboot = reboot; }
    SetStatus(F(L"הסתיים: %d מתוך %d הותקנו", ok, (int)req.ids.size()), 100);
}

// ---------- one button: scan, then install everything that was found ----------
// returns false only when the scan itself failed
static bool g_autoFound = false;
static bool DoScanInstall() {
    { Guard g(g_lock); g_installRes.clear(); g_reboot = false; g_autoFound = false; }
    Log(L"סריקה ועדכון אוטומטי");
    wstring err;
    if (!DoScan(err)) return false;
    size_t n;
    {
        Guard g(g_lock);
        g_installReq.ids.clear();
        for (auto& u : g_updates) { g_installReq.ids.push_back(u.id); u.status = L"בתור"; }
        n = g_updates.size();
        g_autoFound = n > 0;
    }
    if (g_hwnd) PostMessageW(g_hwnd, WM_APP_SCANNED, 0, 0);
    if (n == 0) {
        Log(L"לא נמצאו עדכונים - כל הדרייברים מעודכנים");
        SetStatus(L"כל הדרייברים מעודכנים לפי Windows Update", 100);
        return true;
    }
    Log(F(L"מתקין אוטומטית %d עדכונים", (int)n));
    DoInstall();
    return true;
}
