// 阿三信息（AsanInfo）- Win32 + Direct2D 项目信息底座
// 依赖：系统 DLL（d2d1 / dwrite / user32 / gdi32 / shell32 / imm32 / comdlg32），无第三方运行时
#include "common.h"
#include <imm.h>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <cmath>

#define WM_TRAYICON   (WM_APP + 1)
#define WM_APP_SHOW   (WM_APP + 2)
#define WM_APP_REPAINT (WM_APP + 3)
#define WND_CLASS     L"AsanInfoWnd"
#define WND_TITLE     kAppName
#define IDI_APP       101

// ------------------------------------------------------------------ 全局
HINSTANCE    g_hInst = nullptr;
HWND         g_hwnd  = nullptr;
int          g_dpi   = 96;
float        g_s     = 1.0f;
Config       g_cfg;
Store        g_store;
TextDoc      g_doc;
SearchState  g_search;
UiState      g_ui;
SimpleEdit   g_nameEdit;
SimpleEdit   g_pageEdit;
SimpleEdit   g_quickEdit;
int          g_quickEditIdx = -1;

ID2D1Factory*        g_d2d = nullptr;
IDWriteFactory*      g_dw  = nullptr;
ID2D1DCRenderTarget* g_rt  = nullptr;

wchar_t g_ini[MAX_PATH] = { 0 };
UINT    g_taskbarCreated = 0;

static HDC     g_memDC  = nullptr;
static HBITMAP g_dib    = nullptr;
static HGDIOBJ g_oldDib = nullptr;
static void*   g_dibBits = nullptr;
static int     g_dibW   = 0;
static int     g_dibH   = 0;

static bool g_trackingMouse = false;

// 背景层缓存：与 DIB 同尺寸的一份像素快照（阴影 + 卡片底 + 分隔线）
static std::vector<unsigned char> g_bdCache;
static unsigned long long         g_bdSig = 0;

// 合并重绘：滚轮一次能收到好几个消息，只让最后一个真正画一帧
static bool g_paintPosted = false;

// 影响背景层外观的全部输入。任何一项变化都要重画背景层。
static unsigned long long BackdropSignature()
{
    unsigned long long sig = 1469598103934665603ull;
    auto mix = [&sig](unsigned long long v) { sig ^= v; sig *= 1099511628211ull; };
    mix((unsigned long long)(unsigned)g_cfg.theme);
    mix((unsigned long long)(unsigned)g_cfg.opacity);
    mix((unsigned long long)(unsigned)g_lay.mini);
    mix((unsigned long long)(unsigned)g_dibW);
    mix((unsigned long long)(unsigned)g_dibH);
    mix((unsigned long long)(unsigned)g_cfg.sideW);   // 拖分隔条只改这个，窗口尺寸不变
    return sig;
}

// ------------------------------------------------------------------ DIB
void ReleaseDib()
{
    if (g_memDC)
    {
        if (g_oldDib) { SelectObject(g_memDC, g_oldDib); g_oldDib = nullptr; }
        DeleteDC(g_memDC);
        g_memDC = nullptr;
    }
    if (g_dib) { DeleteObject(g_dib); g_dib = nullptr; }
    g_dibBits = nullptr;
    g_dibW = g_dibH = 0;
    g_bdSig = 0;              // 强制重建背景层
}

static bool EnsureDib(int w, int h)
{
    if (w <= 0 || h <= 0) return false;
    if (g_memDC && g_dib && w == g_dibW && h == g_dibH) return true;
    ReleaseDib();

    HDC screen = GetDC(nullptr);
    g_memDC = CreateCompatibleDC(screen);
    if (screen) ReleaseDC(nullptr, screen);
    if (!g_memDC) return false;

    BITMAPINFO bi;
    ZeroMemory(&bi, sizeof(bi));
    bi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth       = w;
    bi.bmiHeader.biHeight      = -h;
    bi.bmiHeader.biPlanes      = 1;
    bi.bmiHeader.biBitCount    = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    g_dib = CreateDIBSection(g_memDC, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!g_dib) { ReleaseDib(); return false; }

    g_oldDib = SelectObject(g_memDC, g_dib);
    g_dibBits = bits;
    g_dibW = w;
    g_dibH = h;
    return true;
}

static void ReleaseBrushes();

static bool CreateRenderTarget()
{
    if (g_rt) { g_rt->Release(); g_rt = nullptr; }
    ReleaseBrushes();          // 画刷绑定在旧 target 上，必须一起扔掉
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

// ------------------------------------------------------------------ 画刷
// 画刷只在首次（或 render target 重建后）创建，之后每帧只改颜色。
// 指针必须保持稳定 —— 文本 layout 里缓存的 drawing effect 存的就是这些指针。
static bool MakeBrush(ID2D1SolidColorBrush** out)
{
    *out = nullptr;
    if (!g_rt) return false;
    return SUCCEEDED(g_rt->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 1), out)) && *out;
}

static void ReleaseBrushes()
{
    PaintTextCacheClear();      // 先扔掉引用画刷的 layout，避免指针悬垂

    ID2D1SolidColorBrush** all[] = {
        &g_br.fg, &g_br.dim, &g_br.faint, &g_br.line, &g_br.hover, &g_br.active,
        &g_br.accent, &g_br.field, &g_br.bg, &g_br.shadow, &g_br.selBg,
        &g_br.hitBg, &g_br.hitCur, &g_br.caret, &g_br.toast, &g_br.toastTx
    };
    for (ID2D1SolidColorBrush** p : all)
    {
        if (*p) { (*p)->Release(); *p = nullptr; }
    }
    for (int i = 1; i <= 4; ++i)
    {
        if (g_br.arc[i]) { g_br.arc[i]->Release(); g_br.arc[i] = nullptr; }
    }
}

static void EnsureBrushes()
{
    if (!g_br.fg)
    {
        MakeBrush(&g_br.fg);
        MakeBrush(&g_br.dim);
        MakeBrush(&g_br.faint);
        MakeBrush(&g_br.line);
        MakeBrush(&g_br.hover);
        MakeBrush(&g_br.active);
        MakeBrush(&g_br.accent);
        MakeBrush(&g_br.field);
        MakeBrush(&g_br.bg);
        MakeBrush(&g_br.shadow);
        MakeBrush(&g_br.selBg);
        MakeBrush(&g_br.hitBg);
        MakeBrush(&g_br.hitCur);
        MakeBrush(&g_br.caret);
        MakeBrush(&g_br.toast);
        MakeBrush(&g_br.toastTx);
        for (int i = 1; i <= 4; ++i) MakeBrush(&g_br.arc[i]);
    }

    if (g_br.fg)      g_br.fg->SetColor(ColFg());
    if (g_br.dim)     g_br.dim->SetColor(ColFgDim());
    if (g_br.faint)   g_br.faint->SetColor(ColFgFaint());
    if (g_br.line)    g_br.line->SetColor(ColLine());
    if (g_br.hover)   g_br.hover->SetColor(ColHover());
    if (g_br.active)  g_br.active->SetColor(ColActive());
    if (g_br.accent)  g_br.accent->SetColor(ColAccent());
    if (g_br.field)   g_br.field->SetColor(ColField());
    if (g_br.bg)      g_br.bg->SetColor(ColBg());
    if (g_br.selBg)   g_br.selBg->SetColor(Rgba(96, 165, 250, 0.30f));
    if (g_br.hitBg)   g_br.hitBg->SetColor(Rgba(250, 204, 21, 0.20f));
    if (g_br.hitCur)  g_br.hitCur->SetColor(Rgba(250, 204, 21, 0.60f));
    if (g_br.caret)   g_br.caret->SetColor(ColAccent());
    for (int i = 1; i <= 4; ++i)
    {
        if (g_br.arc[i]) g_br.arc[i]->SetColor(ColArc(i));
    }
}

// ------------------------------------------------------------------ 绘制
void Paint()
{
    if (!g_hwnd) return;

    LayoutCompute();
    int w = (int)g_lay.winW;
    int h = (int)g_lay.winH;
    if (!EnsureDib(w, h)) return;
    if (!g_rt && !CreateRenderTarget()) return;

    RECT rc = { 0, 0, g_dibW, g_dibH };
    g_rt->SetDpi((float)g_dpi, (float)g_dpi);

    const size_t bytes = (size_t)g_dibW * (size_t)g_dibH * 4u;
    const bool   rebuild = (g_bdCache.size() != bytes) || (g_bdSig != BackdropSignature());

    if (rebuild)
    {
        // 背景层：阴影 + 卡片底 + 分隔线。它只在主题/透明度/尺寸/DPI 变化时重画，
        // 平时整帧最贵的那 5 层大圆角阴影就靠这里一次性摊掉。
        if (FAILED(g_rt->BindDC(g_memDC, &rc))) return;
        if (g_dibBits) memset(g_dibBits, 0, bytes);

        g_rt->BeginDraw();
        g_rt->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));
        g_rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        g_rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);

        EnsureBrushes();
        if (!g_br.fg) { g_rt->EndDraw(); return; }

        PaintBackdrop(g_rt);

        HRESULT hrBd = g_rt->EndDraw();

        if (hrBd == D2DERR_RECREATE_TARGET)
        {
            if (g_rt) { g_rt->Release(); g_rt = nullptr; }
            ReleaseBrushes();
            return;
        }
        if (FAILED(hrBd)) return;

        g_bdCache.assign(static_cast<unsigned char*>(g_dibBits),
                         static_cast<unsigned char*>(g_dibBits) + bytes);
        g_bdSig = BackdropSignature();
    }
    else if (g_dibBits)
    {
        memcpy(g_dibBits, g_bdCache.data(), bytes);
    }

    // 前景层：文字、选区、光标、高亮、滚动条。直接叠在背景快照上，所以这里不能再 Clear。
    if (FAILED(g_rt->BindDC(g_memDC, &rc))) return;
    g_rt->BeginDraw();
    g_rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    g_rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);

    EnsureBrushes();
    if (!g_br.fg)
    {
        g_rt->EndDraw();
        return;
    }

    PaintForeground(g_rt);

    HRESULT hr = g_rt->EndDraw();

    if (hr == D2DERR_RECREATE_TARGET)
    {
        if (g_rt) { g_rt->Release(); g_rt = nullptr; }
        ReleaseBrushes();
        return;
    }
    if (FAILED(hr))
    {
        return;
    }

    POINT src = { 0, 0 };
    SIZE  sz  = { g_dibW, g_dibH };
    BLENDFUNCTION bf;
    bf.BlendOp             = AC_SRC_OVER;
    bf.BlendFlags          = 0;
    bf.SourceConstantAlpha = (BYTE)(g_ui.winAlpha < 0 ? 0 : (g_ui.winAlpha > 255 ? 255 : g_ui.winAlpha));
    bf.AlphaFormat         = AC_SRC_ALPHA;

    HDC screen = GetDC(nullptr);
    UpdateLayeredWindow(g_hwnd, screen, nullptr, &sz, g_memDC, &src, 0, &bf, ULW_ALPHA);
    if (screen) ReleaseDC(nullptr, screen);
}

void RepaintNow()
{
    if (!g_hwnd) return;
    Paint();
}

// 合并重绘：一次滚轮会连发好几个消息，这里保证队列里最多排一个重绘请求
void RepaintAsync()
{
    if (!g_hwnd || g_paintPosted) return;
    g_paintPosted = true;
    PostMessageW(g_hwnd, WM_APP_REPAINT, 0, 0);
}

void InvalidateAll()
{
    g_doc.layoutW = -1.0f;
    g_ui.needRepaint = true;
    ReleaseDib();
}

// ------------------------------------------------------------------ 拖动
void StartWindowDrag()
{
    FloatResetDrift();          // 拖动前先把防烧屏偏移抹掉，存位置时才不会把偏移带进配置
    g_ui.dragging  = true;
    g_ui.dragMoved = false;
    g_ui.miniClick = false;
    GetCursorPos(&g_ui.dragMouse);
    RECT rc;
    GetWindowRect(g_hwnd, &rc);
    g_ui.dragWin = rc;
    SetCapture(g_hwnd);
}

void ApplyClickThrough()
{
    LONG_PTR ex = GetWindowLongPtrW(g_hwnd, GWL_EXSTYLE);
    if (g_cfg.clickThrough) ex |= WS_EX_TRANSPARENT;
    else                    ex &= ~WS_EX_TRANSPARENT;
    SetWindowLongPtrW(g_hwnd, GWL_EXSTYLE, ex);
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
            if (((Fn)fn)((HANDLE)-4)) return;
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

// ------------------------------------------------------------------ 窗口过程
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_CREATE:
        return 0;

    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        Paint();
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_ERASEBKGND:
        return 1;

    case WM_MOUSEACTIVATE:
        return MA_ACTIVATE;

    case WM_NCHITTEST:
    {
        POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        ScreenToClient(hwnd, &pt);
        float padPx = g_lay.pad * g_s;
        RECT card = { (LONG)padPx, (LONG)padPx,
                      (LONG)(g_lay.winW - padPx), (LONG)(g_lay.winH - padPx) };
        if (PtInRect(&card, pt)) return HTCLIENT;
        return HTTRANSPARENT;
    }

    case WM_SETCURSOR:
        // 停在卡片的边/角或左栏分隔条上时换双向箭头，其余交给系统画普通箭头
        if (LOWORD(lParam) == HTCLIENT)
        {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(hwnd, &pt);
            LayoutCompute();
            D2D1_POINT_2F c = ToCard((float)pt.x, (float)pt.y);
            if (UiGrabCursor(c.x, c.y)) return TRUE;
        }
        break;

    case WM_MOUSEMOVE:
        FloatActivity();
        if (!g_trackingMouse)
        {
            TRACKMOUSEEVENT tme;
            ZeroMemory(&tme, sizeof(tme));
            tme.cbSize    = sizeof(tme);
            tme.dwFlags   = TME_LEAVE;
            tme.hwndTrack = hwnd;
            if (TrackMouseEvent(&tme)) g_trackingMouse = true;
        }
        OnMouseMove(wParam, lParam);
        return 0;

    case WM_MOUSELEAVE:
        g_trackingMouse = false;
        g_ui.hoverBtn    = kBtnNone;
        g_ui.hoverProj   = -1;
        g_ui.hoverGutter = -1;
        g_ui.hoverScroll = false;
        RepaintNow();
        return 0;

    case WM_LBUTTONDOWN:
        FloatActivity();
        OnLButtonDown(wParam, lParam);
        return 0;

    case WM_LBUTTONUP:
        FloatActivity();
        OnLButtonUp(wParam, lParam);
        return 0;

    case WM_LBUTTONDBLCLK:
        FloatActivity();
        OnLButtonDblClk(wParam, lParam);
        return 0;

    case WM_RBUTTONUP:
        FloatActivity();
        OnRButtonUp(wParam, lParam);
        return 0;

    case WM_MOUSEWHEEL:
        FloatActivity();
        OnMouseWheel(wParam, lParam);
        return 0;

    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
    {
        FloatActivity();
        if (wParam == VK_CONTROL || wParam == VK_LCONTROL || wParam == VK_RCONTROL)
            g_ui.ctrlDown = true;
        LRESULT r = OnKeyDown(wParam, lParam);
        if (r == 0) return 0;
        break;
    }

    case WM_KEYUP:
    case WM_SYSKEYUP:
        if (wParam == VK_CONTROL || wParam == VK_LCONTROL || wParam == VK_RCONTROL)
        {
            g_ui.ctrlDown = false;
            return 0;
        }
        break;

    case WM_KILLFOCUS:
        g_ui.ctrlDown = false;   // 焦点跑掉就别留着「Ctrl 还按着」
        break;

    case WM_CHAR:
        OnChar(wParam);
        return 0;

    case WM_IME_SETCONTEXT:
        // 组合串自己画，不要让系统再画一遍
        lParam &= ~ISC_SHOWUICOMPOSITIONWINDOW;
        break;

    case WM_IME_STARTCOMPOSITION:
        OnImeStartComposition();
        return 0;

    case WM_IME_COMPOSITION:
        OnImeComposition(lParam);
        return 0;

    case WM_IME_ENDCOMPOSITION:
        OnImeEndComposition();
        return 0;

    case WM_ACTIVATE:
        // 切到别的窗口也算离开改名框
        if (LOWORD(wParam) == WA_INACTIVE) { CommitNameEdits(); g_ui.ctrlDown = false; }
        break;

    case WM_TIMER:
        if (wParam == 1)
        {
            bool need = false;
            if (!g_ui.toast.empty() && GetTickCount() > g_ui.toastUntil)
            {
                g_ui.toast.clear();
                need = true;
            }
            if (!g_ui.status.empty() && GetTickCount() > g_ui.statusUntil)
            {
                g_ui.status.clear();
                need = true;
            }
            // 历史每分钟最多一条：有改动就等整分钟
            HistoryTick();
            FloatTick();        // 闲置淡出 + 定时微移
            if (need) RepaintNow();
            return 0;
        }
        if (wParam == 2)
        {
            KillTimer(hwnd, 2);
            StoreSyncActiveText();
            StoreSaveNow();
            UiSetStatus(L"已保存");
            return 0;
        }
        return 0;

    case WM_DPICHANGED:
    {
        g_dpi = HIWORD(wParam);
        g_s   = g_dpi / 96.0f;
        PaintRebuildFonts();
        RECT* suggest = (RECT*)lParam;
        LayoutCompute();
        ReleaseDib();
        SetWindowPos(hwnd, nullptr, suggest->left, suggest->top,
                     (int)g_lay.winW, (int)g_lay.winH,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        RepaintNow();
        return 0;
    }

    case WM_HOTKEY:
        if (wParam == kShotHotkeyId)
        {
            ShotTake();
            return 0;
        }
        break;

    case WM_TRAYICON:
        if (LOWORD(lParam) == WM_RBUTTONUP || LOWORD(lParam) == WM_LBUTTONUP ||
            LOWORD(lParam) == WM_CONTEXTMENU)
        {
            ShowWindowMenu();
        }
        else if (LOWORD(lParam) == WM_LBUTTONDBLCLK)
        {
            ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
            SetForegroundWindow(hwnd);
        }
        return 0;

    case WM_APP_REPAINT:
        g_paintPosted = false;
        Paint();
        return 0;

    case WM_APP_SHOW:
        ShowWindow(hwnd, SW_SHOWNOACTIVATE);
        SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        return 0;

    case WM_ASANINFO_SYNC_APPLIED:
        // 手机那侧合并完了，同步线程已经写好 projects.json，这里只负责重新加载
        SyncOnUiReload();
        return 0;

    case WM_DESTROY:
        KillTimer(hwnd, 1);
        KillTimer(hwnd, 2);
        SyncStop();
ShotHotkeyUnregister(hwnd);
        AccViewDropDialogs();
        HistoryWindowClose();
        StoreSyncActiveText();
        HistoryFlush();
        StoreSaveNow();
        SaveConfigNow();
        RemoveTrayIcon();
        PostQuitMessage(0);
        return 0;

    default:
        if (g_taskbarCreated != 0 && msg == g_taskbarCreated)
        {
            AddTrayIcon();
            return 0;
        }
        break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// ------------------------------------------------------------------ 入口
// MinGW 的 libdwrite.a 未导出该 IID，这里手动提供
static const GUID kIID_IDWriteFactory =
    { 0xb859ee5a, 0xd838, 0x4b5b, { 0xa2, 0xe8, 0x1a, 0xdc, 0x7d, 0x93, 0xdb, 0x48 } };

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int)
{
    g_hInst = hInst;

    // 测试副本可以设 ASANINFO_INSTANCE=xxx 换一把互斥体，不抢用户正在跑的那份
    wchar_t instBuf[64] = { 0 };
    DWORD instLen = GetEnvironmentVariableW(L"ASANINFO_INSTANCE", instBuf, 64);
    std::wstring mutexName = L"Local\\AsanInfoWin32.SingleInstance";
    if (instLen > 0 && instLen < 64) mutexName += L"." + std::wstring(instBuf, instLen);

    HANDLE mutex = CreateMutexW(nullptr, TRUE, mutexName.c_str());
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS)
    {
        HWND existing = FindWindowW(WND_CLASS, nullptr);
        if (existing) PostMessageW(existing, WM_APP_SHOW, 0, 0);
        return 0;
    }

    InitDpiAwareness();
    g_dpi = SystemDpi();
    g_s   = g_dpi / 96.0f;

    LoadConfigNow();
    LayoutCompute();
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

    PaintRebuildFonts();

    // 数据：项目 + 当前页文本
    StoreLoad();

    // 账号是项目的一部分：数据在 projects.json 里，旧版 data\accounts.json 顺手并进来
    AccInit();

    // 自检模式：只跑数据层，不开窗口，结果写 data\acc-selftest.txt
    {
        wchar_t buf[16] = { 0 };
        if (GetEnvironmentVariableW(L"ASANINFO_ACCSELFTEST", buf, 16) > 0)
            AccSelfTest();
    }

    // 测试用：ASANINFO_TOOLTEST=cast|shell 启动即拉起对应工具，
    // 用来核对「找路径 + 传参」这条链路，不用手点菜单
    {
        wchar_t buf[32] = { 0 };
        if (GetEnvironmentVariableW(L"ASANINFO_TOOLTEST", buf, 32) > 0)
        {
            if (_wcsicmp(buf, L"cast") == 0)       ToolRunCast();
            else if (_wcsicmp(buf, L"shell") == 0) ToolRunShell();
        }
    }

    // 测试用：ASANINFO_SYNCTEST=1 启动就开同步窗（地址/配对码写 data\sync-test.txt）
    {
        wchar_t buf[8] = { 0 };
        if (GetEnvironmentVariableW(L"ASANINFO_SYNCTEST", buf, 8) > 0)
            SyncOpenWindow();
    }
    {
        DocPage* g = ActivePage();
        DocSetText(g ? g->text : L"");
    }
    g_nameEdit.text  = ActiveNameOr(L"");
    g_nameEdit.caret = (int)g_nameEdit.text.size();
    {
        DocPage* g = ActivePage();
        g_pageEdit.text  = g ? g->name : L"";
        g_pageEdit.caret = (int)g_pageEdit.text.size();
    }

    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_DBLCLKS;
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

    LayoutCompute();

    int posX, posY;
    {
        // 折叠态用胶囊自己的坐标，展开态用卡片坐标
        int* px = g_cfg.collapsed ? &g_cfg.miniX : &g_cfg.x;
        int* py = g_cfg.collapsed ? &g_cfg.miniY : &g_cfg.y;
        if (*px != INT_MIN && *py != INT_MIN)
        {
            posX = *px;
            posY = *py;
        }
        else
        {
            RECT work = { 0, 0, 1440, 900 };
            SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
            posX = work.right - (int)g_lay.winW - (int)(40 * g_s);
            posY = work.top + (int)(40 * g_s);
            if (posX < work.left) posX = work.left;
            if (posY < work.top)  posY = work.top;
            *px = posX;
            *py = posY;
        }
    }

    DWORD exStyle = WS_EX_LAYERED | WS_EX_TOOLWINDOW;
    if (g_cfg.topMost) exStyle |= WS_EX_TOPMOST;
    if (g_cfg.clickThrough) exStyle |= WS_EX_TRANSPARENT;

    g_hwnd = CreateWindowExW(exStyle, WND_CLASS, WND_TITLE, WS_POPUP,
                             posX, posY, (int)g_lay.winW, (int)g_lay.winH,
                             nullptr, nullptr, hInst, nullptr);
    if (!g_hwnd)
    {
        MessageBoxW(nullptr, L"窗口创建失败。", WND_TITLE, MB_ICONERROR);
        return 1;
    }

    ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
    UpdateWindow(g_hwnd);
    RepaintNow();
    AddTrayIcon();
    SetTimer(g_hwnd, 1, 200, nullptr);
    FloatActivity();      // 闲置计时从现在开始算，别一启动就淡

// 全局 F10 截屏（可在菜单里关掉）
    if (g_cfg.shotKey) ShotHotkeyRegister(g_hwnd);

    // 测试用：ASANINFO_OPEN=accounts 启动就直接停在账号页（截图核对界面用）
    {
        wchar_t buf[32] = { 0 };
        if (GetEnvironmentVariableW(L"ASANINFO_OPEN", buf, 32) > 0 &&
            _wcsicmp(buf, L"accounts") == 0)
        {
            AccViewSet(true);
        }
    }

    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }

    ReleaseBrushes();
    if (g_fmt.brand)  g_fmt.brand->Release();
    if (g_fmt.ui10)   g_fmt.ui10->Release();
    if (g_fmt.ui12)   g_fmt.ui12->Release();
    if (g_fmt.ui12b)  g_fmt.ui12b->Release();
    if (g_fmt.ui13b)  g_fmt.ui13b->Release();
    if (g_fmt.mono12) g_fmt.mono12->Release();
    if (g_fmt.mono10) g_fmt.mono10->Release();
    if (g_rt)  g_rt->Release();
    if (g_dw)  g_dw->Release();
    if (g_d2d) g_d2d->Release();
    ReleaseDib();
    if (mutex) CloseHandle(mutex);

    return 0;
}