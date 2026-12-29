// 阿三信息（AsanInfo）- 外壳：配置持久化、托盘、菜单、折叠与窗口布局
#include "common.h"
#include <shellapi.h>   // Shell_NotifyIcon / ShellExecute / NOTIFYICONDATA
#include <shlobj.h>
#include <commdlg.h>
#include <cstdio>
#include <cwchar>

// ------------------------------------------------------------------ 菜单命令
enum : UINT {
    IDM_TOPMOST   = 2001,
    IDM_THROUGH   = 2002,
    IDM_COLLAPSE  = 2003,
    IDM_THEME_DARK  = 2010,
    IDM_THEME_LIGHT = 2011,
    IDM_OPA_BASE  = 2030,      // 2030.. -> 35/50/65/80/90/100
    IDM_EXPORT_ONE = 2040,
    IDM_EXPORT_ALL = 2041,
    IDM_RESET      = 2050,
    IDM_RESIZE_RESET = 2051,
    IDM_AUTOSTART  = 2060,
    IDM_HISTORY       = 2070,
    IDM_HISTORY_CLEAR = 2071,
    IDM_DATADIR       = 2072,
    IDM_DATADIR_OPEN  = 2073,
IDM_SHOT          = 2080,      // 立刻截屏
    IDM_SHOT_KEY      = 2081,      // 全局 F10 开关
    IDM_FLOAT_DRIFT   = 2082,      // 胶囊微移（防烧屏）
    IDM_FLOAT_FADE    = 2083,      // 闲置淡出
    IDM_ACCOUNTS      = 2100,      // 切到「账号」页（本项目）
    IDM_ACC_EXEC_CMD  = 2101,      // 设置账号执行命令…
    IDM_EXIT       = 2090,

    // 外部工具：独立 exe，主程序只拉起
    IDM_TOOL_CAST     = 2200,      // 阿三投屏（电脑端）
    IDM_TOOL_SHELL    = 2201,      // asanshell（带当前账号）
    IDM_TOOL_DIR      = 2202,      // 打开工具目录
    IDM_TOOL_PIN      = 2203,      // 写成本项目快捷方式
    IDM_SYNC_MOBILE   = 2210,      // 手机同步：开二维码窗

    IDM_ED_COPY_SEL  = 3001,
    IDM_ED_COPY_LINE = 3002,
    IDM_ED_COPY_PARA = 3003,
    IDM_ED_OPEN_LINK = 3004,
    IDM_ED_SEL_LINE  = 3005,
    IDM_ED_SEL_PARA  = 3006,
    IDM_ED_SEL_ALL   = 3007,

    IDM_PAGE_NEW     = 4001,
    IDM_PAGE_RENAME  = 4002,
    IDM_PAGE_DELETE  = 4003,
    IDM_PAGE_LEFT    = 4004,
    IDM_PAGE_RIGHT   = 4005,

    IDM_PROJ_RENAME  = 4101,
    IDM_PROJ_DUP     = 4102,
    IDM_PROJ_DELETE  = 4103,
    IDM_PROJ_UP      = 4104,
    IDM_PROJ_DOWN    = 4105,

    IDM_QUICK_RUN_BASE  = 5000,   // 5000..5199 跑第 i 条快捷方式
    IDM_QUICK_ADD_BASE  = 5200,   // 5200..5399 从候选里加第 i 条
    IDM_QUICK_DEL_BASE  = 5400,   // 5400..5599 删第 i 条
    IDM_QUICK_REN_BASE  = 5800,   // 5800..5999 改第 i 条的名字
    IDM_QUICK_PICK_FILE = 5700,
    IDM_QUICK_PICK_DIR  = 5701
};

static const int kOpacities[] = { 35, 50, 65, 80, 90, 100 };
static const int kOpacityCount = 6;

// ------------------------------------------------------------------ ini
static bool FileExists(const wchar_t* path)
{
    DWORD attr = GetFileAttributesW(path);
    return attr != INVALID_FILE_ATTRIBUTES;
}

// ini 是否本来就存在（决定要不要搬 Electron 的 config.json）
static bool s_iniExisted = false;

// 2.0 及更早的版本叫 FloatClock，配置可能在 exe 同目录或 %APPDATA%\FloatClock 里。
// 新 ini 不存在时复制一份过来，老用户的位置/主题/尺寸不至于丢。
static void MigrateLegacyIni(const wchar_t* exeDir, const wchar_t* target)
{
    if (FileExists(target)) return;

    wchar_t legacy[MAX_PATH];
    _snwprintf(legacy, MAX_PATH, L"%s\\floatclock.ini", exeDir);
    legacy[MAX_PATH - 1] = L'\0';

    if (!FileExists(legacy))
    {
        wchar_t appdata[MAX_PATH] = { 0 };
        GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH);
        _snwprintf(legacy, MAX_PATH, L"%s\\FloatClock\\floatclock.ini", appdata);
        legacy[MAX_PATH - 1] = L'\0';
    }
    if (!FileExists(legacy)) return;
    CopyFileW(legacy, target, FALSE);
}

static void ResolveIniPath()
{
    wchar_t exe[MAX_PATH] = { 0 };
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    wchar_t* slash = wcsrchr(exe, L'\\');
    if (slash) *slash = L'\0';

    wchar_t candidate[MAX_PATH];
    _snwprintf(candidate, MAX_PATH, L"%s\\asaninfo.ini", exe);
    candidate[MAX_PATH - 1] = L'\0';
    MigrateLegacyIni(exe, candidate);

    // 必须在 OPEN_ALWAYS 之前取，否则文件已被自己创建，永远判定为「已存在」
    s_iniExisted = FileExists(candidate);

    HANDLE h = CreateFileW(candidate, GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                           OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h != INVALID_HANDLE_VALUE)
    {
        CloseHandle(h);
        lstrcpynW(g_ini, candidate, MAX_PATH);
        return;
    }

    wchar_t appdata[MAX_PATH] = { 0 };
    GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH);
    wchar_t dir[MAX_PATH];
    _snwprintf(dir, MAX_PATH, L"%s\\AsanInfo", appdata);
    dir[MAX_PATH - 1] = L'\0';
    CreateDirectoryW(dir, nullptr);
    _snwprintf(g_ini, MAX_PATH, L"%s\\asaninfo.ini", dir);
    g_ini[MAX_PATH - 1] = L'\0';
    MigrateLegacyIni(exe, g_ini);
}

static int IniInt(const wchar_t* key, int def)
{
    wchar_t buf[64] = { 0 };
    GetPrivateProfileStringW(L"settings", key, L"", buf, 64, g_ini);
    if (!buf[0]) return def;
    return _wtoi(buf);
}

static void IniSet(const wchar_t* key, int value)
{
    wchar_t buf[32];
    _snwprintf(buf, 32, L"%d", value);
    buf[31] = L'\0';
    WritePrivateProfileStringW(L"settings", key, buf, g_ini);
}

// 字符串配置（路径这类），空值就把键删掉，ini 不会越长越乱
static std::wstring IniStr(const wchar_t* key, const wchar_t* def)
{
    wchar_t buf[MAX_PATH * 2] = { 0 };
    GetPrivateProfileStringW(L"settings", key, def ? def : L"", buf, MAX_PATH * 2, g_ini);
    return buf;
}

static void IniSetStr(const wchar_t* key, const std::wstring& value)
{
    WritePrivateProfileStringW(L"settings", key, value.empty() ? nullptr : value.c_str(), g_ini);
}

// 首次运行时尝试搬一份 Electron 版的 config.json，避免位置/主题突变
static void ImportLegacyConfig()
{
    wchar_t appdata[MAX_PATH] = { 0 };
    GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH);
    std::wstring path = std::wstring(appdata) + L"\\FloatClock\\config.json";
    if (!FileExists(path.c_str())) return;

    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;

    char buf[4096] = { 0 };
    DWORD read = 0;
    ReadFile(h, buf, sizeof(buf) - 1, &read, nullptr);
    CloseHandle(h);

    JsonValue root;
    if (!JsonParse(Utf8ToWide(std::string(buf, read)), &root) || root.type != JsonValue::Obj) return;

    if (const JsonValue* v = root.Get(L"alwaysOnTop"))
    {
        if (v->type == JsonValue::Bool) g_cfg.topMost = v->b;
    }
    if (const JsonValue* v = root.Get(L"clickThrough"))
    {
        if (v->type == JsonValue::Bool) g_cfg.clickThrough = v->b;
    }
    if (const JsonValue* v = root.Get(L"collapsed"))
    {
        if (v->type == JsonValue::Bool) g_cfg.collapsed = v->b;
    }
    if (const JsonValue* v = root.Get(L"autoStart"))
    {
        if (v->type == JsonValue::Bool) g_cfg.autoStart = v->b ? 1 : 0;
    }
    if (const JsonValue* v = root.Get(L"theme"))
    {
        if (v->type == JsonValue::Str && v->str == L"light") g_cfg.theme = 1;
    }
    if (const JsonValue* v = root.Get(L"opacity"))
    {
        if (v->type == JsonValue::Num)
        {
            double p = v->num * 100.0;
            if (p >= 20.0 && p <= 100.0) g_cfg.opacity = (int)(p + 0.5);
        }
    }
    if (const JsonValue* v = root.Get(L"x"))
    {
        if (v->type == JsonValue::Num) g_cfg.x = (int)v->num;
    }
    if (const JsonValue* v = root.Get(L"y"))
    {
        if (v->type == JsonValue::Num) g_cfg.y = (int)v->num;
    }
}

static void MigrateLegacyAutoStart();

void LoadConfigNow()
{
    ResolveIniPath();
    MigrateLegacyAutoStart();
    bool fresh = !s_iniExisted;

    g_cfg.topMost      = IniInt(L"TopMost", 1) != 0;
    g_cfg.clickThrough = IniInt(L"ClickThrough", 0) != 0;
    g_cfg.collapsed    = IniInt(L"Collapsed", 0) != 0;
    g_cfg.theme        = IniInt(L"Theme", 0);
    g_cfg.opacity      = IniInt(L"Opacity", 92);
    g_cfg.autoStart    = IniInt(L"AutoStart", 0);
    g_cfg.x            = IniInt(L"X", INT_MIN);
    g_cfg.y            = IniInt(L"Y", INT_MIN);
    g_cfg.miniX        = IniInt(L"MiniX", INT_MIN);
    g_cfg.miniY        = IniInt(L"MiniY", INT_MIN);
    g_cfg.shotKey      = IniInt(L"ShotKey", 1) != 0 ? 1 : 0;
    g_cfg.floatDrift   = IniInt(L"FloatDrift", 1) != 0 ? 1 : 0;
    g_cfg.floatFade    = IniInt(L"FloatFade", 1) != 0 ? 1 : 0;

    // 老配置只有一个位置：折叠态先沿用原来那个点，免得升级后胶囊自己跳走
    if ((g_cfg.miniX == INT_MIN || g_cfg.miniY == INT_MIN) &&
        g_cfg.x != INT_MIN && g_cfg.y != INT_MIN)
    {
        g_cfg.miniX = g_cfg.x;
        g_cfg.miniY = g_cfg.y;
    }
    g_cfg.cardW        = IniInt(L"CardW", (int)kCardW);
    g_cfg.cardH        = IniInt(L"CardH", (int)kCardH);
    g_cfg.sideW        = IniInt(L"SideW", (int)kSideW);
    g_cfg.jzExe        = IniStr(L"JzExe", L"");
    g_cfg.execCmd      = IniStr(L"ExecCmd", L"");
    g_cfg.toolsDir     = IniStr(L"ToolsDir", L"");
    g_cfg.castExe      = IniStr(L"CastExe", L"");
    g_cfg.shellExe     = IniStr(L"ShellExe", L"");
    g_cfg.sshHost      = IniStr(L"SshHost", L"");

    if (fresh)
    {
        ImportLegacyConfig();
        SaveConfigNow();
    }

    if (g_cfg.opacity < 25) g_cfg.opacity = 25;
    if (g_cfg.opacity > 100) g_cfg.opacity = 100;
    if (g_cfg.theme != 1) g_cfg.theme = 0;

    // ini 被人手改坏了也别把窗口弄成一条缝
    if (g_cfg.cardW < (int)kCardWMin) g_cfg.cardW = (int)kCardWMin;
    if (g_cfg.cardW > (int)kCardWMax) g_cfg.cardW = (int)kCardWMax;
    if (g_cfg.cardH < (int)kCardHMin) g_cfg.cardH = (int)kCardHMin;
    if (g_cfg.cardH > (int)kCardHMax) g_cfg.cardH = (int)kCardHMax;
    if (g_cfg.sideW < (int)kSideWMin) g_cfg.sideW = (int)kSideWMin;
    if (g_cfg.sideW > g_cfg.cardW - (int)kContentMinW)
        g_cfg.sideW = g_cfg.cardW - (int)kContentMinW;
}

void SaveConfigNow()
{
    IniSet(L"TopMost", g_cfg.topMost ? 1 : 0);
    IniSet(L"ClickThrough", g_cfg.clickThrough ? 1 : 0);
    IniSet(L"Collapsed", g_cfg.collapsed ? 1 : 0);
    IniSet(L"Theme", g_cfg.theme);
    IniSet(L"Opacity", g_cfg.opacity);
    IniSet(L"AutoStart", g_cfg.autoStart);
    IniSet(L"X", g_cfg.x);
    IniSet(L"Y", g_cfg.y);
    IniSet(L"MiniX", g_cfg.miniX);
    IniSet(L"MiniY", g_cfg.miniY);
    IniSet(L"ShotKey", g_cfg.shotKey);
    IniSet(L"FloatDrift", g_cfg.floatDrift);
    IniSet(L"FloatFade", g_cfg.floatFade);
    IniSet(L"CardW", g_cfg.cardW);
    IniSet(L"CardH", g_cfg.cardH);
    IniSet(L"SideW", g_cfg.sideW);
    IniSetStr(L"JzExe", g_cfg.jzExe);
    IniSetStr(L"ExecCmd", g_cfg.execCmd);
    IniSetStr(L"ToolsDir", g_cfg.toolsDir);
    IniSetStr(L"CastExe", g_cfg.castExe);
    IniSetStr(L"ShellExe", g_cfg.shellExe);
    IniSetStr(L"SshHost", g_cfg.sshHost);
}

// ------------------------------------------------------------------ 自启
static const wchar_t* kRunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const wchar_t* kRunVal = kAppSlug;

// 2.0 之前注册表值叫 FloatClock：启动时挪到新名下，别让「开机自启」悄悄失效
static void MigrateLegacyAutoStart()
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_READ | KEY_SET_VALUE, &key) != ERROR_SUCCESS)
        return;

    wchar_t buf[MAX_PATH * 2] = { 0 };
    DWORD size = sizeof(buf);
    DWORD type = 0;
    bool hasNew = RegQueryValueExW(key, kRunVal, nullptr, &type, (LPBYTE)buf, &size) == ERROR_SUCCESS;
    if (!hasNew)
    {
        size = sizeof(buf);
        if (RegQueryValueExW(key, L"FloatClock", nullptr, &type, (LPBYTE)buf, &size) == ERROR_SUCCESS)
        {
            RegSetValueExW(key, kRunVal, 0, REG_SZ, (const BYTE*)buf, size);
            RegDeleteValueW(key, L"FloatClock");
        }
    }
    RegCloseKey(key);
}

static bool IsAutoStart()
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_READ, &key) != ERROR_SUCCESS) return false;
    wchar_t buf[MAX_PATH * 2] = { 0 };
    DWORD size = sizeof(buf);
    DWORD type = 0;
    LSTATUS st = RegQueryValueExW(key, kRunVal, nullptr, &type, (LPBYTE)buf, &size);
    RegCloseKey(key);
    return st == ERROR_SUCCESS;
}

static void SetAutoStart(bool on)
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) return;
    if (on)
    {
        wchar_t exe[MAX_PATH] = { 0 };
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        std::wstring cmd = L"\"";
        cmd += exe;
        cmd += L"\"";
        RegSetValueExW(key, kRunVal, 0, REG_SZ, (const BYTE*)cmd.c_str(),
                       (DWORD)((cmd.size() + 1) * sizeof(wchar_t)));
    }
    else
    {
        RegDeleteValueW(key, kRunVal);
    }
    RegCloseKey(key);
}

// ------------------------------------------------------------------ 托盘
static bool g_trayAdded = false;

void AddTrayIcon()
{
    NOTIFYICONDATAW nid;
    ZeroMemory(&nid, sizeof(nid));
    nid.cbSize           = sizeof(NOTIFYICONDATAW);
    nid.hWnd             = g_hwnd;
    nid.uID              = 1;
    nid.uFlags           = NIF_ICON | NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP;
    nid.uCallbackMessage = WM_APP + 1;
    nid.uVersion         = NOTIFYICON_VERSION_4;

    HICON icon = (HICON)LoadImageW(g_hInst, MAKEINTRESOURCEW(101), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR);
    if (!icon) icon = (HICON)LoadImageW(g_hInst, MAKEINTRESOURCEW(101), IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR);
    if (!icon) icon = LoadIconW(g_hInst, MAKEINTRESOURCEW(101));
    if (!icon) icon = LoadIconW(nullptr, IDI_APPLICATION);
    nid.hIcon = icon;

    lstrcpynW(nid.szTip, L"阿三信息 · 项目信息", 64);
    Shell_NotifyIconW(NIM_ADD, &nid);
    g_trayAdded = true;
}

void RemoveTrayIcon()
{
    if (!g_trayAdded) return;
    NOTIFYICONDATAW nid;
    ZeroMemory(&nid, sizeof(nid));
    nid.cbSize = sizeof(NOTIFYICONDATAW);
    nid.hWnd   = g_hwnd;
    nid.uID    = 1;
    Shell_NotifyIconW(NIM_DELETE, &nid);
    g_trayAdded = false;
}

// ------------------------------------------------------------------ 折叠 / 布局
static void DefaultPosition(int* x, int* y)
{
    RECT work = { 0, 0, 1440, 900 };
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int w = (int)g_lay.winW, h = (int)g_lay.winH;
    *x = work.right - w - (int)(40 * g_s);
    *y = work.top + (int)(40 * g_s);
    if (*x < work.left) *x = work.left;
    if (*y < work.top)  *y = work.top;
}

void LAYOUT_ApplyToWindow(bool reposition)
{
    RECT old = { 0, 0, 0, 0 };
    if (g_hwnd) GetWindowRect(g_hwnd, &old);

    LayoutCompute();

    if (!g_hwnd) return;

    int x, y;
    if (reposition)
    {
        // 展开卡片和折叠胶囊各存一套坐标：切形态就跳回自己上次待的地方
        int* px = g_cfg.collapsed ? &g_cfg.miniX : &g_cfg.x;
        int* py = g_cfg.collapsed ? &g_cfg.miniY : &g_cfg.y;
        x = *px;
        y = *py;
        if (x == INT_MIN || y == INT_MIN)
        {
            DefaultPosition(&x, &y);
            *px = x;
            *py = y;
        }
        if (g_cfg.collapsed)   // 折叠态带上防烧屏偏移，配置里仍是原始坐标
        {
            x += g_ui.driftDx;
            y += g_ui.driftDy;
        }
    }
    else
    {
        x = old.left;
        y = old.top;
    }

    ReleaseDib();
    SetWindowPos(g_hwnd, g_cfg.topMost ? HWND_TOPMOST : HWND_NOTOPMOST,
                 x, y, (int)g_lay.winW, (int)g_lay.winH,
                 SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    RepaintNow();
}

// ------------------------------------------------------------------ 防烧屏
// 折叠胶囊长时间钉在一个点上，OLED 屏早晚会留下影子。这里两招：
//   1) 每隔一会儿把胶囊挪几个像素，热门像素被摊开，肉眼几乎看不出来；
//   2) 闲置半分钟后把整窗压暗，动一下鼠标立刻恢复。
// 偏移只作用在显示位置，配置里的 MiniX/MiniY 始终是原始坐标，拖走也不会把偏移存进去。
static const int kDriftSeq[8][2] = {
    {  1,  0 }, { -1,  1 }, {  0, -1 }, {  1,  1 },
    { -1, -1 }, {  1, -1 }, { -1,  0 }, {  0,  1 }
};

static int DriftAmp()
{
    int a = (int)(2.0f * g_s + 0.5f);
    if (a < 2) a = 2;
    if (a > 6) a = 6;
    return a;
}

static void CanonicalPos(int* x, int* y)
{
    if (g_cfg.collapsed) { *x = g_cfg.miniX; *y = g_cfg.miniY; }
    else                 { *x = g_cfg.x;     *y = g_cfg.y; }
}

// 测试用：设了 ASANINFO_FLOATLOG=<文件> 就把每次偏移/透明度变化写一行，虚拟桌面里核对用
static const std::wstring& FloatLogPath()
{
    static std::wstring s_path;
    static bool s_done = false;
    if (!s_done)
    {
        s_done = true;
        wchar_t buf[MAX_PATH * 2] = { 0 };
        if (GetEnvironmentVariableW(L"ASANINFO_FLOATLOG", buf, MAX_PATH * 2) > 0) s_path = buf;
    }
    return s_path;
}

static void FloatLogLine(const char* text)
{
    const std::wstring& p = FloatLogPath();
    if (p.empty()) return;
    HANDLE h = CreateFileW(p.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr,
                           OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    char line[96];
    int n = _snprintf(line, sizeof(line) - 3, "%lu %s\r\n", (unsigned long)GetTickCount(), text);
    if (n < 0) n = 0;
    if (n > (int)sizeof(line) - 3) n = (int)sizeof(line) - 3;
    DWORD wrote = 0;
    WriteFile(h, line, (DWORD)n, &wrote, nullptr);
    CloseHandle(h);
}

void LAYOUT_ApplyDrift()
{
    if (!g_hwnd) return;
    int x = 0, y = 0;
    CanonicalPos(&x, &y);
    if (x == INT_MIN || y == INT_MIN) return;
    if (g_cfg.collapsed) { x += g_ui.driftDx; y += g_ui.driftDy; }
    SetWindowPos(g_hwnd, nullptr, x, y, 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
}

void FloatResetDrift()
{
    g_ui.driftDx   = 0;
    g_ui.driftDy   = 0;
    g_ui.driftStep = 0;
    LAYOUT_ApplyDrift();
}

void FloatActivity()
{
    g_ui.lastAct = GetTickCount();
    if (g_ui.winAlpha != 255)
    {
        g_ui.winAlpha = 255;
        FloatLogLine("alpha=255 (activity)");
        if (g_hwnd) RepaintNow();
    }
}

void FloatTick()
{
    if (!g_hwnd) return;
    const DWORD now = GetTickCount();
    if (g_ui.lastAct == 0) g_ui.lastAct = now;

    // 1) 闲置淡出：只压折叠胶囊；展开的卡片正在用，不动它。
    //    穿透模式下收不到鼠标消息，没法靠「鼠标进来」恢复，所以那边不淡
    int target = 255;
    if (g_cfg.floatFade && g_cfg.collapsed && !g_cfg.clickThrough &&
        !g_ui.dragging && !g_ui.resizing &&
        (DWORD)(now - g_ui.lastAct) > 30000)
        target = 70;

    if (g_ui.winAlpha != target)
    {
        int a = g_ui.winAlpha;
        if (a < target) { a += 24; if (a > target) a = target; }
        else            { a -= 24; if (a < target) a = target; }
        g_ui.winAlpha = a;
        {
            char line[32];
            _snprintf(line, sizeof(line), "alpha=%d", a);
            line[sizeof(line) - 1] = '\0';
            FloatLogLine(line);
        }
        RepaintNow();
    }

    // 2) 微移：只在折叠态、没人拖、指针不压在上面时挪
    bool canDrift = g_cfg.floatDrift && g_cfg.collapsed && !g_ui.dragging && !g_ui.resizing;
    if (canDrift)
    {
        POINT pt = { 0, 0 };
        GetCursorPos(&pt);
        RECT rc = { 0, 0, 0, 0 };
        GetWindowRect(g_hwnd, &rc);
        InflateRect(&rc, 8, 8);
        if (PtInRect(&rc, pt)) canDrift = false;
    }

    if (!canDrift)
    {
        if (g_ui.driftDx != 0 || g_ui.driftDy != 0) FloatResetDrift();
        g_ui.driftNext = now + 45000;
        return;
    }

    if (g_ui.driftNext == 0) { g_ui.driftNext = now + 45000; return; }
    if ((int)(now - g_ui.driftNext) < 0) return;

    const int* d = kDriftSeq[g_ui.driftStep % 8];
    ++g_ui.driftStep;
    if (g_ui.driftStep >= 64) g_ui.driftStep = 0;
    const int amp = DriftAmp();
    g_ui.driftDx   = d[0] * amp;
    g_ui.driftDy   = d[1] * amp;
    g_ui.driftNext = now + 45000;
    LAYOUT_ApplyDrift();
    {
        char line[48];
        _snprintf(line, sizeof(line), "drift=%d,%d step=%d", g_ui.driftDx, g_ui.driftDy, g_ui.driftStep);
        line[sizeof(line) - 1] = '\0';
        FloatLogLine(line);
    }
}

// 改窗口大小：宽高（DIP）+ 左上角（物理像素）。拖左边/上边时调用方自己算好新坐标，
// 这样对面那条边在原地不动
void LAYOUT_SetCardSize(int cardW, int cardH, int winX, int winY)
{
    if (cardW < (int)kCardWMin) cardW = (int)kCardWMin;
    if (cardW > (int)kCardWMax) cardW = (int)kCardWMax;
    if (cardH < (int)kCardHMin) cardH = (int)kCardHMin;
    if (cardH > (int)kCardHMax) cardH = (int)kCardHMax;

    g_cfg.cardW = cardW;
    g_cfg.cardH = cardH;
    if (g_cfg.sideW > g_cfg.cardW - (int)kContentMinW)
        g_cfg.sideW = g_cfg.cardW - (int)kContentMinW;

    LayoutCompute();
    SetWindowPos(g_hwnd, nullptr, winX, winY, (int)g_lay.winW, (int)g_lay.winH,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    g_cfg.x = winX;
    g_cfg.y = winY;
    RepaintAsync();
}

// 只改左栏宽：窗口尺寸不变，正文重新折行
void LAYOUT_SetSideW(int sideW)
{
    if (sideW < (int)kSideWMin) sideW = (int)kSideWMin;
    if (sideW > g_cfg.cardW - (int)kContentMinW) sideW = g_cfg.cardW - (int)kContentMinW;
    if (sideW == g_cfg.sideW) return;

    g_cfg.sideW = sideW;
    LayoutCompute();
    RepaintAsync();
}

void ToggleCollapsed(bool collapsed)
{
    if (g_cfg.collapsed == collapsed) return;
    g_cfg.collapsed = collapsed;
    g_ui.driftDx = 0;
    g_ui.driftDy = 0;
    g_ui.driftStep = 0;
    g_ui.driftNext = 0;
    LAYOUT_ApplyToWindow(true);    // 换形态就换到该形态自己的坐标
    FloatActivity();               // 刚折叠完别立刻淡下去
    SaveConfigNow();
}

// ------------------------------------------------------------------ 窗口菜单
static void TryEnableDarkMenus()
{
    HMODULE ux = LoadLibraryW(L"uxtheme.dll");
    if (!ux) return;
    typedef int (WINAPI *SetPreferredAppModeFn)(int);
    SetPreferredAppModeFn setMode = (SetPreferredAppModeFn)GetProcAddress(ux, MAKEINTRESOURCEA(135));
    if (setMode) setMode(g_cfg.theme == 1 ? 3 : 2);   // 3 = AllowDark, 2 = ForceDark
    typedef void (WINAPI *FlushMenuThemesFn)();
    FlushMenuThemesFn flush = (FlushMenuThemesFn)GetProcAddress(ux, MAKEINTRESOURCEA(136));
    if (flush) flush();
}

static void DoExportImpl(bool all)
{
    StoreSyncActiveText();   // 导出前把编辑器里的最新内容并进数据
    if (all)
    {
        wchar_t stamp[64];
        GetStamp(stamp, 64);
        std::wstring name = L"asaninfo-";
        for (const wchar_t* p = stamp; *p; ++p)
        {
            if (*p == L':' || *p == L' ') name += L'-';
            else                          name += *p;
        }
        if (ExportTextDialog(name + L".txt", AllToText()))
        {
            UiSetToast(L"已导出全部项目");
        }
    }
    else
    {
        Project* p = ActiveProject();
        if (!p) return;
        if (ExportTextDialog(SafeFileName(p->name) + L".txt", ProjectToText(*p)))
        {
            UiSetToast(L"已导出 " + SafeFileName(p->name) + L".txt");
        }
    }
}

void DoExport(bool all)
{
    DoExportImpl(all);
}

void ShowWindowMenu()
{
    HMENU menu = CreatePopupMenu();
    if (!menu) return;

    AppendMenuW(menu, MF_STRING | (g_cfg.topMost ? MF_CHECKED : 0), IDM_TOPMOST, L"始终置顶");
    AppendMenuW(menu, MF_STRING | (g_cfg.clickThrough ? MF_CHECKED : 0), IDM_THROUGH, L"鼠标穿透（不挡点击）");
    AppendMenuW(menu, MF_STRING | (g_cfg.collapsed ? MF_CHECKED : 0), IDM_COLLAPSE, L"折叠为小条");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

    AppendMenuW(menu, MF_STRING, IDM_SHOT, L"截屏（F10）");
    AppendMenuW(menu, MF_STRING | (g_cfg.shotKey ? MF_CHECKED : 0), IDM_SHOT_KEY,
                L"F10 全局截屏（任何窗口下都生效）");

    HMENU burn = CreatePopupMenu();
    AppendMenuW(burn, MF_STRING | (g_cfg.floatDrift ? MF_CHECKED : 0), IDM_FLOAT_DRIFT,
                L"胶囊定时微移几个像素");
    AppendMenuW(burn, MF_STRING | (g_cfg.floatFade ? MF_CHECKED : 0), IDM_FLOAT_FADE,
                L"闲置 30 秒后淡出");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)burn, L"防烧屏（折叠小条）");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

    HMENU theme = CreatePopupMenu();
    AppendMenuW(theme, MF_STRING | (g_cfg.theme == 0 ? MF_CHECKED : 0), IDM_THEME_DARK, L"深色");
    AppendMenuW(theme, MF_STRING | (g_cfg.theme == 1 ? MF_CHECKED : 0), IDM_THEME_LIGHT, L"浅色");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)theme, L"配色");

    HMENU opa = CreatePopupMenu();
    for (int i = 0; i < kOpacityCount; ++i)
    {
        wchar_t label[16];
        _snwprintf(label, 16, L"%d%%", kOpacities[i]);
        label[15] = L'\0';
        AppendMenuW(opa, MF_STRING | (g_cfg.opacity == kOpacities[i] ? MF_CHECKED : 0),
                    IDM_OPA_BASE + i, label);
    }
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)opa, L"不透明度");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

    {
        wchar_t histLabel[256];
        _snwprintf(histLabel, 256, L"修改历史…（%lld KB）", (long long)(HistoryBytesTotal() / 1024));
        histLabel[255] = L'\0';
        AppendMenuW(menu, MF_STRING, IDM_HISTORY, histLabel);
    }
    AppendMenuW(menu, MF_STRING, IDM_HISTORY_CLEAR, L"清空本页历史");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

    AppendMenuW(menu, MF_STRING | (AccViewOn() ? MF_CHECKED : 0), IDM_ACCOUNTS,
                L"账号（本项目）");
    AppendMenuW(menu, MF_STRING, IDM_ACC_EXEC_CMD, L"设置账号执行命令…");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

    // 外部工具：两个都是独立 exe，主程序只负责拉起，不占自己内存
    {
        HMENU tools = CreatePopupMenu();

        std::wstring castLabel = L"阿三投屏（电脑端）";
        {
            std::wstring exe;
            if (!ToolExe(kToolCast, &exe)) castLabel += L"　—　未安装";
        }
        AppendMenuW(tools, MF_STRING, IDM_TOOL_CAST, castLabel.c_str());
        AppendMenuW(tools, MF_STRING | MF_GRAYED, 0, L"手机端：华为应用市场搜「阿三投屏」");

        std::wstring shellLabel = L"SSH 终端（asanshell）";
        {
            Account* a = AccAt(AccSelectedIndex());
            if (a && !a->account.empty()) shellLabel += L"：" + a->account;
            else                          shellLabel += L"：未选账号";
        }
        AppendMenuW(tools, MF_STRING, IDM_TOOL_SHELL, shellLabel.c_str());
        AppendMenuW(tools, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(tools, MF_STRING, IDM_TOOL_PIN, L"把这两个工具加到本项目快捷方式");
        AppendMenuW(tools, MF_STRING, IDM_TOOL_DIR, L"打开工具目录…");

        AppendMenuW(menu, MF_POPUP, (UINT_PTR)tools, L"工具（独立进程）");
        AppendMenuW(menu, MF_STRING, IDM_SYNC_MOBILE, L"手机同步（二维码）…");
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

    HMENU data = CreatePopupMenu();
    {
        wchar_t pathLabel[MAX_PATH + 16];
        _snwprintf(pathLabel, MAX_PATH + 16, L"当前位置：%s", StoreDir().c_str());
        pathLabel[MAX_PATH + 15] = L'\0';
        AppendMenuW(data, MF_STRING | MF_GRAYED, 0, pathLabel);
    }
    AppendMenuW(data, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(data, MF_STRING, IDM_DATADIR, L"更改位置…");
    AppendMenuW(data, MF_STRING, IDM_DATADIR_OPEN, L"在资源管理器中打开");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)data, L"数据目录");

    AppendMenuW(menu, MF_STRING, IDM_EXPORT_ONE, L"导出当前项目为 txt");
    AppendMenuW(menu, MF_STRING, IDM_EXPORT_ALL, L"导出全部项目");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_RESET, L"回到右上角");
    AppendMenuW(menu, MF_STRING, IDM_RESIZE_RESET, L"恢复默认尺寸");
    AppendMenuW(menu, MF_STRING | (IsAutoStart() ? MF_CHECKED : 0), IDM_AUTOSTART, L"开机自动启动");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_EXIT, L"退出");

    POINT pt;
    GetCursorPos(&pt);
    SetForegroundWindow(g_hwnd);
    UINT cmd = TrackPopupMenuEx(menu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RIGHTBUTTON | TPM_RETURNCMD,
                                pt.x, pt.y, g_hwnd, nullptr);
    DestroyMenu(menu);
    PostMessageW(g_hwnd, WM_NULL, 0, 0);

    if (cmd >= IDM_OPA_BASE && cmd < IDM_OPA_BASE + kOpacityCount)
    {
        g_cfg.opacity = kOpacities[cmd - IDM_OPA_BASE];
        SaveConfigNow();
        RepaintNow();
        return;
    }

    switch (cmd)
    {
    case IDM_TOPMOST:
        g_cfg.topMost = !g_cfg.topMost;
        SetWindowPos(g_hwnd, g_cfg.topMost ? HWND_TOPMOST : HWND_NOTOPMOST,
                     0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        SaveConfigNow();
        break;
    case IDM_THROUGH:
        g_cfg.clickThrough = !g_cfg.clickThrough;
        ApplyClickThrough();
        SaveConfigNow();
        break;
    case IDM_COLLAPSE:
        ToggleCollapsed(!g_cfg.collapsed);
        break;
    case IDM_SHOT:
        ShotTake();
        break;
    case IDM_SHOT_KEY:
        g_cfg.shotKey = g_cfg.shotKey ? 0 : 1;
        if (g_cfg.shotKey)
        {
            bool ok = ShotHotkeyRegister(g_hwnd);
            UiSetToast(ok ? L"F10 截屏已开启" : L"F10 注册失败：可能被别的程序占用了");
        }
        else
        {
            ShotHotkeyUnregister(g_hwnd);
            UiSetToast(L"F10 截屏已关闭");
        }
        SaveConfigNow();
        RepaintNow();
        break;
    case IDM_FLOAT_DRIFT:
        g_cfg.floatDrift = g_cfg.floatDrift ? 0 : 1;
        if (!g_cfg.floatDrift) FloatResetDrift();
        else                   g_ui.driftNext = 0;
        SaveConfigNow();
        UiSetToast(g_cfg.floatDrift ? L"胶囊微移已开启（约 45 秒挪一次）" : L"胶囊微移已关闭");
        break;
    case IDM_FLOAT_FADE:
        g_cfg.floatFade = g_cfg.floatFade ? 0 : 1;
        FloatActivity();
        SaveConfigNow();
        UiSetToast(g_cfg.floatFade ? L"闲置淡出已开启（30 秒后变淡）" : L"闲置淡出已关闭");
        break;
    case IDM_THEME_DARK:
        g_cfg.theme = 0;
        TryEnableDarkMenus();
        SaveConfigNow();
        RepaintNow();
        break;
    case IDM_THEME_LIGHT:
        g_cfg.theme = 1;
        TryEnableDarkMenus();
        SaveConfigNow();
        RepaintNow();
        break;
    case IDM_EXPORT_ONE:
        DoExportImpl(false);
        break;
    case IDM_EXPORT_ALL:
        DoExportImpl(true);
        break;
    case IDM_HISTORY:
        HistoryShowForActive();
        break;
    case IDM_HISTORY_CLEAR:
        HistoryClearForActive();
        break;
    case IDM_ACCOUNTS:
        AccViewSet(!AccViewOn());
        RepaintNow();
        break;
    case IDM_ACC_EXEC_CMD:
        AccViewOpenExecCmd();
        break;
    case IDM_TOOL_CAST:
        ToolRunCast();
        break;
    case IDM_TOOL_SHELL:
        ToolRunShell();
        break;
    case IDM_TOOL_PIN:
        ToolPinToProject();
        RepaintNow();
        break;
    case IDM_TOOL_DIR:
        ToolOpenDir();
        break;
    case IDM_SYNC_MOBILE:
        StoreSyncActiveText();
        StoreSaveNow();
        SyncOpenWindow();
        break;
    case IDM_DATADIR:
        if (PickStoreDir())
        {
            // 目录变了，重新读一遍，别让界面和数据对不上
            StoreLoad();
            Project* p = ActiveProject();
            DocSetText(ActivePage() ? ActivePage()->text : L"");
            UiSearchRun();
            if (p) UiSetToast(L"数据已搬到新位置");
            RepaintNow();
        }
        break;
    case IDM_DATADIR_OPEN:
    {
        std::wstring dir = StoreDir();
        ShellExecuteW(g_hwnd, L"open", L"explorer.exe", dir.c_str(), nullptr, SW_SHOWNORMAL);
        break;
    }
    case IDM_RESET:
    {
        int x, y;
        DefaultPosition(&x, &y);
        if (g_cfg.collapsed) { g_cfg.miniX = x; g_cfg.miniY = y; }
        else                 { g_cfg.x = x;     g_cfg.y = y; }
        SetWindowPos(g_hwnd, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        SaveConfigNow();
        break;
    }
    case IDM_RESIZE_RESET:
    {
        // 位置不动，只把卡片和左栏还原成出厂尺寸
        RECT rc;
        GetWindowRect(g_hwnd, &rc);
        g_cfg.sideW = (int)kSideW;
        LAYOUT_SetCardSize((int)kCardW, (int)kCardH, rc.left, rc.top);
        SaveConfigNow();
        UiSetToast(L"尺寸已恢复默认");
        break;
    }
    case IDM_AUTOSTART:
        SetAutoStart(!IsAutoStart());
        g_cfg.autoStart = IsAutoStart() ? 1 : 0;
        SaveConfigNow();
        break;
    case IDM_EXIT:
        DestroyWindow(g_hwnd);
        break;
    default:
        break;
    }
}

// ------------------------------------------------------------------ 编辑器右键菜单
static void ParagraphText(int line, std::wstring* out)
{
    int f = 0, l = 0;
    out->clear();
    if (!DocParagraphRange(line, &f, &l)) return;
    for (int i = f; i <= l; ++i)
    {
        if (i > f) *out += L'\n';
        *out += g_doc.lines[i];
    }
}

static void CopyToClipboard(const std::wstring& text)
{
    if (text.empty()) return;
    if (!OpenClipboard(g_hwnd)) return;
    EmptyClipboard();
    size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (mem)
    {
        void* dst = GlobalLock(mem);
        if (dst)
        {
            memcpy(dst, text.c_str(), bytes);
            GlobalUnlock(mem);
            SetClipboardData(CF_UNICODETEXT, mem);
        }
        else
        {
            GlobalFree(mem);
        }
    }
    CloseClipboard();
}

void ShowEditorMenu(float x, float y)
{
    int line = 0;
    size_t pos = DocPosAtPoint(x - g_lay.textArea.left,
                               y - g_lay.textArea.top, &line);
    g_doc.caret = pos;

    std::wstring selected = DocSelectedText();
    std::wstring lineText = (line >= 0 && line < (int)g_doc.lines.size()) ? g_doc.lines[line] : L"";
    std::wstring para;
    ParagraphText(line, &para);

    // 链接：取该行里第一个 http(s) 地址
    std::wstring link;
    size_t p = lineText.find(L"http://");
    if (p == std::wstring::npos) p = lineText.find(L"https://");
    if (p != std::wstring::npos)
    {
        size_t e = p;
        while (e < lineText.size() && !iswspace((wint_t)lineText[e]) &&
               lineText[e] != L'"' && lineText[e] != L'\'' && lineText[e] != L'<')
        {
            ++e;
        }
        link = lineText.substr(p, e - p);
    }

    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING | (selected.empty() ? MF_GRAYED : 0), IDM_ED_COPY_SEL, L"复制选中");
    AppendMenuW(menu, MF_STRING | (TrimStr(lineText).empty() ? MF_GRAYED : 0), IDM_ED_COPY_LINE, L"复制本行");
    AppendMenuW(menu, MF_STRING | (TrimStr(para).empty() ? MF_GRAYED : 0), IDM_ED_COPY_PARA, L"复制本段");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (link.empty() ? MF_GRAYED : 0), IDM_ED_OPEN_LINK, L"打开链接");
    AppendMenuW(menu, MF_STRING | (lineText.empty() ? MF_GRAYED : 0), IDM_ED_SEL_LINE, L"选中整行");
    AppendMenuW(menu, MF_STRING | (TrimStr(para).empty() ? MF_GRAYED : 0), IDM_ED_SEL_PARA, L"选中整段");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_ED_SEL_ALL, L"全选");

    POINT pt;
    GetCursorPos(&pt);
    SetForegroundWindow(g_hwnd);
    UINT cmd = TrackPopupMenuEx(menu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RIGHTBUTTON | TPM_RETURNCMD,
                                pt.x, pt.y, g_hwnd, nullptr);
    DestroyMenu(menu);
    PostMessageW(g_hwnd, WM_NULL, 0, 0);

    switch (cmd)
    {
    case IDM_ED_COPY_SEL:
        CopyToClipboard(selected);
        UiSetToast(L"已复制选中");
        break;
    case IDM_ED_COPY_LINE:
        CopyToClipboard(lineText);
        UiSetToast(L"已复制本行");
        break;
    case IDM_ED_COPY_PARA:
        CopyToClipboard(para);
        UiSetToast(L"已复制本段");
        break;
    case IDM_ED_OPEN_LINK:
        if (!link.empty()) ShellExecuteW(nullptr, L"open", link.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        break;
    case IDM_ED_SEL_LINE:
        DocSelectLine(line);
        break;
    case IDM_ED_SEL_PARA:
        DocSelectParagraph(line);
        break;
    case IDM_ED_SEL_ALL:
        g_ui.focus = kFocusEditor;
        DocSelectAll();
        break;
    default:
        break;
    }
    RepaintNow();
}

// ------------------------------------------------------------------ 页签右键菜单
static UINT TrackMenuAtCursor(HMENU menu)
{
    POINT pt;
    GetCursorPos(&pt);
    SetForegroundWindow(g_hwnd);
    UINT cmd = TrackPopupMenuEx(menu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RIGHTBUTTON | TPM_RETURNCMD,
                                pt.x, pt.y, g_hwnd, nullptr);
    DestroyMenu(menu);
    PostMessageW(g_hwnd, WM_NULL, 0, 0);
    return cmd;
}

void ShowPageMenu(int tabIndex)
{
    Project* p = ActiveProject();
    if (!p || tabIndex < 0 || tabIndex >= (int)g_lay.pageIds.size()) return;

    std::wstring pageId = g_lay.pageIds[(size_t)tabIndex];
    DocPage* page = FindPage(p, pageId);
    if (!page) return;

    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, IDM_PAGE_NEW, L"新建页");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_PAGE_RENAME, L"重命名本页");
    AppendMenuW(menu, MF_STRING | (p->pages.size() <= 1 ? MF_GRAYED : 0), IDM_PAGE_DELETE, L"删除本页");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (tabIndex == 0 ? MF_GRAYED : 0), IDM_PAGE_LEFT, L"左移");
    AppendMenuW(menu, MF_STRING | (tabIndex + 1 >= (int)p->pages.size() ? MF_GRAYED : 0),
                IDM_PAGE_RIGHT, L"右移");

    switch (TrackMenuAtCursor(menu))
    {
    case IDM_PAGE_NEW:
        StoreAddPage();
        break;
    case IDM_PAGE_RENAME:
    {
        if (g_store.activePageId != page->id) StoreSelectPage(page->id);
        DocPage* now = ActivePage();
        g_pageEdit.text   = now ? now->name : L"";
        g_pageEdit.caret  = (int)g_pageEdit.text.size();
        g_pageEdit.active = true;
        g_ui.focus        = kFocusPageName;
        RepaintNow();
        break;
    }
    case IDM_PAGE_DELETE:
        StoreDeletePage(page->id);
        break;
    case IDM_PAGE_LEFT:
        StoreMovePage(page->id, -1);
        break;
    case IDM_PAGE_RIGHT:
        StoreMovePage(page->id, 1);
        break;
    default:
        break;
    }
}

// ------------------------------------------------------------------ 项目行右键菜单
void ShowProjectMenu(int index)
{
    if (index < 0 || index >= (int)g_store.projects.size()) return;
    std::wstring id = g_store.projects[(size_t)index].id;

    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, IDM_PROJ_RENAME, L"重命名");
    AppendMenuW(menu, MF_STRING, IDM_PROJ_DUP, L"复制为副本");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (index == 0 ? MF_GRAYED : 0), IDM_PROJ_UP, L"上移");
    AppendMenuW(menu, MF_STRING | (index + 1 >= (int)g_store.projects.size() ? MF_GRAYED : 0),
                IDM_PROJ_DOWN, L"下移");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (g_store.projects.size() <= 1 ? MF_GRAYED : 0),
                IDM_PROJ_DELETE, L"删除项目");

    switch (TrackMenuAtCursor(menu))
    {
    case IDM_PROJ_RENAME:
    {
        if (g_store.activeId != id) StoreSelect(id);
        g_nameEdit.text   = ActiveNameOr(L"");
        g_nameEdit.caret  = (int)g_nameEdit.text.size();
        g_nameEdit.active = true;
        g_ui.focus        = kFocusName;
        RepaintNow();
        break;
    }
    case IDM_PROJ_DUP:
        StoreDuplicateProject(id);
        break;
    case IDM_PROJ_UP:
        StoreMoveProject(index, index - 1);
        break;
    case IDM_PROJ_DOWN:
        StoreMoveProject(index, index + 2);
        break;
    case IDM_PROJ_DELETE:
        StoreDeleteProject(id);
        break;
    default:
        break;
    }
}

// ------------------------------------------------------------------ 项目快捷方式
static std::vector<Shortcut> g_quickCand;   // 菜单里"常用"的候选，命令回来时按下标取

static bool PathIsDir(const std::wstring& p)
{
    DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

static bool PathExists(const std::wstring& p)
{
    return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES;
}

// 目录里找现成的启动器：先批处理，再"只有一个 exe 就用它"
static bool FindLauncherInDir(const std::wstring& dir, std::wstring* out)
{
    const wchar_t* names[] = { L"start.bat", L"run.bat", L"start.cmd",
                               L"run.cmd", L"start.exe", L"launcher.exe" };
    for (const wchar_t* n : names)
    {
        std::wstring f = dir + L"\\" + n;
        if (PathExists(f)) { *out = f; return true; }
    }

    std::wstring pat = dir + L"\\*.exe";
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return false;

    int n = 0;
    std::wstring only;
    do
    {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        ++n;
        only = dir + L"\\" + fd.cFileName;
    } while (FindNextFileW(h, &fd));
    FindClose(h);

    if (n != 1) return false;
    *out = only;
    return true;
}

void ShortcutRun(const Shortcut& sc)
{
    std::wstring t = TrimStr(sc.target);
    if (t.empty()) { UiSetToast(L"这条快捷方式是空的"); return; }

    const bool isUrl = t.find(L"://") != std::wstring::npos;
    const bool isDir = !isUrl && PathIsDir(t);

    if (!isUrl && !PathExists(t))
    {
        UiSetToast(L"路径不存在：" + t);
        return;
    }

    std::wstring file = t, params, workDir;
    if (isUrl)
    {
        // 网址直接交给默认浏览器
    }
    else if (isDir)
    {
        std::wstring launcher;
        if (FindLauncherInDir(t, &launcher)) { file = launcher; workDir = t; }
        else { file = L"explorer.exe"; params = L"\"" + t + L"\""; }
    }
    else
    {
        size_t slash = t.find_last_of(L"\\/");
        if (slash != std::wstring::npos && slash > 2) workDir = t.substr(0, slash);
    }

    HINSTANCE h = ShellExecuteW(g_hwnd, L"open", file.c_str(),
                                params.empty() ? nullptr : params.c_str(),
                                workDir.empty() ? nullptr : workDir.c_str(),
                                SW_SHOWNORMAL);
    if ((INT_PTR)h <= 32)
    {
        UiSetToast(L"启动失败：" + file);
        return;
    }
    UiSetToast(L"已启动：" + sc.name);
}

static void AddProbe(std::vector<Shortcut>* out, const wchar_t* name, const std::wstring& pattern, int kind)
{
    // pattern 支持 * 通配，命中就加；同一 target 不重复
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;

    std::wstring dir = pattern.substr(0, pattern.find_last_of(L"\\/"));
    do
    {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        std::wstring full = dir + L"\\" + fd.cFileName;
        bool has = false;
        for (const Shortcut& s : *out)
            if (_wcsicmp(s.target.c_str(), full.c_str()) == 0) { has = true; break; }
        if (has) continue;
        Shortcut s;
        s.kind   = kind;
        s.target = full;
        s.name   = name && name[0] ? name : fd.cFileName;
        out->push_back(std::move(s));
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

static std::wstring ExpandEnvStr(const wchar_t* s)
{
    wchar_t buf[MAX_PATH * 2] = { 0 };
    DWORD n = ExpandEnvironmentStringsW(s, buf, MAX_PATH * 2);
    if (n == 0 || n > MAX_PATH * 2) return L"";
    return buf;
}

// 扫常见位置，给"常用快捷方式"凑一桌候选
std::vector<Shortcut> ProbeCommonShortcuts()
{
    std::vector<Shortcut> out;

    struct Spec { const wchar_t* name; const wchar_t* pattern; int kind; };
    static const Spec kSpecs[] = {
        { L"VS Code",    L"%LOCALAPPDATA%\\Programs\\Microsoft VS Code\\Code.exe", 0 },
        { L"VS Code",    L"C:\\Program Files\\Microsoft VS Code\\Code.exe",       0 },
        { L"Cursor",     L"%LOCALAPPDATA%\\Programs\\cursor\\Cursor.exe",         0 },
        { L"IDEA",       L"C:\\Program Files\\JetBrains\\*\\bin\\idea64.exe",      0 },
        { L"PyCharm",    L"C:\\Program Files\\JetBrains\\*\\bin\\pycharm64.exe",   0 },
        { L"WebStorm",   L"C:\\Program Files\\JetBrains\\*\\bin\\webstorm64.exe",  0 },
        { L"Navicat",    L"C:\\Program Files\\PremiumSoft\\Navicat*\\navicat.exe", 0 },
        { L"Navicat",    L"D:\\soft\\Navicat*\\navicat.exe",                       0 },
        { L"Notepad++",  L"C:\\Program Files\\Notepad++\\notepad++.exe",           0 },
        { L"Docker",     L"C:\\Program Files\\Docker\\Docker\\Docker Desktop.exe",  0 },
        { L"Git Bash",   L"C:\\Program Files\\Git\\git-bash.exe",                  0 },
        { L"Xshell",     L"C:\\Program Files (x86)\\NetSarang\\Xshell*\\Xshell.exe", 0 },
        { L"FinalShell", L"C:\\Program Files\\FinalShell\\FinalShell.exe",         0 },
        { L"Everything", L"C:\\Program Files\\Everything\\Everything.exe",        0 },
        { L"HBuilderX",  L"%LOCALAPPDATA%\\Programs\\HBuilderX\\HBuilderX.exe",    0 },
    };
    for (const Spec& sp : kSpecs)
    {
        std::wstring pat = ExpandEnvStr(sp.pattern);
        if (pat.empty()) continue;
        AddProbe(&out, sp.name, pat, sp.kind);
    }

    // D:\soft 下的工具目录（Redis、中间件之类，用户就放在这）
    {
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW(L"D:\\soft\\*", &fd);
        if (h != INVALID_HANDLE_VALUE)
        {
            int guard = 0;
            do
            {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
                if (fd.cFileName[0] == L'.') continue;
                std::wstring full = std::wstring(L"D:\\soft\\") + fd.cFileName;
                Shortcut s;
                s.kind   = 1;
                s.target = full;
                s.name   = fd.cFileName;
                out.push_back(std::move(s));
                if (++guard >= 30) break;
            } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
    }

    return out;
}

static bool PickShortcutFile(std::wstring* out)
{
    wchar_t buf[MAX_PATH * 2] = { 0 };
    OPENFILENAMEW ofn;
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner   = g_hwnd;
    ofn.lpstrFilter = L"程序 (*.exe)\0*.exe\0批处理 (*.bat;*.cmd)\0*.bat;*.cmd\0所有文件\0*.*\0";
    ofn.lpstrFile   = buf;
    ofn.nMaxFile    = MAX_PATH * 2;
    ofn.lpstrTitle  = L"选一个要一键启动的程序";
    ofn.Flags       = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
    if (!GetOpenFileNameW(&ofn)) return false;
    *out = buf;
    return true;
}

static bool PickShortcutDir(std::wstring* out)
{
    BROWSEINFOW bi;
    ZeroMemory(&bi, sizeof(bi));
    bi.hwndOwner = g_hwnd;
    bi.lpszTitle = L"选一个目录（目录里有 start.bat 或唯一的 exe 就直接跑，否则打开资源管理器）";
    bi.ulFlags   = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE | BIF_USENEWUI;

    LPITEMIDLIST pidl = SHBrowseForFolderW(&bi);
    if (!pidl) return false;
    wchar_t path[MAX_PATH] = { 0 };
    bool ok = SHGetPathFromIDListW(pidl, path) != FALSE;
    CoTaskMemFree(pidl);
    if (!ok || !path[0]) return false;
    *out = path;
    return true;
}

static std::wstring NameOfPath(const std::wstring& path)
{
    size_t slash = path.find_last_of(L"\\/");
    std::wstring nm = (slash == std::wstring::npos) ? path : path.substr(slash + 1);
    // 去掉扩展名，看着干净点
    size_t dot = nm.find_last_of(L'.');
    if (dot != std::wstring::npos && dot > 0) nm = nm.substr(0, dot);
    if (nm.empty()) nm = path;
    return nm;
}

void ShowQuickMenu()
{
    Project* p = ActiveProject();
    if (!p) return;

    HMENU menu = CreatePopupMenu();
    if (!menu) return;

    if (!p->shortcuts.empty())
    {
        for (size_t i = 0; i < p->shortcuts.size() && i < 200; ++i)
            AppendMenuW(menu, MF_STRING, IDM_QUICK_RUN_BASE + (UINT)i, p->shortcuts[i].name.c_str());
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    }

    // 候选 = 已存的常用库 + 这次扫到的
    g_quickCand = g_store.common;
    {
        std::vector<Shortcut> probe = ProbeCommonShortcuts();
        for (const Shortcut& s : probe)
        {
            bool has = false;
            for (const Shortcut& c : g_quickCand)
                if (_wcsicmp(c.target.c_str(), s.target.c_str()) == 0) { has = true; break; }
            if (!has) g_quickCand.push_back(s);
        }
    }

    if (!g_quickCand.empty())
    {
        HMENU add = CreatePopupMenu();
        for (size_t i = 0; i < g_quickCand.size() && i < 200; ++i)
            AppendMenuW(add, MF_STRING, IDM_QUICK_ADD_BASE + (UINT)i, g_quickCand[i].name.c_str());
        AppendMenuW(menu, MF_POPUP, (UINT_PTR)add, L"添加：常用快捷方式");
    }
    AppendMenuW(menu, MF_STRING, IDM_QUICK_PICK_FILE, L"添加：选程序/文件…");
    AppendMenuW(menu, MF_STRING, IDM_QUICK_PICK_DIR,  L"添加：选文件夹…");

    if (!p->shortcuts.empty())
    {
        HMENU del = CreatePopupMenu();
        HMENU ren = CreatePopupMenu();
        for (size_t i = 0; i < p->shortcuts.size() && i < 200; ++i)
        {
            AppendMenuW(del, MF_STRING, IDM_QUICK_DEL_BASE + (UINT)i, p->shortcuts[i].name.c_str());
            AppendMenuW(ren, MF_STRING, IDM_QUICK_REN_BASE + (UINT)i, p->shortcuts[i].name.c_str());
        }
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_POPUP, (UINT_PTR)ren, L"重命名快捷方式");
        AppendMenuW(menu, MF_POPUP, (UINT_PTR)del, L"删除快捷方式");
    }

    POINT pt;
    GetCursorPos(&pt);
    SetForegroundWindow(g_hwnd);
    UINT cmd = TrackPopupMenuEx(menu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RIGHTBUTTON | TPM_RETURNCMD,
                                pt.x, pt.y, g_hwnd, nullptr);
    DestroyMenu(menu);
    PostMessageW(g_hwnd, WM_NULL, 0, 0);
    if (!cmd) return;

    Project* cur = ActiveProject();
    if (!cur) return;

    if (cmd >= IDM_QUICK_RUN_BASE && cmd < IDM_QUICK_RUN_BASE + 200)
    {
        size_t i = (size_t)(cmd - IDM_QUICK_RUN_BASE);
        if (i < cur->shortcuts.size()) ShortcutRun(cur->shortcuts[i]);
        return;
    }
    if (cmd >= IDM_QUICK_ADD_BASE && cmd < IDM_QUICK_ADD_BASE + 200)
    {
        size_t i = (size_t)(cmd - IDM_QUICK_ADD_BASE);
        if (i < g_quickCand.size()) StoreAddShortcut(g_quickCand[i]);
        return;
    }
    if (cmd >= IDM_QUICK_DEL_BASE && cmd < IDM_QUICK_DEL_BASE + 200)
    {
        size_t i = (size_t)(cmd - IDM_QUICK_DEL_BASE);
        StoreRemoveShortcut((int)i);
        return;
    }
    if (cmd >= IDM_QUICK_REN_BASE && cmd < IDM_QUICK_REN_BASE + 200)
    {
        StartQuickRename((int)(cmd - IDM_QUICK_REN_BASE));
        return;
    }
    if (cmd == IDM_QUICK_PICK_FILE)
    {
        std::wstring f;
        if (!PickShortcutFile(&f)) return;
        Shortcut s;
        s.target = f;
        s.name   = NameOfPath(f);
        s.kind   = 0;
        StoreAddShortcut(s);
        StartQuickRename((int)cur->shortcuts.size() - 1);   // 加完就能直接改名字
        return;
    }
    if (cmd == IDM_QUICK_PICK_DIR)
    {
        std::wstring d;
        if (!PickShortcutDir(&d)) return;
        Shortcut s;
        s.target = d;
        s.name   = NameOfPath(d);
        s.kind   = 1;
        StoreAddShortcut(s);
        StartQuickRename((int)cur->shortcuts.size() - 1);
        return;
    }
}

// ------------------------------------------------------------------ 快捷方式就地改名
// 不弹系统对话框：直接在页签栏那个芯片上改，回车确认、Esc 取消。
void StartQuickRename(int index)
{
    Project* p = ActiveProject();
    if (!p || index < 0 || index >= (int)p->shortcuts.size()) return;

    g_quickEdit.text     = p->shortcuts[(size_t)index].name;
    g_quickEdit.caret    = (int)g_quickEdit.text.size();
    g_quickEdit.viewFrom = 0;
    g_quickEdit.viewTo   = (int)g_quickEdit.text.size();
    g_quickEdit.active   = true;
    g_quickEditIdx       = index;
    g_ui.focus           = kFocusQuickName;
    RepaintNow();
}