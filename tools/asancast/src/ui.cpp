// 阿三投屏 - 窗口与绘制（Direct2D + DWrite）
#include "common.h"
#include <commdlg.h>

namespace {

constexpr wchar_t kWndClass[] = L"AsanCastWnd";
constexpr UINT kMsgFitPhone = WM_APP + 11;   // 收到手机尺寸，把窗口调成同一比例
constexpr UINT kMsgRotate = WM_APP + 12;     // 收到手机屏幕方向，画面转正
constexpr int kTimerPull = 1;
constexpr int kTimerStat = 2;
constexpr int kTimerIdle = 3;
constexpr UINT_PTR kTimerIdPull = 1;
constexpr UINT_PTR kTimerIdStat = 2;
constexpr UINT_PTR kTimerIdIdle = 3;

HINSTANCE g_inst = nullptr;
HWND g_hwnd = nullptr;
ID2D1Factory* g_d2d = nullptr;
IDWriteFactory* g_dw = nullptr;
ID2D1HwndRenderTarget* g_rt = nullptr;

IDWriteTextFormat* g_tfTitle = nullptr;
IDWriteTextFormat* g_tfBody = nullptr;
IDWriteTextFormat* g_tfSmall = nullptr;
IDWriteTextFormat* g_tfList = nullptr;    // 文件列表用：左对齐

ID2D1Bitmap* g_qrBmp = nullptr;
int g_qrModules = 0;
char g_qrText[256] = {0};        // 当前画在屏上的二维码内容
char g_qrPair[256] = {0};        // 投屏配对码 asancast://pair?...
char g_qrWifi[256] = {0};        // WiFi 连接码 WIFI:T:WPA;S:...;P:...;;
bool g_showWifiCode = false;     // 二维码切换：false=投屏码 true=WiFi码
WifiInfo g_wifi = {};
WifiInfo g_saved[16] = {};
int g_savedCount = 0;
DWORD g_wifiTick = 0;
unsigned short g_qrPort = kDefaultPort;

ID2D1Bitmap* g_vidBmp = nullptr;
int g_vidW = 0;
int g_vidH = 0;
unsigned long long g_lastSeq = 0;

float g_scale = 1.0f;
bool g_fullscreen = false;
bool g_topmost = false;
WINDOWPLACEMENT g_placePrev = {sizeof(WINDOWPLACEMENT)};
LONG g_stylePrev = 0;

// 统计
DWORD g_lastStatTick = 0;
LONG g_prevFrames = 0;
LONG g_prevBytes = 0;
double g_fps = 0.0;
double g_mbps = 0.0;
ConnState g_uiState = CS_IDLE;

// 收文件列表：绘制时记下每行位置，点中哪行就另存哪个
struct FileHitRow {
    D2D1_RECT_F rc;
    int id;
    wchar_t name[160];
};

FileHitRow g_fileHit[4];
int g_fileHitCount = 0;
double g_fitRatio = 0.0;       // 上次按手机比例适配窗口时的宽高比；0 表示还没适配过
bool g_userResized = false;    // 用户自己拖过窗口，不再自动调
int g_rotDeg = 0;              // 手机报来的显示角度：画面要顺时针转多少度才正

bool g_showWifiPwd = false;    // WiFi 密码默认不展示，点按钮才展开
D2D1_RECT_F g_wifiBtnRc = D2D1::RectF(0.0f, 0.0f, 0.0f, 0.0f);
bool g_wifiBtnValid = false;

int g_winHBeforeWifi = 0;      // 展开 WiFi 列表前的高度，收起时还原
int g_winTopBeforeWifi = 0;

// 展开 WiFi 密码时把窗口拉到工作区高度，尽量一屏列出所有已保存的 WiFi；收起时还原。
void FitWindowForWifiList(HWND hwnd, bool expand)
{
    RECT wr;
    if (!GetWindowRect(hwnd, &wr)) return;
    int winW = wr.right - wr.left;
    int winH = wr.bottom - wr.top;

    if (expand) {
        HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi;
        mi.cbSize = sizeof(mi);
        if (!GetMonitorInfoW(mon, &mi)) return;
        int workTop = mi.rcWork.top;
        int workH = mi.rcWork.bottom - mi.rcWork.top;
        int target = (int)(workH * 0.94f);
        if (target <= winH + 8) return;                  // 本身就够高，不动
        if (g_winHBeforeWifi == 0) {
            g_winHBeforeWifi = winH;
            g_winTopBeforeWifi = wr.top;
        }
        int top = wr.top;
        if (top + target > mi.rcWork.bottom) top = mi.rcWork.bottom - target;
        if (top < workTop) top = workTop;
        SetWindowPos(hwnd, nullptr, wr.left, top, winW, target,
                     SWP_NOZORDER | SWP_NOACTIVATE);
    } else {
        if (g_winHBeforeWifi <= 0) return;
        SetWindowPos(hwnd, nullptr, wr.left, g_winTopBeforeWifi, winW, g_winHBeforeWifi,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        g_winHBeforeWifi = 0;
    }
}

D2D1_COLOR_F Rgb(UINT32 rgb)
{
    D2D1_COLOR_F c;
    c.r = ((rgb >> 16) & 0xFF) / 255.0f;
    c.g = ((rgb >> 8) & 0xFF) / 255.0f;
    c.b = (rgb & 0xFF) / 255.0f;
    c.a = 1.0f;
    return c;
}

// 渲染目标固定 96 DPI：这样 1 DIP == 1 像素，和 GetClientRect 得到的 cw/ch 是同一套单位。
// 不这么写，系统缩放 125%/150% 时 D2D 会把所有坐标再乘一遍缩放比例，二维码和文字会按比例
// 放大到窗口外面去，右下角被裁掉——这就是之前"二维码看不全"的真正原因。
D2D1_RENDER_TARGET_PROPERTIES RtProps()
{
    return D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_DEFAULT,
        D2D1::PixelFormat(DXGI_FORMAT_UNKNOWN, D2D1_ALPHA_MODE_UNKNOWN),
        96.0f, 96.0f);
}

void SafeRelease(IUnknown** p)
{
    if (*p) {
        (*p)->Release();
        *p = nullptr;
    }
}

void CreateTextFormats()
{
    if (!g_dw) return;
    SafeRelease((IUnknown**)&g_tfTitle);
    SafeRelease((IUnknown**)&g_tfBody);
    SafeRelease((IUnknown**)&g_tfSmall);
    SafeRelease((IUnknown**)&g_tfList);

    g_dw->CreateTextFormat(L"Microsoft YaHei", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
                           DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                           26.0f * g_scale, L"zh-CN", &g_tfTitle);
    g_dw->CreateTextFormat(L"Microsoft YaHei", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
                           DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                           16.0f * g_scale, L"zh-CN", &g_tfBody);
    g_dw->CreateTextFormat(L"Microsoft YaHei", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
                           DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                           13.0f * g_scale, L"zh-CN", &g_tfSmall);

    IDWriteTextFormat* all[3] = {g_tfTitle, g_tfBody, g_tfSmall};
    for (int i = 0; i < 3; ++i) {
        if (all[i]) {
            all[i]->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            all[i]->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            all[i]->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        }
    }

    // 文件列表：左边贴齐、右边按矩形裁掉，长文件名不会顶穿窗口
    g_dw->CreateTextFormat(L"Microsoft YaHei", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
                           DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                           13.0f * g_scale, L"zh-CN", &g_tfList);
    if (g_tfList) {
        g_tfList->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
        g_tfList->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        g_tfList->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    }
}

void DrawTextAt(const wchar_t* text, IDWriteTextFormat* fmt, const D2D1_RECT_F& rc, UINT32 rgb)
{
    if (!g_rt || !fmt || !text) return;
    ID2D1SolidColorBrush* brush = nullptr;
    g_rt->CreateSolidColorBrush(Rgb(rgb), &brush);
    if (brush) {
        g_rt->DrawTextW(text, (UINT32)wcslen(text), fmt, rc, brush);
        brush->Release();
    }
}

// 文件大小/时间的小文本（界面线程单线程用，静态缓冲够）
const wchar_t* SizeText(unsigned long long bytes)
{
    static wchar_t buf[64];
    if (bytes >= 1024ull * 1024ull * 1024ull) swprintf_s(buf, L"%.1f GB", (double)bytes / 1073741824.0);
    else if (bytes >= 1024ull * 1024ull) swprintf_s(buf, L"%.1f MB", (double)bytes / 1048576.0);
    else if (bytes >= 1024ull) swprintf_s(buf, L"%.0f KB", (double)bytes / 1024.0);
    else swprintf_s(buf, L"%llu B", bytes);
    return buf;
}

const wchar_t* AgoText(unsigned int sec)
{
    static wchar_t buf[64];
    if (sec < 60) swprintf_s(buf, L"刚刚");
    else if (sec < 3600) swprintf_s(buf, L"%u 分钟前", sec / 60);
    else swprintf_s(buf, L"%u 小时前", sec / 3600);
    return buf;
}

// 把模块矩阵做成 1 像素/模块的小位图，绘制时用最近邻放大，边缘干净
void BuildQrBitmap()
{
    SafeRelease((IUnknown**)&g_qrBmp);
    g_qrModules = 0;

    std::vector<uint8_t> mods;
    int size = 0;
    if (!QrBuild(g_qrText, &mods, &size)) {
        WriteLogA("qr: build failed");
        return;
    }

    const int quiet = 4;
    int dim = size + quiet * 2;
    std::vector<uint32_t> px((size_t)dim * dim, 0xFFFFFFFFu);   // 白
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            if (mods[(size_t)y * size + x]) px[(size_t)(y + quiet) * dim + (x + quiet)] = 0xFF000000u;
        }
    }

    D2D1_BITMAP_PROPERTIES props = D2D1::BitmapProperties(
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), 96.0f, 96.0f);

    if (g_rt) {
        g_rt->CreateBitmap(D2D1::SizeU((UINT32)dim, (UINT32)dim), px.data(), (UINT32)dim * 4, props, &g_qrBmp);
        if (g_qrBmp) g_qrModules = dim;
    }
}

// WiFi 二维码里的特殊字符要转义，否则扫描器会把 ; 当成字段分隔符
std::string EscWifi(const std::string& in)
{
    std::string out;
    for (size_t i = 0; i < in.size(); ++i) {
        char c = in[i];
        if (c == '\\' || c == ';' || c == ',' || c == ':' || c == '"') out.push_back('\\');
        out.push_back(c);
    }
    return out;
}

// 查一次当前 WiFi，并生成 WiFi 连接码
void RefreshWifiInfo()
{
    WifiQueryCurrent(&g_wifi);
    // 保存过的 WiFi 全部读出来，界面上逐条列出（不再只显示第一条）
    g_savedCount = WifiListSaved(g_saved, 16);

    // 二维码优先用"当前连接"的网；没连无线就用本机保存过的第一个，
    // 这样插网线的时候按 W 也能扫出一张能用的 WiFi 码
    g_qrWifi[0] = '\0';
    const WifiInfo* src = nullptr;
    if (g_wifi.connected && !g_wifi.ssid.empty()) src = &g_wifi;
    else if (g_savedCount > 0) src = &g_saved[0];

    if (src && !src->ssid.empty()) {
        std::string t = "WIFI:T:WPA;S:";
        t += EscWifi(src->ssid);
        t += ";P:";
        t += EscWifi(src->password);
        t += ";;";
        strncpy_s(g_qrWifi, sizeof(g_qrWifi), t.c_str(), _TRUNCATE);
    }
    g_wifiTick = GetTickCount();
}

// 按当前模式切换二维码内容并重画
void ApplyQrMode()
{
    bool wifiMode = g_showWifiCode && g_qrWifi[0] != '\0';
    const char* want = wifiMode ? g_qrWifi : g_qrPair;
    if (want[0] == '\0') return;
    if (strcmp(g_qrText, want) != 0) {
        strncpy_s(g_qrText, sizeof(g_qrText), want, _TRUNCATE);
        BuildQrBitmap();
    }
    if (g_hwnd) InvalidateRect(g_hwnd, nullptr, FALSE);
}

// 复制文本到剪贴板
void CopyToClipboard(const std::wstring& s)
{
    if (s.empty() || !OpenClipboard(g_hwnd)) return;
    EmptyClipboard();
    size_t bytes = (s.size() + 1) * sizeof(wchar_t);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (mem) {
        void* dst = GlobalLock(mem);
        if (dst) {
            memcpy(dst, s.c_str(), bytes);
            GlobalUnlock(mem);
            if (SetClipboardData(CF_UNICODETEXT, mem)) mem = nullptr;   // 所有权交给系统
        }
    }
    CloseClipboard();
    if (mem) GlobalFree(mem);
}

void EnsureRenderTarget()
{
    if (!g_rt && g_d2d && g_hwnd) {
        RECT rc;
        GetClientRect(g_hwnd, &rc);
        D2D1_SIZE_U size = D2D1::SizeU((UINT32)(rc.right - rc.left), (UINT32)(rc.bottom - rc.top));
        if (size.width == 0 || size.height == 0) return;
        g_d2d->CreateHwndRenderTarget(
            RtProps(),
            D2D1::HwndRenderTargetProperties(g_hwnd, size, D2D1_PRESENT_OPTIONS_IMMEDIATELY),
            &g_rt);
        if (g_rt) {
            g_rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
            g_rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);
        }
        BuildQrBitmap();
    }
}

void ResizeRenderTarget()
{
    if (!g_rt || !g_hwnd) return;
    RECT rc;
    GetClientRect(g_hwnd, &rc);
    g_rt->Resize(D2D1::SizeU((UINT32)(rc.right - rc.left), (UINT32)(rc.bottom - rc.top)));
}

void PaintIdle(float cw, float ch)
{
    const float s = g_scale;
    const float cx = cw * 0.5f;

    const float titleH = 44.0f * s;
    float lineH = 24.0f * s;
    float gap = 8.0f * s;

    float topPad = ch * 0.035f;
    if (topPad < 12.0f * s) topPad = 12.0f * s;

    DrawTextAt(kAppName, g_tfTitle, D2D1::RectF(0.0f, topPad, cw, topPad + titleH), 0xFFFFFF);

    // 底部文字块高度固定（提示 + 电脑地址 + WiFi 名 + 密码 + 底栏），
    // 剩下的全部给二维码 —— 窗口怎么变，二维码都完整落在客户区里。
    // 注意 lineH / gap 本身已经乘过 s，这里不能再整体乘一遍。
    // 底部文字块：提示(1 行) + 电脑地址(1 行) + WiFi 若干行。
    // 已连接：当前 SSID + 密码 + 其余保存过的网；未连接：一行提示 + 全部保存过的网。
    // 收过的文件：最多列 3 条，点一下弹另存为
    FileItemView files[3];
    const int nFiles = FileListSnapshot(files, 3);
    const int fileLines = (nFiles > 0) ? (1 + nFiles) : 0;

    int savedOther = 0;
    for (int i = 0; i < g_savedCount; ++i) {
        if (g_wifi.connected && g_saved[i].ssid == g_wifi.ssid) continue;
        ++savedOther;
    }
    const int wifiTotal = g_wifi.connected ? savedOther
                                           : (g_savedCount > 0 ? g_savedCount : 1);
    // 密码默认不显示，只有点了「查看 WiFi 密码」才展开
    int wifiShow = 0;
    bool wifiMore = false;
    int wifiLines = 0;
    const int wifiHead = g_showWifiPwd ? (g_wifi.connected ? 2 : 1) : 0;
    // 已保存的 WiFi 多于常规能排下的行数时切紧凑排版：行矮一点、字小一点，
    // 让一屏尽量把全部密码列出来，而不是只给一句"另有 N 个"。
    bool wifiCompact = false;
    if (g_showWifiPwd) {
        // 4 = 提示行 + 电脑地址行 + 手机 App 提示行 + 按钮行
        const int base = 4 + wifiHead + fileLines;
        int lineCap = 16;                             // 常规行高下最多排 16 行信息
        if (wifiTotal > lineCap - base) {
            wifiCompact = true;
            lineCap = 23;                             // 紧凑行高能排 23 行
            lineH = 18.0f * s;
            gap = 4.0f * s;
        }
        int room = lineCap - base;
        if (room < 1) room = 1;
        wifiShow = wifiTotal;
        if (wifiShow > room) {
            wifiShow = room - 1;                  // 实在放不下才留一行写"另有 N 个"
            if (wifiShow < 1) wifiShow = 1;
            wifiMore = true;
        }
        wifiLines = wifiHead + wifiShow + (wifiMore ? 1 : 0);
    }
    IDWriteTextFormat* wifiTf = wifiCompact ? g_tfSmall : g_tfBody;
    // 2 = 提示行 + 电脑地址行；1 = 手机 App 提示行；1 = WiFi 按钮；+1 缓冲
    const int infoLines = 2 + 1 + 1 + wifiLines + fileLines + 1;

    const float textBlock = 26.0f * s + (lineH + gap) * (float)infoLines + 22.0f * s;
    const float qyTop = topPad + titleH + 12.0f * s;
    const float availH = ch - qyTop - textBlock;
    const float availW = cw - 72.0f * s;

    float qr = availW < availH ? availW : availH;
    if (qr > 420.0f * s) qr = 420.0f * s;
    if (qr < 110.0f) qr = 110.0f;

    const float qx = cx - qr * 0.5f;
    const float qy = qyTop;

    {   // 布局自检：只打印一次，便于回看日志确认没越界
        static bool s_logged = false;
        if (!s_logged) {
            s_logged = true;
            char line[256];
            sprintf_s(line, sizeof(line),
                      "layout: client=%.0fx%.0f scale=%.2f qr=%.0f at (%.0f,%.0f) bottom=%.0f block=%.0f",
                      cw, ch, s, qr, qx, qy, qy + qr, textBlock);
            WriteLogA(line);
        }
    }

    if (g_qrBmp) {
        g_rt->DrawBitmap(g_qrBmp, D2D1::RectF(qx, qy, qx + qr, qy + qr), 1.0f,
                         D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
    } else {
        ID2D1SolidColorBrush* b = nullptr;
        g_rt->CreateSolidColorBrush(Rgb(0x333333), &b);
        if (b) {
            g_rt->FillRectangle(D2D1::RectF(qx, qy, qx + qr, qy + qr), b);
            b->Release();
        }
    }

    float y = qy + qr + 14.0f * s;

    bool wifiMode = g_showWifiCode && g_qrWifi[0] != '\0';
    DrawTextAt(wifiMode ? L"手机相机扫一下，直接连这个 WiFi"
                        : L"手机扫一扫，点开就能投屏",
               g_tfBody, D2D1::RectF(0.0f, y, cw, y + 26.0f * s), 0xE0E0E0);
    y += 26.0f * s + gap;

    {   // 电脑地址：始终按投屏码里的 IP 显示，切到 WiFi 码也不影响
        std::string t(g_qrPair);
        size_t h = t.find("h=");
        size_t p = t.find("&p=");
        std::string ips = (h != std::string::npos && p != std::string::npos)
                              ? t.substr(h + 2, p - h - 2) : t;
        int extra = 0;
        std::string first = ips;
        size_t comma = ips.find(',');
        if (comma != std::string::npos) {
            first = ips.substr(0, comma);
            for (size_t i = 0; i < ips.size(); ++i) if (ips[i] == ',') ++extra;
        }
        wchar_t addr[256];
        if (extra > 0)
            swprintf_s(addr, L"电脑地址  %hs:%u（另有 %d 个备用）",
                       first.c_str(), (unsigned)g_qrPort, extra);
        else
            swprintf_s(addr, L"电脑地址  %hs:%u", first.c_str(), (unsigned)g_qrPort);
        DrawTextAt(addr, g_tfBody, D2D1::RectF(0.0f, y, cw, y + lineH), 0x7FD4FF);
    }
    y += lineH + gap;

    // 手机端 App：电脑这边 exe 已经装好了，只需告诉用户手机去哪装，不引导站外下载
    DrawTextAt(L"手机端 App：应用商店搜索「阿三投屏」即可下载", g_tfSmall,
               D2D1::RectF(0.0f, y, cw, y + lineH), 0x9AA0A6);
    y += lineH + gap;

    // —— WiFi 密码按钮：默认不展示密码，点这里才展开明细
    {
        wchar_t btnText[128];
        if (g_showWifiPwd) {
            swprintf_s(btnText, L"收起 WiFi 密码");
        } else if (g_wifi.connected) {
            std::wstring wssid = Widen(g_wifi.ssid);
            swprintf_s(btnText, L"查看 WiFi 密码（当前 %ls）", wssid.c_str());
        } else if (g_savedCount > 0) {
            swprintf_s(btnText, L"查看 WiFi 密码（本机存了 %d 个）", g_savedCount);
        } else {
            swprintf_s(btnText, L"查看 WiFi 密码");
        }

        const float bh = 38.0f * s;
        const float bw = 300.0f * s;
        D2D1_RECT_F br = D2D1::RectF(cx - bw * 0.5f, y, cx + bw * 0.5f, y + bh);
        g_wifiBtnRc = br;
        g_wifiBtnValid = true;

        ID2D1SolidColorBrush* bb = nullptr;
        g_rt->CreateSolidColorBrush(Rgb(g_showWifiPwd ? 0x2B4A63 : 0x24506E), &bb);
        if (bb) {
            D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(br, 8.0f * s, 8.0f * s);
            g_rt->FillRoundedRectangle(rr, bb);
            bb->Release();
        }
        DrawTextAt(btnText, g_tfBody, br, g_showWifiPwd ? 0xBFE8FF : 0xFFFFFF);
        y += bh + gap;
    }

    if (g_showWifiPwd && g_wifi.connected) {
        std::wstring wssid = Widen(g_wifi.ssid);
        wchar_t w1[320];
        swprintf_s(w1, L"当前 WiFi  %ls", wssid.c_str());
        DrawTextAt(w1, wifiTf, D2D1::RectF(0.0f, y, cw, y + lineH), 0xB8F0C0);
        y += lineH + gap;

        wchar_t w2[320];
        if (g_wifi.hasKey) {
            std::wstring wpwd = Widen(g_wifi.password);
            swprintf_s(w2, L"密码  %ls", wpwd.c_str());
        } else {
            swprintf_s(w2, L"密码  读不到（试试以管理员身份运行）");
        }
        DrawTextAt(w2, wifiTf, D2D1::RectF(0.0f, y, cw, y + lineH), 0xFFD479);
        y += lineH + gap;
    } else if (g_showWifiPwd) {
        wchar_t h1[320];
        if (g_savedCount > 0)
            swprintf_s(h1, L"电脑走有线，本机存了 %d 个 WiFi", g_savedCount);
        else
            swprintf_s(h1, L"电脑走有线，本机没存过 WiFi");
        DrawTextAt(h1, g_tfSmall, D2D1::RectF(0.0f, y, cw, y + lineH), 0xFF9E9E);
        y += lineH + gap;
    }

    if (g_showWifiPwd) {   // 保存过的 WiFi 逐条列出（当前连接的那个上面已经单列，这里跳过）
        int shown = 0;
        for (int i = 0; i < g_savedCount && shown < wifiShow; ++i) {
            if (g_wifi.connected && g_saved[i].ssid == g_wifi.ssid) continue;
            std::wstring wname = Widen(g_saved[i].ssid);
            wchar_t w1[512];
            if (g_saved[i].hasKey && !g_saved[i].password.empty()) {
                std::wstring wpwd = Widen(g_saved[i].password);
                swprintf_s(w1, L"%ls    密码  %ls", wname.c_str(), wpwd.c_str());
            } else {
                swprintf_s(w1, L"%ls    密码  读不到（试试以管理员身份运行）", wname.c_str());
            }
            DrawTextAt(w1, wifiTf, D2D1::RectF(0.0f, y, cw, y + lineH), 0xFFD479);
            y += lineH + gap;
            ++shown;
        }
        if (wifiMore) {
            wchar_t w1[160];
            swprintf_s(w1, L"另有 %d 个已保存的 WiFi 没显示", wifiTotal - wifiShow);
            DrawTextAt(w1, g_tfSmall, D2D1::RectF(0.0f, y, cw, y + lineH), 0x8A8A8A);
            y += lineH + gap;
        } else if (shown == 0 && wifiShow > 0) {
            DrawTextAt(L"—", g_tfSmall, D2D1::RectF(0.0f, y, cw, y + lineH), 0x8A8A8A);
            y += lineH + gap;
        }
    }

    // 收过的文件：列出来，点一下就能另存到别处
    g_fileHitCount = 0;
    if (nFiles > 0) {
        DrawTextAt(L"最近收到的文件（点一下可另存）", g_tfSmall,
                   D2D1::RectF(0.0f, y, cw, y + lineH), 0x8A8A8A);
        y += lineH + gap;

        for (int i = 0; i < nFiles && i < 3; ++i) {
            wchar_t line[512];
            swprintf_s(line, L"%s    %s · %s", files[i].name,
                       SizeText(files[i].bytes), AgoText(files[i].secAgo));
            D2D1_RECT_F rc = D2D1::RectF(24.0f * s, y, cw - 24.0f * s, y + lineH);
            DrawTextAt(line, g_tfList, rc, 0xBFE8FF);
            g_fileHit[g_fileHitCount].rc = rc;
            g_fileHit[g_fileHitCount].id = files[i].id;
            wcsncpy_s(g_fileHit[g_fileHitCount].name, files[i].name, _TRUNCATE);
            ++g_fileHitCount;
            y += lineH + gap;
        }
    }

    // 临时状态压在底栏上方，不参与主布局
    if (g_file.doneCount > 0 && nFiles == 0) {
        wchar_t f[256];
        swprintf_s(f, L"已收到 %d 个文件，默认存在「接收文件」目录", (int)g_file.doneCount);
        DrawTextAt(f, g_tfSmall, D2D1::RectF(0.0f, ch - 52.0f * s, cw, ch - 32.0f * s), 0x7FE08A);
    } else if (g_uiState == CS_WAITING) {
        DrawTextAt(L"手机已连上，等手机那边点「允许录屏」；允许后画面会自己出来", g_tfSmall,
                   D2D1::RectF(0.0f, ch - 52.0f * s, cw, ch - 32.0f * s), 0xFFC24D);
    }

    DrawTextAt(L"F11 全屏   Ctrl+T 置顶   W 切二维码   R 转方向   Ctrl+C 复制密码   Ctrl+Q 退出",
               g_tfSmall, D2D1::RectF(0.0f, ch - 30.0f * s, cw, ch - 6.0f * s), 0x8A8A8A);
}

void PaintVideo(float cw, float ch)
{
    if (!g_vidBmp || g_vidW <= 0 || g_vidH <= 0) {
        PaintIdle(cw, ch);
        return;
    }

    float vw = (float)g_vidW;
    float vh = (float)g_vidH;

    // 手机横过来的时候，采集还是那条竖缓冲，系统把画面转 90° 塞进去，
    // 这里按手机报来的角度转正。转 90/270 时视觉宽高要互换再算缩放。
    const bool swapxy = (g_rotDeg == 90 || g_rotDeg == 270);
    const float ew = swapxy ? vh : vw;      // 转正后的视觉宽
    const float eh = swapxy ? vw : vh;      // 转正后的视觉高

    float scale = cw / ew;
    if (eh * scale > ch) scale = ch / eh;
    const float dwv = ew * scale;
    const float dhv = eh * scale;
    const float dx = (cw - dwv) * 0.5f;
    const float dy = (ch - dhv) * 0.5f;
    const float cx = dx + dwv * 0.5f;
    const float cy = dy + dhv * 0.5f;

    D2D1_RECT_F dst;
    if (!swapxy) {
        dst = D2D1::RectF(dx, dy, dx + dwv, dy + dhv);
    } else {
        // 目标矩形按"旋转前"的宽高算，绕画面中心旋转后正好落在上面算的视觉区域里
        const float rawW = vw * scale;
        const float rawH = vh * scale;
        dst = D2D1::RectF(cx - rawW * 0.5f, cy - rawH * 0.5f, cx + rawW * 0.5f, cy + rawH * 0.5f);
    }

    if (g_rotDeg == 0) {
        g_rt->DrawBitmap(g_vidBmp, dst, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    } else {
        D2D1_MATRIX_3X2_F old;
        g_rt->GetTransform(&old);
        g_rt->SetTransform(D2D1::Matrix3x2F::Rotation((float)g_rotDeg, D2D1::Point2F(cx, cy)) * old);
        g_rt->DrawBitmap(g_vidBmp, dst, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        g_rt->SetTransform(old);
    }

    wchar_t info[192];
    swprintf_s(info, L"%hs   %dx%d   %.0ffps   %.1fMb/s", g_net.peer[0] ? g_net.peer : "手机",
               g_vidW, g_vidH, g_fps, g_mbps);
    D2D1_RECT_F rc = D2D1::RectF(12.0f * g_scale, ch - 26.0f * g_scale, cw - 12.0f * g_scale, ch - 4.0f * g_scale);
    ID2D1SolidColorBrush* bg = nullptr;
    g_rt->CreateSolidColorBrush(Rgb(0x000000), &bg);
    if (bg) {
        bg->SetOpacity(0.45f);
        g_rt->FillRectangle(D2D1::RectF(rc.left - 6.0f, rc.top - 3.0f, rc.right, rc.bottom + 3.0f), bg);
        bg->Release();
    }
    if (g_tfSmall) g_tfSmall->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
    DrawTextAt(info, g_tfSmall, rc, 0xD8D8D8);

    // 收文件时叠一行进度，压在状态条上方
    if (g_file.active) {
        int total = g_file.total;
        int got = g_file.got;
        float pct = (total > 0) ? ((float)got * 100.0f / (float)total) : 0.0f;
        if (pct > 100.0f) pct = 100.0f;
        wchar_t f[320];
        std::wstring curName = Widen(g_file.curName);
        swprintf_s(f, L"接收文件  %ls   %.0f%%   %.1f / %.1f MB",
                   curName.c_str(), pct,
                   (double)got / 1048576.0, (double)total / 1048576.0);
        D2D1_RECT_F rc2 = D2D1::RectF(rc.left, rc.top - 28.0f * g_scale, rc.right, rc.bottom - 28.0f * g_scale);
        ID2D1SolidColorBrush* bg2 = nullptr;
        g_rt->CreateSolidColorBrush(Rgb(0x000000), &bg2);
        if (bg2) {
            bg2->SetOpacity(0.55f);
            g_rt->FillRectangle(D2D1::RectF(rc2.left - 6.0f, rc2.top - 3.0f, rc2.right, rc2.bottom + 3.0f), bg2);
            bg2->Release();
        }
        DrawTextAt(f, g_tfSmall, rc2, 0x7FE08A);
    }

    if (g_tfSmall) g_tfSmall->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
}

void Paint()
{
    EnsureRenderTarget();
    if (!g_rt) return;

    RECT rc;
    GetClientRect(g_hwnd, &rc);
    float cw = (float)(rc.right - rc.left);
    float ch = (float)(rc.bottom - rc.top);
    if (cw <= 0.0f || ch <= 0.0f) return;

    NetStat st;
    NetGetStats(&st);
    g_uiState = (ConnState)st.state;

    g_rt->BeginDraw();
    g_rt->Clear(Rgb(0x000000));

    if (g_uiState == CS_STREAMING && g_vidBmp) PaintVideo(cw, ch);
    else PaintIdle(cw, ch);

    HRESULT hr = g_rt->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) {
        SafeRelease((IUnknown**)&g_rt);
        SafeRelease((IUnknown**)&g_qrBmp);
        SafeRelease((IUnknown**)&g_vidBmp);
        g_vidW = 0;
        g_vidH = 0;
        EnsureRenderTarget();
        static bool s_retry = false;   // 重建后立刻补画一帧，避免露出黑底
        if (g_rt && !s_retry) {
            s_retry = true;
            Paint();
            s_retry = false;
        }
    }
}

void PullLatestFrame()
{
    if (!g_rt) return;

    EnterCriticalSection(&g_frame.cs);
    bool fresh = g_frame.seq != g_lastSeq && g_frame.w > 0 && !g_frame.px.empty();
    int w = g_frame.w;
    int h = g_frame.h;
    const uint8_t* src = g_frame.px.data();
    if (fresh) g_lastSeq = g_frame.seq;
    LeaveCriticalSection(&g_frame.cs);

    if (!fresh) return;

    D2D1_BITMAP_PROPERTIES props = D2D1::BitmapProperties(
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.0f, 96.0f);

    if (!g_vidBmp || g_vidW != w || g_vidH != h) {
        SafeRelease((IUnknown**)&g_vidBmp);
        g_rt->CreateBitmap(D2D1::SizeU((UINT32)w, (UINT32)h), src, (UINT32)w * 4, props, &g_vidBmp);
        g_vidW = w;
        g_vidH = h;
        // 手机横竖切换后帧尺寸会变，窗口比例也要跟上；同比例的情况 FitToPhone 自己会挡掉
        if (g_hwnd) PostMessageW(g_hwnd, kMsgFitPhone, (WPARAM)w, (LPARAM)h);
    } else {
        g_vidBmp->CopyFromMemory(nullptr, src, (UINT32)w * 4);
    }
    InvalidateRect(g_hwnd, nullptr, FALSE);
}

void UpdateStats()
{
    NetStat st;
    NetGetStats(&st);
    DWORD now = GetTickCount();
    if (g_lastStatTick != 0) {
        DWORD dt = now - g_lastStatTick;
        if (dt >= 300) {
            LONG df = st.frames - g_prevFrames;
            LONG db = st.totalBytes - g_prevBytes;
            g_fps = df * 1000.0 / (double)dt;
            g_mbps = db * 1000.0 / (double)dt * 8.0 / 1000000.0;
            g_prevFrames = st.frames;
            g_prevBytes = st.totalBytes;
            g_lastStatTick = now;
        }
    } else {
        g_lastStatTick = now;
        g_prevFrames = st.frames;
        g_prevBytes = st.totalBytes;
    }

    // 状态变了刷一次，让二维码/画面切换及时
    if ((ConnState)st.state != g_uiState) {
        g_uiState = (ConnState)st.state;
        InvalidateRect(g_hwnd, nullptr, FALSE);
    }
}

void ToggleFullscreen()
{
    if (!g_fullscreen) {
        g_stylePrev = GetWindowLongW(g_hwnd, GWL_STYLE);
        g_placePrev.length = sizeof(g_placePrev);
        GetWindowPlacement(g_hwnd, &g_placePrev);

        MONITORINFO mi;
        mi.cbSize = sizeof(mi);
        GetMonitorInfoW(MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTONEAREST), &mi);
        SetWindowLongW(g_hwnd, GWL_STYLE, (g_stylePrev & ~(WS_CAPTION | WS_THICKFRAME)) | WS_POPUP);
        SetWindowPos(g_hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top,
                     mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top,
                     SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        g_fullscreen = true;
    } else {
        SetWindowLongW(g_hwnd, GWL_STYLE, g_stylePrev);
        SetWindowPlacement(g_hwnd, &g_placePrev);
        SetWindowPos(g_hwnd, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        g_fullscreen = false;
    }
    ResizeRenderTarget();
    InvalidateRect(g_hwnd, nullptr, FALSE);
}

void ToggleTopmost()
{
    g_topmost = !g_topmost;
    SetWindowPos(g_hwnd, g_topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE);
}

// 点中文件列表的某一行：弹系统另存为对话框，复制一份到用户选的位置
void SaveAsById(int id, const wchar_t* suggestName)
{
    wchar_t path[MAX_PATH];
    wcsncpy_s(path, (suggestName && suggestName[0]) ? suggestName : L"文件", _TRUNCATE);

    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hwnd;
    ofn.lpstrFilter = L"所有文件\0*.*\0";
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = L"另存为";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;

    if (!GetSaveFileNameW(&ofn)) return;          // 用户取消

    wchar_t err[256] = {0};
    if (!FileItemCopyTo(id, path, err, 256)) {
        MessageBoxW(g_hwnd, err, L"另存失败", MB_ICONWARNING);
        return;
    }
    std::wstring okText = L"已另存到：\n";
    okText += path;
    MessageBoxW(g_hwnd, okText.c_str(), L"另存完成", MB_ICONINFORMATION);
}

// 按手机画面比例把窗口调到合适大小，落在当前显示器中间。
// 手机横竖切换后比例会变，这时要重新调一次；比例没变就不折腾窗口。
// 用户自己拖过窗口之后，一律不再自动改。
void FitToPhone(int phoneW, int phoneH)
{
    if (!g_hwnd || phoneW <= 0 || phoneH <= 0) return;
    if (g_userResized) return;
    if (g_fullscreen) return;

    const double ratio = (double)phoneW / (double)phoneH;

    // 握手里的尺寸是手机原始屏幕尺寸，第一帧是缩到 720 宽之后的尺寸，
    // 两个数值不同但比例一样。按比例判断，连上时窗口只挪一次。
    const double diff = (ratio > g_fitRatio) ? (ratio - g_fitRatio) : (g_fitRatio - ratio);
    if (g_fitRatio > 0.0 && diff < 0.02) {
        g_fitRatio = ratio;
        return;
    }

    // 投屏要按手机比例改窗口，WiFi 列表那套临时高度不再适用，先复位
    g_showWifiPwd = false;
    g_winHBeforeWifi = 0;

    // 取"窗口当前所在显示器"的工作区：多屏时不会跑到另一块屏上去
    HMONITOR mon = MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi;
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(mon, &mi)) return;

    const int workW = mi.rcWork.right - mi.rcWork.left;
    const int workH = mi.rcWork.bottom - mi.rcWork.top;

    int chh = (int)(workH * 0.94);
    int cw = (int)((double)chh * ratio);

    // 太窄的话文字放不下（WiFi 密码、文件名），给一个最小宽度；画面自己等比缩，两侧留黑边
    const int minW = (int)(470 * g_scale);
    if (cw < minW) cw = minW;
    if (cw > (int)(workW * 0.96)) {
        cw = (int)(workW * 0.96);
        chh = (int)((double)cw / ratio);
        if (chh > (int)(workH * 0.98)) chh = (int)(workH * 0.98);
    }

    RECT wr = {0, 0, cw, chh};
    AdjustWindowRectEx(&wr, WS_OVERLAPPEDWINDOW, FALSE, 0);
    const int ww = wr.right - wr.left;
    const int wh = wr.bottom - wr.top;

    const int x = mi.rcWork.left + (workW - ww) / 2;
    const int y = mi.rcWork.top + (workH - wh) / 2;

    SetWindowPos(g_hwnd, HWND_TOP, x, y, ww, wh, SWP_SHOWWINDOW);
    g_fitRatio = ratio;

    char line[224];
    sprintf_s(line, sizeof(line), "window fitted to phone %dx%d -> client %dx%d at (%d,%d)",
              phoneW, phoneH, cw, chh, x, y);
    WriteLogA(line);
}

// 应用一个显示角度：画面按它转正，窗口比例跟着换。
// 手机自动报的角度和用户按 R 手动转的都走这里。
void ApplyRotation(int deg)
{
    if (deg != 0 && deg != 90 && deg != 180 && deg != 270) return;
    if (deg == g_rotDeg) return;
    g_rotDeg = deg;

    int ew = g_vidW;
    int eh = g_vidH;
    if (g_rotDeg == 90 || g_rotDeg == 270) {
        const int t = ew;
        ew = eh;
        eh = t;
    }
    if (ew > 0 && eh > 0) {
        g_fitRatio = 0.0;          // 清掉旧比例，强制按现在的方向重算一次
        FitToPhone(ew, eh);
    }
    if (g_hwnd) InvalidateRect(g_hwnd, nullptr, FALSE);

    char line[112];
    sprintf_s(line, sizeof(line), "display rotate -> %d deg (window %dx%d)", g_rotDeg, ew, eh);
    WriteLogA(line);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE:
        g_hwnd = hwnd;
        break;

    case WM_SIZE:
        ResizeRenderTarget();
        break;

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        Paint();
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_TIMER:
        if (wp == kTimerIdPull) PullLatestFrame();
        else if (wp == kTimerIdStat) UpdateStats();
        else if (wp == kTimerIdIdle) {
            // 每 3 秒重查一次 WiFi：换网、断网、读到密码，界面都跟着更新
            if (GetTickCount() - g_wifiTick >= 3000) {
                RefreshWifiInfo();
                if (g_showWifiCode) ApplyQrMode();
                InvalidateRect(hwnd, nullptr, FALSE);
            }
        }
        return 0;

    case WM_KEYDOWN:
        if (wp == VK_F11) {
            ToggleFullscreen();
            return 0;
        }
        if (wp == VK_ESCAPE) {
            if (g_fullscreen) ToggleFullscreen();
            return 0;
        }
        if (wp == 'R') {                      // 画面方向：手动转 90°，Shift+R 往回转
            const bool rev = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            ApplyRotation((g_rotDeg + (rev ? 270 : 90)) % 360);
            return 0;
        }
        if (wp == 'W') {                      // 二维码在投屏码 / WiFi 码之间切
            g_showWifiCode = !g_showWifiCode;
            ApplyQrMode();
            return 0;
        }
        if (GetKeyState(VK_CONTROL) & 0x8000) {
            if (wp == 'Q') { DestroyWindow(hwnd); return 0; }
            if (wp == 'T') { ToggleTopmost(); return 0; }
            if (wp == 'F') { ToggleFullscreen(); return 0; }
            if (wp == 'C') {                  // 复制 WiFi 密码，方便微信发给自己
                if (g_wifi.hasKey) CopyToClipboard(Widen(g_wifi.password));
                else if (g_qrWifi[0]) CopyToClipboard(Widen(g_qrWifi));
                return 0;
            }
        }
        break;

    case WM_LBUTTONDOWN:
    {   // 待机界面上点文件列表的一行 = 另存
        POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        {
            char dbg[160];
            sprintf_s(dbg, sizeof(dbg), "click: %ld,%ld state=%d hits=%d",
                      (long)pt.x, (long)pt.y, (int)g_uiState, g_fileHitCount);
            WriteLogA(dbg);
        }
        if (g_uiState != CS_STREAMING && g_wifiBtnValid) {
            const D2D1_RECT_F& b = g_wifiBtnRc;
            if ((float)pt.x >= b.left - 6.0f && (float)pt.x <= b.right + 6.0f &&
                (float)pt.y >= b.top - 6.0f && (float)pt.y <= b.bottom + 6.0f) {
                g_showWifiPwd = !g_showWifiPwd;
                FitWindowForWifiList(hwnd, g_showWifiPwd);
                WriteLogA(g_showWifiPwd ? "wifi pwd: shown" : "wifi pwd: hidden");
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
        }
        if (g_uiState != CS_STREAMING && g_fileHitCount > 0) {
            for (int i = 0; i < g_fileHitCount; ++i) {
                const D2D1_RECT_F& r = g_fileHit[i].rc;
                if ((float)pt.x >= r.left - 8.0f && (float)pt.x <= r.right + 8.0f &&
                    (float)pt.y >= r.top - 8.0f && (float)pt.y <= r.bottom + 8.0f) {
                    SaveAsById(g_fileHit[i].id, g_fileHit[i].name);
                    return 0;
                }
            }
        }
        break;
    }

    case kMsgFitPhone:
        FitToPhone((int)wp, (int)lp);
        return 0;

    case kMsgRotate:
        ApplyRotation((int)wp);
        return 0;

    case WM_EXITSIZEMOVE:
        g_userResized = true;      // 用户自己调过大小，别再自动动它
        break;

    case WM_LBUTTONDBLCLK:
        ToggleFullscreen();
        return 0;

    case WM_DESTROY:
        KillTimer(hwnd, kTimerIdPull);
        KillTimer(hwnd, kTimerIdStat);
        KillTimer(hwnd, kTimerIdIdle);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

bool UiCreate(HINSTANCE hInst, const char* qrText, unsigned short port)
{
    g_inst = hInst;
    if (qrText) strncpy_s(g_qrPair, sizeof(g_qrPair), qrText, _TRUNCATE);
    g_qrPort = port;

    HDC screen = GetDC(nullptr);
    int dpi = GetDeviceCaps(screen, LOGPIXELSX);
    ReleaseDC(nullptr, screen);
    if (dpi <= 0) dpi = 96;
    g_scale = dpi / 96.0f;

    // 先把当前 WiFi 查出来，界面上的 WiFi 名/密码和 WiFi 二维码才有内容
    RefreshWifiInfo();
    g_showWifiCode = false;
    if (g_qrPair[0]) strncpy_s(g_qrText, sizeof(g_qrText), g_qrPair, _TRUNCATE);

    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &g_d2d))) return false;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   (IUnknown**)&g_dw))) return false;
    CreateTextFormats();

    WNDCLASSEXW wc;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = kWndClass;
    if (!RegisterClassExW(&wc)) return false;

    // 下面是客户区尺寸（像素）。D2D 渲染目标固定 96 DPI，绘制坐标就是像素，
    // 两套单位一致；再用 AdjustWindowRectEx 换成整窗尺寸，边框和标题栏不吃掉二维码。
    int cw = (int)(880 * g_scale);
    int chh = (int)(800 * g_scale);

    RECT work;
    if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0)) {
        int aw = work.right - work.left;
        int ah = work.bottom - work.top;
        if (cw > aw - (int)(48 * g_scale)) cw = aw - (int)(48 * g_scale);
        if (chh > ah - (int)(96 * g_scale)) chh = ah - (int)(96 * g_scale);
    }
    if (cw < (int)(460 * g_scale)) cw = (int)(460 * g_scale);
    if (chh < (int)(520 * g_scale)) chh = (int)(520 * g_scale);

    RECT wr = {0, 0, cw, chh};
    AdjustWindowRectEx(&wr, WS_OVERLAPPEDWINDOW, FALSE, 0);

    g_hwnd = CreateWindowExW(0, kWndClass, kAppTitle, WS_OVERLAPPEDWINDOW,
                             CW_USEDEFAULT, CW_USEDEFAULT,
                             wr.right - wr.left, wr.bottom - wr.top,
                             nullptr, nullptr, hInst, nullptr);
    if (!g_hwnd) return false;

    BuildQrBitmap();

    RECT rc;
    GetClientRect(g_hwnd, &rc);
    D2D1_SIZE_U size = D2D1::SizeU((UINT32)(rc.right - rc.left), (UINT32)(rc.bottom - rc.top));
    if (size.width > 0 && size.height > 0) {
        g_d2d->CreateHwndRenderTarget(
            RtProps(),
            D2D1::HwndRenderTargetProperties(g_hwnd, size, D2D1_PRESENT_OPTIONS_IMMEDIATELY),
            &g_rt);
        if (g_rt) {
            g_rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);
        }
        BuildQrBitmap();
    }

    ShowWindow(g_hwnd, SW_SHOW);
    UpdateWindow(g_hwnd);

    SetTimer(g_hwnd, kTimerIdPull, 12, nullptr);
    SetTimer(g_hwnd, kTimerIdStat, 250, nullptr);
    SetTimer(g_hwnd, kTimerIdIdle, 1000, nullptr);
    return true;
}

void UiRefreshQr(const char* qrText)
{
    if (!qrText) return;
    strncpy_s(g_qrPair, sizeof(g_qrPair), qrText, _TRUNCATE);
    if (!g_showWifiCode) {
        strncpy_s(g_qrText, sizeof(g_qrText), qrText, _TRUNCATE);
        BuildQrBitmap();
    }
    if (g_hwnd) InvalidateRect(g_hwnd, nullptr, FALSE);
}

// 手机连上来之后，把窗口调成手机画面同样的比例（投过去不变形、也不留大片黑边）
void UiFitToPhone(int phoneW, int phoneH)
{
    if (!g_hwnd || phoneW <= 0 || phoneH <= 0) return;
    PostMessageW(g_hwnd, kMsgFitPhone, (WPARAM)phoneW, (LPARAM)phoneH);
}

// 手机那边屏幕转了：deg 是电脑端要把画面顺时针转多少度
void UiSetRotation(int deg)
{
    if (!g_hwnd) return;
    PostMessageW(g_hwnd, kMsgRotate, (WPARAM)deg, 0);
}
