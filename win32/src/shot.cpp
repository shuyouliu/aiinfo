// 截屏：F10 一键把整个屏幕存成 PNG，同时放进剪贴板
// 不用另开窗口做框选——本进程里新建顶层/子窗口曾经踩过 CreateWindowExW 1400，
// 这里只走 GDI 抓屏 + WIC 写盘，零新窗口，最稳。
#include "common.h"
#include <wincodec.h>
#include <shlobj.h>

// 自己写 GUID，省得为 windowscodecs 里的符号纠结链接
static const GUID kClsidWICImagingFactory =
    { 0xcacaf262, 0x9370, 0x4615, { 0xa1, 0x3b, 0x9f, 0x55, 0x39, 0xda, 0x4c, 0x0a } };
static const GUID kGuidPngContainer =
    { 0x1b7cfaf4, 0x713f, 0x473c, { 0xbb, 0xcd, 0x61, 0x37, 0x42, 0x5f, 0xae, 0xaf } };

static bool s_hotkeyOn  = false;
static bool s_comReady   = false;

// 排障用：设了 ASANINFO_SHOTLOG=<文件路径> 才写，正常跑不产生任何 IO
static void ShotLog(const std::wstring& line)
{
    wchar_t path[MAX_PATH * 2];
    DWORD n = GetEnvironmentVariableW(L"ASANINFO_SHOTLOG", path, MAX_PATH * 2);
    if (n == 0 || n >= MAX_PATH * 2) return;

    HANDLE f = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;

    std::wstring s = line + L"\r\n";
    int bytes = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    if (bytes > 0)
    {
        std::string utf8((size_t)bytes, '\0');
        WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), &utf8[0], bytes, nullptr, nullptr);
        DWORD wrote = 0;
        WriteFile(f, utf8.data(), (DWORD)utf8.size(), &wrote, nullptr);
    }
    CloseHandle(f);
}

// ------------------------------------------------------------------ 剪贴板
static bool CopyBitmapToClipboard(HBITMAP bmp, int w, int h)
{
    const int stride = ((w * 24 + 31) / 32) * 4;
    const int pixels = stride * h;
    const int total  = (int)sizeof(BITMAPINFOHEADER) + pixels;

    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, (SIZE_T)total);
    if (!mem) return false;
    void* dst = GlobalLock(mem);
    if (!dst) { GlobalFree(mem); return false; }

    BITMAPINFOHEADER* bih = (BITMAPINFOHEADER*)dst;
    ZeroMemory(bih, sizeof(BITMAPINFOHEADER));
    bih->biSize        = sizeof(BITMAPINFOHEADER);
    bih->biWidth       = w;
    bih->biHeight      = h;          // 正数 = 自下而上，CF_DIB 要的就是这个方向
    bih->biPlanes      = 1;
    bih->biBitCount    = 24;
    bih->biCompression = BI_RGB;
    bih->biSizeImage   = (DWORD)pixels;

    bool ok = false;
    HDC dc = CreateCompatibleDC(nullptr);
    if (dc)
    {
        void* bits = (BYTE*)dst + sizeof(BITMAPINFOHEADER);
        BITMAPINFO bi;
        ZeroMemory(&bi, sizeof(bi));
        bi.bmiHeader = *bih;
        ok = GetDIBits(dc, bmp, 0, (UINT)h, bits, &bi, DIB_RGB_COLORS) == h;
        DeleteDC(dc);
    }
    GlobalUnlock(mem);

    if (!ok) { GlobalFree(mem); return false; }

    if (!OpenClipboard(g_hwnd)) { GlobalFree(mem); return false; }
    EmptyClipboard();
    if (!SetClipboardData(CF_DIB, mem))
    {
        CloseClipboard();
        GlobalFree(mem);
        return false;
    }
    CloseClipboard();   // 成功后所有权归系统，不能再 GlobalFree
    return true;
}

// ------------------------------------------------------------------ PNG
static bool SavePng(HBITMAP bmp, const std::wstring& path)
{
    if (!s_comReady)
    {
        HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        s_comReady = SUCCEEDED(hr) || hr == RPC_E_CHANGED_MODE;
    }

    IWICImagingFactory* factory = nullptr;
    if (FAILED(CoCreateInstance(kClsidWICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_IWICImagingFactory, (void**)&factory)) || !factory)
        return false;

    bool ok = false;
    IWICBitmap*       frame = nullptr;
    IWICStream*       stream = nullptr;
    IWICBitmapEncoder* enc = nullptr;
    IWICBitmapFrameEncode* encFrame = nullptr;

    HRESULT hr = E_FAIL;

    hr = factory->CreateBitmapFromHBITMAP(bmp, nullptr, WICBitmapIgnoreAlpha, &frame);
    ShotLog(L"wic bitmap hr=" + FormatInt((long long)hr));
    if (SUCCEEDED(hr))
    {
        hr = factory->CreateStream(&stream);
        ShotLog(L"wic stream hr=" + FormatInt((long long)hr));
        if (SUCCEEDED(hr)) hr = stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE);
        ShotLog(L"wic initstream hr=" + FormatInt((long long)hr));
        if (SUCCEEDED(hr)) hr = factory->CreateEncoder(kGuidPngContainer, nullptr, &enc);
        ShotLog(L"wic encoder hr=" + FormatInt((long long)hr));
        if (SUCCEEDED(hr)) hr = enc->Initialize(stream, WICBitmapEncoderNoCache);
        ShotLog(L"wic enc-init hr=" + FormatInt((long long)hr));
        if (SUCCEEDED(hr)) hr = enc->CreateNewFrame(&encFrame, nullptr);
        ShotLog(L"wic newframe hr=" + FormatInt((long long)hr));
    }

    if (SUCCEEDED(hr) && encFrame)
    {
        UINT w = 0, h = 0;
        frame->GetSize(&w, &h);
        WICPixelFormatGUID fmt = GUID_WICPixelFormat24bppBGR;

        hr = encFrame->Initialize(nullptr);
        ShotLog(L"wic frame-init hr=" + FormatInt((long long)hr));
        if (SUCCEEDED(hr)) hr = encFrame->SetSize(w, h);
        ShotLog(L"wic setsize hr=" + FormatInt((long long)hr));
        if (SUCCEEDED(hr)) hr = encFrame->SetPixelFormat(&fmt);
        ShotLog(L"wic setfmt hr=" + FormatInt((long long)hr));
        if (SUCCEEDED(hr)) hr = encFrame->WriteSource(frame, nullptr);
        ShotLog(L"wic writesource hr=" + FormatInt((long long)hr));
        if (SUCCEEDED(hr)) hr = encFrame->Commit();
        ShotLog(L"wic frame-commit hr=" + FormatInt((long long)hr));
        if (SUCCEEDED(hr)) hr = enc->Commit();
        ShotLog(L"wic enc-commit hr=" + FormatInt((long long)hr));
        ok = SUCCEEDED(hr);
    }

    if (encFrame) encFrame->Release();
    if (enc)      enc->Release();
    if (stream)   stream->Release();
    if (frame)    frame->Release();
    factory->Release();
    if (!ok) DeleteFileW(path.c_str());   // 编码失败别留半截坏文件
    return ok;
}

// ------------------------------------------------------------------ 主流程
void ShotTake()
{
    static bool busy = false;
    if (busy) return;

    const int vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
    const int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    const int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    const int vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (vw <= 0 || vh <= 0) { UiSetToast(L"截屏失败：读不到屏幕尺寸"); return; }

    busy = true;

    // 置顶小窗会把自己也截进去，先藏一下；截完原样显示回来，不抢焦点
    const bool wasVisible = IsWindowVisible(g_hwnd) != FALSE;
    if (wasVisible) ShowWindow(g_hwnd, SW_HIDE);
    if (wasVisible) Sleep(160);

    HDC     screenDC = GetDC(nullptr);
    HDC     memDC    = nullptr;
    HBITMAP bmp      = nullptr;
    HGDIOBJ oldBmp   = nullptr;
    bool    captured = false;

    if (screenDC)
    {
        memDC = CreateCompatibleDC(screenDC);
        if (memDC)
        {
            bmp = CreateCompatibleBitmap(screenDC, vw, vh);
            if (bmp)
            {
                oldBmp = SelectObject(memDC, bmp);
                captured = BitBlt(memDC, 0, 0, vw, vh, screenDC, vx, vy, SRCCOPY) != FALSE;
                ShotLog(L"bitblt captured=" + std::wstring(captured ? L"1" : L"0") +
                        L" err=" + FormatInt(GetLastError()) +
                        L" rect=" + FormatInt(vx) + L"," + FormatInt(vy) + L"," +
                        FormatInt(vw) + L"x" + FormatInt(vh));
            }
        }
    }

    std::wstring savedPath;
    bool copied = false;

    if (captured)
    {
        SYSTEMTIME st;
        GetLocalTime(&st);

        std::wstring dir = StoreDir() + L"\\shots";
        SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);

        wchar_t name[64];
        _snwprintf(name, 64, L"\\shot-%04d%02d%02d-%02d%02d%02d.png",
                   st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
        name[63] = L'\0';
        savedPath = dir + name;

        if (!SavePng(bmp, savedPath)) savedPath.clear();
        copied = CopyBitmapToClipboard(bmp, vw, vh);
        ShotLog(L"save=" + (savedPath.empty() ? std::wstring(L"0") : savedPath) +
                L" clip=" + (copied ? L"1" : L"0"));
    }

    if (memDC)
    {
        if (oldBmp) SelectObject(memDC, oldBmp);
        DeleteDC(memDC);
    }
    if (bmp)      DeleteObject(bmp);
    if (screenDC) ReleaseDC(nullptr, screenDC);

    if (wasVisible)
    {
        ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
        SetWindowPos(g_hwnd, g_cfg.topMost ? HWND_TOPMOST : HWND_NOTOPMOST,
                     0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    busy = false;

    if (!captured)
    {
        ShotLog(L"fail: no capture");
        UiSetToast(L"截屏失败：抓不到屏幕内容");
    }
    else if (copied)
    {
        UiSetToast(savedPath.empty() ? L"已截屏，图片在剪贴板"
                                     : L"已截屏，图片在剪贴板 · " + savedPath);
    }
    else
    {
        UiSetToast(savedPath.empty() ? L"截屏失败：写盘和剪贴板都没成功"
                                     : L"已截屏：图片存在 " + savedPath);
    }

    RepaintNow();
}

// ------------------------------------------------------------------ 全局热键
bool ShotHotkeyRegister(HWND hwnd)
{
    if (s_hotkeyOn) return true;
    if (!hwnd) return false;

    // 先摘干净再注册，避免同一进程里重复注册
    UnregisterHotKey(hwnd, kShotHotkeyId);
    s_hotkeyOn = RegisterHotKey(hwnd, kShotHotkeyId, 0, VK_F10) != FALSE;
    return s_hotkeyOn;
}

void ShotHotkeyUnregister(HWND hwnd)
{
    if (!s_hotkeyOn) return;
    UnregisterHotKey(hwnd, kShotHotkeyId);
    s_hotkeyOn = false;
}

bool ShotHotkeyActive()
{
    return s_hotkeyOn;
}