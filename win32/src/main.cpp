// FloatClock - Win32 + Direct2D 透明置顶悬浮时钟
// 依赖：系统 DLL（d2d1 / dwrite / user32 / gdi32 / shell32），无第三方运行时
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <d2d1.h>
#include <d2d1helper.h>
#include <dwrite.h>
#include <cmath>
#include <string>
#include <cwchar>
#include <cstdio>
#include <cstdlib>

// ------------------------------------------------------------------ 常量
#define IDI_APP            101
#define WM_TRAYICON        (WM_APP + 1)
#define WM_APP_SHOW        (WM_APP + 2)
#define WND_CLASS          L"FloatClockWnd"
#define WND_TITLE          L"FloatClock"
#define ID_TRAY            1

enum : UINT {
    IDM_TOPMOST   = 1001,
    IDM_THROUGH   = 1002,
    IDM_SECONDS   = 1003,
    IDM_DATE      = 1004,
    IDM_THEME_DARK  = 1010,
    IDM_THEME_LIGHT = 1011,
    IDM_OPACITY_BASE = 1030,   // 1030..1035 -> 25/40/55/70/85/100
    IDM_SCALE_BASE   = 1050,   // 1050..1053 -> 74/100/135/180
    IDM_RESET     = 1060,
    IDM_AUTOSTART = 1070,
    IDM_EXIT      = 1090
};

static const int   kOpacitySteps[] = { 25, 40, 55, 70, 85, 100 };
static const int   kScaleSteps[]   = { 74, 100, 135, 180 };
static const int   kOpacityCount   = 6;
static const int   kScaleCount     = 4;
static const float kShadowPad      = 26.0f;   // DIP，窗口四周留给阴影的空间

// ------------------------------------------------------------------ 配置
struct Config {
    bool topMost      = true;
    bool showSeconds  = true;
    bool showDate     = true;
    bool clickThrough = false;
    int  opacity      = 72;        // 15..100
    int  scale        = 100;       // 50..300
    int  theme        = 0;         // 0 深色 1 浅色
    int  x            = INT_MIN;
    int  y            = INT_MIN;
};

// ------------------------------------------------------------------ 全局
static HINSTANCE g_hInst = nullptr;
static HWND      g_hwnd  = nullptr;
static UINT      g_taskbarCreated = 0;

static ID2D1Factory*        g_d2d = nullptr;
static IDWriteFactory*      g_dw  = nullptr;
static ID2D1DCRenderTarget* g_rt  = nullptr;
static IDWriteTextFormat*   g_timeFmt = nullptr;
static IDWriteTextFormat*   g_dateFmt = nullptr;

static HDC      g_memDC   = nullptr;
static HBITMAP  g_dib     = nullptr;
static HGDIOBJ  g_oldDib  = nullptr;
static int      g_dibW    = 0;
static int      g_dibH    = 0;

static int   g_dpi = 96;
static float g_s   = 1.0f;        // dpi / 96

static int   g_winW = 400, g_winH = 160;
static float g_cardX = kShadowPad, g_cardY = kShadowPad, g_cardW = 300, g_cardH = 100;
static int   g_timeH = 0, g_dateH = 0;
static RECT  g_cardPx = { 0, 0, 0, 0 };

static bool  g_dragging = false;
static POINT g_dragMouse = { 0, 0 };
static RECT  g_dragWin   = { 0, 0, 0, 0 };

static std::wstring g_timeText, g_dateText;
static int g_lastTick = -1;
static bool g_trayAdded = false;

static Config   g_cfg;
static wchar_t  g_ini[MAX_PATH] = { 0 };

// ------------------------------------------------------------------ 基础工具
static inline float ClampF(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

static void ResolveIniPath()
{
    wchar_t exe[MAX_PATH] = { 0 };
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    wchar_t* slash = wcsrchr(exe, L'\\');
    if (slash) *slash = L'\0';

    wchar_t candidate[MAX_PATH];
    _snwprintf(candidate, MAX_PATH, L"%s\\floatclock.ini", exe);
    candidate[MAX_PATH - 1] = L'\0';

    HANDLE h = CreateFileW(candidate, GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                           OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h != INVALID_HANDLE_VALUE)
    {
        CloseHandle(h);
        lstrcpyW(g_ini, candidate);
        return;
    }

    wchar_t appdata[MAX_PATH] = { 0 };
    GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH);
    wchar_t dir[MAX_PATH];
    _snwprintf(dir, MAX_PATH, L"%s\\FloatClock", appdata);
    dir[MAX_PATH - 1] = L'\0';
    CreateDirectoryW(dir, nullptr);
    _snwprintf(g_ini, MAX_PATH, L"%s\\floatclock.ini", dir);
    g_ini[MAX_PATH - 1] = L'\0';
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

static void LoadConfig()
{
    g_cfg.topMost      = IniInt(L"TopMost", 1) != 0;
    g_cfg.showSeconds  = IniInt(L"ShowSeconds", 1) != 0;
    g_cfg.showDate     = IniInt(L"ShowDate", 1) != 0;
    g_cfg.clickThrough = IniInt(L"ClickThrough", 0) != 0;
    g_cfg.opacity      = IniInt(L"Opacity", 72);
    g_cfg.scale        = IniInt(L"Scale", 100);
    g_cfg.theme        = IniInt(L"Theme", 0);

    g_cfg.opacity = (int)ClampF((float)g_cfg.opacity, 15.0f, 100.0f);
    g_cfg.scale   = (int)ClampF((float)g_cfg.scale, 50.0f, 300.0f);
    if (g_cfg.theme != 1) g_cfg.theme = 0;

    g_cfg.x = IniInt(L"X", INT_MIN);
    g_cfg.y = IniInt(L"Y", INT_MIN);
}

static void SaveConfig()
{
    IniSet(L"TopMost", g_cfg.topMost ? 1 : 0);
    IniSet(L"ShowSeconds", g_cfg.showSeconds ? 1 : 0);
    IniSet(L"ShowDate", g_cfg.showDate ? 1 : 0);
    IniSet(L"ClickThrough", g_cfg.clickThrough ? 1 : 0);
    IniSet(L"Opacity", g_cfg.opacity);
    IniSet(L"Scale", g_cfg.scale);
    IniSet(L"Theme", g_cfg.theme);
    IniSet(L"X", g_cfg.x);
    IniSet(L"Y", g_cfg.y);
}

// ------------------------------------------------------------------ DPI
static void InitDpiAwareness()
{
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32)
    {
        FARPROC fn = GetProcAddress(user32, "SetProcessDpiAwarenessContext");
        if (fn)
        {
            typedef BOOL(WINAPI* Fn)(HANDLE);
            if (((Fn)fn)((HANDLE)-4)) return;   // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2
        }
    }
    SetProcessDPIAware();
}

static int SystemDpi()
{
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32)
    {
        FARPROC fn = GetProcAddress(user32, "GetDpiForSystem");
        if (fn)
        {
            typedef UINT(WINAPI* Fn)();
            UINT d = ((Fn)fn)();
            if (d >= 48 && d <= 480) return (int)d;
        }
    }
    HDC dc = GetDC(nullptr);
    int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSY) : 96;
    if (dc) ReleaseDC(nullptr, dc);
    return dpi > 0 ? dpi : 96;
}

// ------------------------------------------------------------------ 字体
static IDWriteTextFormat* MakeFormat(const wchar_t* const* families, int count,
                                     float size, DWRITE_FONT_WEIGHT weight)
{
    IDWriteFontCollection* coll = nullptr;
    g_dw->GetSystemFontCollection(&coll, FALSE);

    if (coll)
    {
        for (int i = 0; i < count; ++i)
        {
            UINT32 index = 0;
            BOOL exists = FALSE;
            if (SUCCEEDED(coll->FindFamilyName(families[i], &index, &exists)) && exists)
            {
                IDWriteTextFormat* fmt = nullptr;
                if (SUCCEEDED(g_dw->CreateTextFormat(families[i], nullptr, weight,
                        DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                        size, L"zh-CN", &fmt)) && fmt)
                {
                    coll->Release();
                    return fmt;
                }
            }
        }
        coll->Release();
    }

    IDWriteTextFormat* fmt = nullptr;
    g_dw->CreateTextFormat(L"Segoe UI", nullptr, weight, DWRITE_FONT_STYLE_NORMAL,
                           DWRITE_FONT_STRETCH_NORMAL, size, L"zh-CN", &fmt);
    return fmt;
}

static void RebuildFonts()
{
    float k = g_cfg.scale / 100.0f;

    if (g_timeFmt) { g_timeFmt->Release(); g_timeFmt = nullptr; }
    if (g_dateFmt) { g_dateFmt->Release(); g_dateFmt = nullptr; }

    static const wchar_t* mono[] = { L"Cascadia Mono", L"Consolas", L"Courier New" };
    static const wchar_t* ui[]   = { L"Microsoft YaHei UI", L"Microsoft YaHei", L"Segoe UI" };

    g_timeFmt = MakeFormat(mono, 3, 52.0f * k, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    g_dateFmt = MakeFormat(ui,   3, 13.5f * k, DWRITE_FONT_WEIGHT_NORMAL);
}

static D2D1_SIZE_F MeasureText(const wchar_t* text, IDWriteTextFormat* fmt)
{
    D2D1_SIZE_F result = { 0.0f, 0.0f };
    if (!fmt) return result;

    IDWriteTextLayout* layout = nullptr;
    HRESULT hr = g_dw->CreateTextLayout(text, (UINT32)wcslen(text), fmt,
                                        4000.0f, 600.0f, &layout);
    if (SUCCEEDED(hr) && layout)
    {
        DWRITE_TEXT_METRICS m;
        ZeroMemory(&m, sizeof(m));
        if (SUCCEEDED(layout->GetMetrics(&m)))
        {
            result.width  = m.width;
            result.height = m.height;
        }
        layout->Release();
    }
    return result;
}

// ------------------------------------------------------------------ 布局
static void ComputeLayout()
{
    g_s = g_dpi / 96.0f;

    const wchar_t* timeTemplate = g_cfg.showSeconds ? L"00:00:00" : L"00:00";
    D2D1_SIZE_F t = MeasureText(timeTemplate, g_timeFmt);
    D2D1_SIZE_F d = MeasureText(L"0000-00-00 星期三", g_dateFmt);

    float padX = 30.0f;
    float padY = 15.0f;
    float gap  = 1.0f;

    float cardW = t.width;
    if (g_cfg.showDate && d.width > cardW) cardW = d.width;
    cardW += padX * 2.0f;

    float cardH = padY * 2.0f + t.height;
    if (g_cfg.showDate) cardH += gap + d.height;

    g_cardW = cardW;
    g_cardH = cardH;
    g_cardX = kShadowPad;
    g_cardY = kShadowPad;
    g_timeH = (int)ceilf(t.height);
    g_dateH = (int)ceilf(d.height);

    g_winW = (int)ceilf((cardW + kShadowPad * 2.0f) * g_s);
    g_winH = (int)ceilf((cardH + kShadowPad * 2.0f) * g_s);
    if (g_winW < 120) g_winW = 120;
    if (g_winH < 60)  g_winH = 60;

    g_cardPx.left   = (LONG)ceilf(g_cardX * g_s);
    g_cardPx.top    = (LONG)ceilf(g_cardY * g_s);
    g_cardPx.right  = (LONG)ceilf((g_cardX + g_cardW) * g_s);
    g_cardPx.bottom = (LONG)ceilf((g_cardY + g_cardH) * g_s);
}

static void DefaultPosition(int* x, int* y)
{
    RECT work = { 0, 0, 1440, 900 };
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    *x = work.right - g_winW - (int)(40 * g_s);
    *y = work.top + (int)(40 * g_s);
}

static bool PositionVisible(int x, int y)
{
    RECT r = { x, y, x + g_winW, y + g_winH };
    HMONITOR mon = MonitorFromRect(&r, MONITOR_DEFAULTTONULL);
    if (!mon) return false;
    MONITORINFO mi = { sizeof(MONITORINFO) };
    if (!GetMonitorInfoW(mon, &mi)) return false;
    RECT inter = { 0, 0, 0, 0 };
    IntersectRect(&inter, &r, &mi.rcWork);
    return (inter.right - inter.left) >= 60 && (inter.bottom - inter.top) >= 40;
}

// ------------------------------------------------------------------ DIB / D2D
static void ReleaseDib()
{
    if (g_memDC)
    {
        if (g_oldDib) { SelectObject(g_memDC, g_oldDib); g_oldDib = nullptr; }
        DeleteDC(g_memDC);
        g_memDC = nullptr;
    }
    if (g_dib) { DeleteObject(g_dib); g_dib = nullptr; }
    g_dibW = g_dibH = 0;
}

static bool EnsureDib(int w, int h)
{
    if (g_memDC && g_dib && w == g_dibW && h == g_dibH) return true;
    ReleaseDib();
    if (w <= 0 || h <= 0) return false;

    HDC screen = GetDC(nullptr);
    g_memDC = CreateCompatibleDC(screen);
    if (screen) ReleaseDC(nullptr, screen);
    if (!g_memDC) return false;

    BITMAPINFO bi;
    ZeroMemory(&bi, sizeof(bi));
    bi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth       = w;
    bi.bmiHeader.biHeight      = -h;          // 自上而下
    bi.bmiHeader.biPlanes      = 1;
    bi.bmiHeader.biBitCount    = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    g_dib = CreateDIBSection(g_memDC, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!g_dib) { ReleaseDib(); return false; }

    g_oldDib = SelectObject(g_memDC, g_dib);
    g_dibW = w;
    g_dibH = h;
    return true;
}

static bool CreateRenderTarget()
{
    if (g_rt) { g_rt->Release(); g_rt = nullptr; }
    if (!g_d2d) return false;

    D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_DEFAULT,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        (float)g_dpi, (float)g_dpi);

    if (FAILED(g_d2d->CreateDCRenderTarget(&props, &g_rt)))
    {
        g_rt = nullptr;
        return false;
    }
    return true;
}

// ------------------------------------------------------------------ 配色
static D2D1_COLOR_F ColorBack()
{
    float a = g_cfg.opacity / 100.0f;
    if (g_cfg.theme == 1) return D2D1::ColorF(0.976f, 0.980f, 0.988f, a);
    return D2D1::ColorF(0.062f, 0.078f, 0.102f, a);
}
static D2D1_COLOR_F ColorFore()
{
    if (g_cfg.theme == 1) return D2D1::ColorF(0.090f, 0.110f, 0.137f, 1.0f);
    return D2D1::ColorF(0.918f, 0.949f, 0.980f, 1.0f);
}
static D2D1_COLOR_F ColorSub()
{
    if (g_cfg.theme == 1) return D2D1::ColorF(0.090f, 0.110f, 0.137f, 0.58f);
    return D2D1::ColorF(0.918f, 0.949f, 0.980f, 0.60f);
}
static D2D1_COLOR_F ColorBorder()
{
    if (g_cfg.theme == 1) return D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.07f);
    return D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.10f);
}

// ------------------------------------------------------------------ 文本
static const wchar_t* WeekName(int wday)
{
    static const wchar_t* names[7] = { L"星期日", L"星期一", L"星期二", L"星期三",
                                       L"星期四", L"星期五", L"星期六" };
    return (wday >= 0 && wday < 7) ? names[wday] : L"";
}

static void UpdateText()
{
    SYSTEMTIME st;
    GetLocalTime(&st);

    wchar_t buf[64];
    if (g_cfg.showSeconds)
        _snwprintf(buf, 64, L"%02d:%02d:%02d", st.wHour, st.wMinute, st.wSecond);
    else
        _snwprintf(buf, 64, L"%02d:%02d", st.wHour, st.wMinute);
    buf[63] = L'\0';
    g_timeText = buf;

    _snwprintf(buf, 64, L"%04d-%02d-%02d %s", st.wYear, st.wMonth, st.wDay, WeekName(st.wDayOfWeek));
    buf[63] = L'\0';
    g_dateText = buf;
}

// ------------------------------------------------------------------ 渲染
static void Render()
{
    if (!EnsureDib(g_winW, g_winH)) return;
    if (!g_rt && !CreateRenderTarget()) return;

    RECT rc = { 0, 0, g_dibW, g_dibH };
    g_rt->SetDpi((float)g_dpi, (float)g_dpi);
    if (FAILED(g_rt->BindDC(g_memDC, &rc))) return;

    ID2D1SolidColorBrush* brush = nullptr;
    g_rt->BeginDraw();
    g_rt->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));
    g_rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    g_rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);

    if (SUCCEEDED(g_rt->CreateSolidColorBrush(D2D1::ColorF(0, 1.0f), &brush)) && brush)
    {
        D2D1_RECT_F card = D2D1::RectF(g_cardX, g_cardY, g_cardX + g_cardW, g_cardY + g_cardH);
        const float radius = 18.0f;

        // 柔和阴影：多层近似高斯
        for (int i = 5; i >= 1; --i)
        {
            float e  = (float)i * 4.2f;
            float oy = (float)i * 1.9f;
            D2D1_ROUNDED_RECT sr = D2D1::RoundedRect(
                D2D1::RectF(card.left - e, card.top - e + oy,
                            card.right + e, card.bottom + e + oy),
                radius + e, radius + e);
            brush->SetColor(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.048f));
            g_rt->FillRoundedRectangle(&sr, brush);
        }

        // 卡片背景
        D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(card, radius, radius);
        brush->SetColor(ColorBack());
        g_rt->FillRoundedRectangle(&rr, brush);

        // 1px 描边 + 顶部高光
        brush->SetColor(ColorBorder());
        g_rt->DrawRoundedRectangle(&rr, brush, 1.0f);

        // 时间
        IDWriteTextLayout* tl = nullptr;
        if (g_timeText.size() > 0 && SUCCEEDED(g_dw->CreateTextLayout(
                g_timeText.c_str(), (UINT32)g_timeText.size(), g_timeFmt,
                g_cardW, g_cardH, &tl)) && tl)
        {
            tl->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            tl->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
            brush->SetColor(ColorFore());
            g_rt->DrawTextLayout(D2D1::Point2F(card.left, card.top + (float)15 * (g_cfg.scale / 100.0f)),
                                 tl, brush);
            tl->Release();
        }

        // 日期
        if (g_cfg.showDate && g_dateText.size() > 0)
        {
            IDWriteTextLayout* dl = nullptr;
            if (SUCCEEDED(g_dw->CreateTextLayout(
                    g_dateText.c_str(), (UINT32)g_dateText.size(), g_dateFmt,
                    g_cardW, g_cardH, &dl)) && dl)
            {
                dl->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
                dl->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
                brush->SetColor(ColorSub());
                float dy = card.top + (float)15 * (g_cfg.scale / 100.0f) + (float)g_timeH + 1.0f;
                g_rt->DrawTextLayout(D2D1::Point2F(card.left, dy), dl, brush);
                dl->Release();
            }
        }

        brush->Release();
    }

    g_rt->EndDraw();

    POINT src = { 0, 0 };
    SIZE  sz  = { g_dibW, g_dibH };
    BLENDFUNCTION bf;
    bf.BlendOp             = AC_SRC_OVER;
    bf.BlendFlags          = 0;
    bf.SourceConstantAlpha = 255;
    bf.AlphaFormat         = AC_SRC_ALPHA;

    HDC screen = GetDC(nullptr);
    UpdateLayeredWindow(g_hwnd, screen, nullptr, &sz, g_memDC, &src, 0, &bf, ULW_ALPHA);
    if (screen) ReleaseDC(nullptr, screen);
}

// ------------------------------------------------------------------ 布局应用
static void ApplyLayout(bool reposition)
{
    RECT old = { 0, 0, 0, 0 };
    if (g_hwnd) GetWindowRect(g_hwnd, &old);
    int cx = (old.left + old.right) / 2;
    int cy = (old.top + old.bottom) / 2;

    RebuildFonts();
    ComputeLayout();
    ReleaseDib();

    if (!g_hwnd) return;

    int x, y;
    if (reposition)
    {
        if (g_cfg.x != INT_MIN && g_cfg.y != INT_MIN && PositionVisible(g_cfg.x, g_cfg.y))
        {
            x = g_cfg.x;
            y = g_cfg.y;
        }
        else
        {
            DefaultPosition(&x, &y);
        }
    }
    else
    {
        x = cx - g_winW / 2;
        y = cy - g_winH / 2;
    }

    SetWindowPos(g_hwnd, g_cfg.topMost ? HWND_TOPMOST : HWND_NOTOPMOST,
                 x, y, g_winW, g_winH, SWP_NOACTIVATE);
    Render();
}

// ------------------------------------------------------------------ 自启
static const wchar_t* kRunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const wchar_t* kRunVal = L"FloatClock";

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
static void AddTrayIcon()
{
    NOTIFYICONDATAW nid;
    ZeroMemory(&nid, sizeof(nid));
    nid.cbSize           = sizeof(NOTIFYICONDATAW);
    nid.hWnd             = g_hwnd;
    nid.uID              = ID_TRAY;
    nid.uFlags           = NIF_ICON | NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP;
    nid.uCallbackMessage = WM_TRAYICON;
    nid.uVersion         = NOTIFYICON_VERSION_4;

    HICON icon = (HICON)LoadImageW(g_hInst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                   16, 16, LR_DEFAULTCOLOR);
    if (!icon) icon = (HICON)LoadImageW(g_hInst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                       32, 32, LR_DEFAULTCOLOR);
    if (!icon) icon = LoadIconW(g_hInst, MAKEINTRESOURCEW(IDI_APP));
    if (!icon) icon = LoadIconW(nullptr, IDI_APPLICATION);
    nid.hIcon = icon;

    lstrcpynW(nid.szTip, L"悬浮时钟", 64);
    Shell_NotifyIconW(NIM_ADD, &nid);
    g_trayAdded = true;
}

static void RemoveTrayIcon()
{
    if (!g_trayAdded) return;
    NOTIFYICONDATAW nid;
    ZeroMemory(&nid, sizeof(nid));
    nid.cbSize = sizeof(NOTIFYICONDATAW);
    nid.hWnd   = g_hwnd;
    nid.uID    = ID_TRAY;
    Shell_NotifyIconW(NIM_DELETE, &nid);
    g_trayAdded = false;
}

// ------------------------------------------------------------------ 菜单
static void ShowMenu()
{
    HMENU menu = CreatePopupMenu();
    if (!menu) return;

    AppendMenuW(menu, MF_STRING | (g_cfg.topMost ? MF_CHECKED : 0), IDM_TOPMOST, L"始终置顶");
    AppendMenuW(menu, MF_STRING | (g_cfg.clickThrough ? MF_CHECKED : 0), IDM_THROUGH, L"鼠标穿透（不挡点击）");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (g_cfg.showSeconds ? MF_CHECKED : 0), IDM_SECONDS, L"显示秒");
    AppendMenuW(menu, MF_STRING | (g_cfg.showDate ? MF_CHECKED : 0), IDM_DATE, L"显示日期");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

    HMENU theme = CreatePopupMenu();
    AppendMenuW(theme, MF_STRING | (g_cfg.theme == 0 ? MF_CHECKED : 0), IDM_THEME_DARK, L"深色");
    AppendMenuW(theme, MF_STRING | (g_cfg.theme == 1 ? MF_CHECKED : 0), IDM_THEME_LIGHT, L"浅色");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)theme, L"配色");

    HMENU opa = CreatePopupMenu();
    for (int i = 0; i < kOpacityCount; ++i)
    {
        wchar_t label[16];
        _snwprintf(label, 16, L"%d%%", kOpacitySteps[i]);
        label[15] = L'\0';
        AppendMenuW(opa, MF_STRING | (g_cfg.opacity == kOpacitySteps[i] ? MF_CHECKED : 0),
                    IDM_OPACITY_BASE + i, label);
    }
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)opa, L"不透明度");

    HMENU scale = CreatePopupMenu();
    static const wchar_t* scaleNames[4] = { L"小", L"中", L"大", L"超大" };
    for (int i = 0; i < kScaleCount; ++i)
    {
        AppendMenuW(scale, MF_STRING | (g_cfg.scale == kScaleSteps[i] ? MF_CHECKED : 0),
                    IDM_SCALE_BASE + i, scaleNames[i]);
    }
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)scale, L"字号");

    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_RESET, L"回到右上角");
    AppendMenuW(menu, MF_STRING | (IsAutoStart() ? MF_CHECKED : 0), IDM_AUTOSTART, L"开机自动启动");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_EXIT, L"退出");

    POINT pt;
    GetCursorPos(&pt);

    SetForegroundWindow(g_hwnd);
    TrackPopupMenuEx(menu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RIGHTBUTTON,
                     pt.x, pt.y, g_hwnd, nullptr);
    DestroyMenu(menu);
    PostMessageW(g_hwnd, WM_NULL, 0, 0);
}

static void ApplyClickThrough()
{
    LONG_PTR ex = GetWindowLongPtrW(g_hwnd, GWL_EXSTYLE);
    if (g_cfg.clickThrough) ex |= WS_EX_TRANSPARENT;
    else                    ex &= ~WS_EX_TRANSPARENT;
    SetWindowLongPtrW(g_hwnd, GWL_EXSTYLE, ex);
}

static void OnCommand(UINT id)
{
    if (id >= IDM_OPACITY_BASE && id < IDM_OPACITY_BASE + kOpacityCount)
    {
        g_cfg.opacity = kOpacitySteps[id - IDM_OPACITY_BASE];
        Render();
        SaveConfig();
        return;
    }
    if (id >= IDM_SCALE_BASE && id < IDM_SCALE_BASE + kScaleCount)
    {
        g_cfg.scale = kScaleSteps[id - IDM_SCALE_BASE];
        ApplyLayout(false);
        SaveConfig();
        return;
    }

    switch (id)
    {
    case IDM_TOPMOST:
        g_cfg.topMost = !g_cfg.topMost;
        SetWindowPos(g_hwnd, g_cfg.topMost ? HWND_TOPMOST : HWND_NOTOPMOST,
                     0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        SaveConfig();
        break;
    case IDM_THROUGH:
        g_cfg.clickThrough = !g_cfg.clickThrough;
        ApplyClickThrough();
        SaveConfig();
        break;
    case IDM_SECONDS:
        g_cfg.showSeconds = !g_cfg.showSeconds;
        ApplyLayout(false);
        SaveConfig();
        break;
    case IDM_DATE:
        g_cfg.showDate = !g_cfg.showDate;
        ApplyLayout(false);
        SaveConfig();
        break;
    case IDM_THEME_DARK:
        g_cfg.theme = 0;
        Render();
        SaveConfig();
        break;
    case IDM_THEME_LIGHT:
        g_cfg.theme = 1;
        Render();
        SaveConfig();
        break;
    case IDM_RESET:
    {
        int x, y;
        DefaultPosition(&x, &y);
        g_cfg.x = x;
        g_cfg.y = y;
        SetWindowPos(g_hwnd, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        SaveConfig();
        break;
    }
    case IDM_AUTOSTART:
        SetAutoStart(!IsAutoStart());
        break;
    case IDM_EXIT:
        DestroyWindow(g_hwnd);
        break;
    default:
        break;
    }
}

// ------------------------------------------------------------------ 窗口过程
static void UpdateClock(bool force)
{
    SYSTEMTIME st;
    GetLocalTime(&st);

    int key = g_cfg.showSeconds
        ? (st.wHour * 10000 + st.wMinute * 100 + st.wSecond)
        : (st.wHour * 100 + st.wMinute);

    if (!force && key == g_lastTick) return;
    g_lastTick = key;

    UpdateText();
    Render();
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_CREATE:
        return 0;

    case WM_TIMER:
        if (wParam == 1) UpdateClock(false);
        return 0;

    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        Render();
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_ERASEBKGND:
        return 1;

    case WM_NCHITTEST:
    {
        POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        ScreenToClient(hwnd, &pt);
        if (pt.x >= g_cardPx.left && pt.x < g_cardPx.right &&
            pt.y >= g_cardPx.top  && pt.y < g_cardPx.bottom)
        {
            return HTCLIENT;
        }
        return HTTRANSPARENT;   // 阴影区域点击穿透
    }

    case WM_LBUTTONDOWN:
        if (!g_cfg.clickThrough)
        {
            g_dragging = true;
            GetCursorPos(&g_dragMouse);
            RECT rc;
            GetWindowRect(hwnd, &rc);
            g_dragWin = rc;
            SetCapture(hwnd);
        }
        return 0;

    case WM_MOUSEMOVE:
        if (g_dragging)
        {
            POINT p;
            GetCursorPos(&p);
            int dx = p.x - g_dragMouse.x;
            int dy = p.y - g_dragMouse.y;
            SetWindowPos(hwnd, nullptr,
                         g_dragWin.left + dx, g_dragWin.top + dy,
                         0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
        return 0;

    case WM_LBUTTONUP:
        if (g_dragging)
        {
            g_dragging = false;
            ReleaseCapture();
            RECT rc;
            GetWindowRect(hwnd, &rc);
            g_cfg.x = rc.left;
            g_cfg.y = rc.top;
            SaveConfig();
        }
        return 0;

    case WM_RBUTTONUP:
        ShowMenu();
        return 0;

    case WM_MOUSEWHEEL:
    {
        int delta = GET_WHEEL_DELTA_WPARAM(wParam);
        int step  = (GET_KEYSTATE_WPARAM(wParam) & MK_SHIFT) ? 2 : 5;
        g_cfg.opacity += (delta > 0 ? step : -step);
        g_cfg.opacity = (int)ClampF((float)g_cfg.opacity, 15.0f, 100.0f);
        Render();
        SaveConfig();
        return 0;
    }

    case WM_DPICHANGED:
    {
        g_dpi = HIWORD(wParam);
        RECT* suggest = (RECT*)lParam;
        RebuildFonts();
        ComputeLayout();
        ReleaseDib();
        SetWindowPos(hwnd, nullptr,
                     suggest->left, suggest->top,
                     g_winW, g_winH,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        Render();
        return 0;
    }

    case WM_COMMAND:
        OnCommand(LOWORD(wParam));
        return 0;

    case WM_TRAYICON:
        if (LOWORD(lParam) == WM_RBUTTONUP || LOWORD(lParam) == WM_LBUTTONUP ||
            LOWORD(lParam) == WM_CONTEXTMENU)
        {
            ShowMenu();
        }
        else if (LOWORD(lParam) == WM_LBUTTONDBLCLK)
        {
            SetForegroundWindow(hwnd);
        }
        return 0;

    case WM_APP_SHOW:
        ShowWindow(hwnd, SW_SHOWNOACTIVATE);
        SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        return 0;

    case WM_DESTROY:
        KillTimer(hwnd, 1);
        RemoveTrayIcon();
        SaveConfig();
        PostQuitMessage(0);
        return 0;

    default:
        if (msg == g_taskbarCreated && g_taskbarCreated != 0)
        {
            g_trayAdded = false;
            AddTrayIcon();
            return 0;
        }
        break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// ------------------------------------------------------------------ 暗色菜单
static void TryEnableDarkMenus()
{
    HMODULE ux = LoadLibraryW(L"uxtheme.dll");
    if (!ux) return;

    typedef int (WINAPI *SetPreferredAppModeFn)(int);
    SetPreferredAppModeFn setMode =
        (SetPreferredAppModeFn)GetProcAddress(ux, MAKEINTRESOURCEA(135));
    if (setMode) setMode(2);      // ForceDark

    typedef void (WINAPI *FlushMenuThemesFn)();
    FlushMenuThemesFn flush =
        (FlushMenuThemesFn)GetProcAddress(ux, MAKEINTRESOURCEA(136));
    if (flush) flush();
}

// ------------------------------------------------------------------ 入口
// MinGW 的 libdwrite.a 未导出该 IID，这里手动提供
static const GUID kIID_IDWriteFactory =
    { 0xb859ee5a, 0xd838, 0x4b5b, { 0xa2, 0xe8, 0x1a, 0xdc, 0x7d, 0x93, 0xdb, 0x48 } };

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int)
{
    g_hInst = hInst;

    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Local\\FloatClockWin32.SingleInstance");
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS)
    {
        HWND existing = FindWindowW(WND_CLASS, nullptr);
        if (existing) PostMessageW(existing, WM_APP_SHOW, 0, 0);
        return 0;
    }

    InitDpiAwareness();
    g_dpi = SystemDpi();
    g_s = g_dpi / 96.0f;

    ResolveIniPath();
    LoadConfig();

    TryEnableDarkMenus();

    g_taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");

    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, IID_ID2D1Factory,
                                 nullptr, (void**)&g_d2d)) || !g_d2d)
    {
        MessageBoxW(nullptr, L"Direct2D 初始化失败，无法启动。", WND_TITLE, MB_ICONERROR);
        return 1;
    }

    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, kIID_IDWriteFactory,
                                   (IUnknown**)&g_dw)) || !g_dw)
    {
        MessageBoxW(nullptr, L"DirectWrite 初始化失败，无法启动。", WND_TITLE, MB_ICONERROR);
        return 1;
    }

    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize        = sizeof(wc);
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInst;
    wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon         = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                         0, 0, LR_DEFAULTSIZE | LR_SHARED);
    wc.hIconSm       = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                         16, 16, LR_SHARED);
    wc.lpszClassName = WND_CLASS;

    if (!RegisterClassExW(&wc))
    {
        MessageBoxW(nullptr, L"窗口类注册失败。", WND_TITLE, MB_ICONERROR);
        return 1;
    }

    RebuildFonts();
    ComputeLayout();

    int posX, posY;
    if (g_cfg.x != INT_MIN && g_cfg.y != INT_MIN && PositionVisible(g_cfg.x, g_cfg.y))
    {
        posX = g_cfg.x;
        posY = g_cfg.y;
    }
    else
    {
        DefaultPosition(&posX, &posY);
    }

    DWORD exStyle = WS_EX_LAYERED | WS_EX_TOOLWINDOW;
    if (g_cfg.topMost) exStyle |= WS_EX_TOPMOST;
    if (g_cfg.clickThrough) exStyle |= WS_EX_TRANSPARENT;

    g_hwnd = CreateWindowExW(exStyle, WND_CLASS, WND_TITLE, WS_POPUP,
                             posX, posY, g_winW, g_winH,
                             nullptr, nullptr, hInst, nullptr);
    if (!g_hwnd)
    {
        MessageBoxW(nullptr, L"窗口创建失败。", WND_TITLE, MB_ICONERROR);
        return 1;
    }

    UpdateText();
    ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
    Render();
    AddTrayIcon();
    SetTimer(g_hwnd, 1, 200, nullptr);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (g_timeFmt) g_timeFmt->Release();
    if (g_dateFmt) g_dateFmt->Release();
    if (g_rt)      g_rt->Release();
    if (g_dw)      g_dw->Release();
    if (g_d2d)     g_d2d->Release();
    ReleaseDib();
    if (mutex) CloseHandle(mutex);

    return 0;
}
