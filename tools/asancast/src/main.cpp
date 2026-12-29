// 阿三投屏（AsanCast）- 电脑端入口
// 用法：
//   阿三投屏.exe                     正常启动，窗口里显示二维码
//   阿三投屏.exe --port 58800        指定端口
//   阿三投屏.exe --selftest          端到端回环自测（收 30 帧，落盘末帧）
//   阿三投屏.exe --qrtext "..." 文件  导出二维码模块矩阵（0/1 文本）
//   阿三投屏.exe --qrraw "..." 文件   导出二维码 RGBA 原始像素（给 jsQR 验）
#include "common.h"
#include <ipifcons.h>
#include <shellapi.h>

namespace {

// 必须与 ui.cpp 里的 kWndClass 保持一致
constexpr wchar_t kUiWndClass[] = L"AsanCastWnd";

// 命名互斥量：析构时关闭，进程异常退出时系统也会释放
struct MutexHold {
    HANDLE h;
    bool existing;
    explicit MutexHold(const wchar_t* name)
    {
        h = CreateMutexW(nullptr, FALSE, name);
        existing = h ? (GetLastError() == ERROR_ALREADY_EXISTS) : false;
    }
    ~MutexHold()
    {
        if (h) CloseHandle(h);
    }
    bool ok() const { return h != nullptr && !existing; }
};

CRITICAL_SECTION g_logCs;
bool g_logReady = false;
std::wstring g_logPath;
std::wstring g_exeDir;

std::wstring ModuleDir()
{
    wchar_t path[MAX_PATH] = {0};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring s(path);
    size_t pos = s.find_last_of(L"\\/");
    return pos == std::wstring::npos ? L"." : s.substr(0, pos);
}

bool IsVirtualAdapter(const std::wstring& desc)
{
    std::wstring d;
    d.reserve(desc.size());
    for (size_t i = 0; i < desc.size(); ++i) d.push_back((wchar_t)towlower(desc[i]));

    static const wchar_t* kBad[] = {
        L"virtual", L"vethernet", L"vmware", L"hyper-v", L"virtualbox", L"wsl",
        L"tap-", L"tap adapter", L"tunnel", L"loopback", L"sangfor", L"atrust",
        L"zerotier", L"tailscale", L"docker", L"npcap", L"wan miniport", L"bluetooth",
    };
    for (size_t i = 0; i < sizeof(kBad) / sizeof(kBad[0]); ++i) {
        if (d.find(kBad[i]) != std::wstring::npos) return true;
    }
    return false;
}

// ---------------------------------------------------------------- 自测
struct TestCtx {
    unsigned short port;
    volatile LONG sent;
};

void BuildTestFrame(std::vector<uint8_t>* px, int w, int h, int n)
{
    px->assign((size_t)w * h * 4, 0);
    uint8_t* p = px->data();
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            size_t i = ((size_t)y * w + x) * 4;
            uint8_t v = (uint8_t)(24 + (y * 10) / h);
            p[i + 0] = v;          // B
            p[i + 1] = v;          // G
            p[i + 2] = v;          // R
            p[i + 3] = 255;        // A
        }
    }
    // 橙色方块，位置随帧号移动
    int bw = 80, bh = 80;
    int bx = (int)((double)(w - bw) * (n % 30) / 29.0);
    int by = h / 2 - bh / 2;
    for (int y = by; y < by + bh && y < h; ++y) {
        for (int x = bx; x < bx + bw && x < w; ++x) {
            if (x < 0 || y < 0) continue;
            size_t i = ((size_t)y * w + x) * 4;
            p[i + 0] = 0x1E;
            p[i + 1] = 0x90;
            p[i + 2] = 0xF5;
            p[i + 3] = 255;
        }
    }
    // 底部进度条
    int barH = 12;
    int barW = (int)((double)w * n / 30.0);
    for (int y = h - 30; y < h - 30 + barH; ++y) {
        for (int x = 0; x < barW && x < w; ++x) {
            size_t i = ((size_t)y * w + x) * 4;
            p[i + 0] = 0xFF;
            p[i + 1] = 0xFF;
            p[i + 2] = 0xFF;
            p[i + 3] = 255;
        }
    }
}

DWORD WINAPI TestClientThread(LPVOID param)
{
    TestCtx* ctx = (TestCtx*)param;

    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return 1;

    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return 2;

    sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons(ctx->port);
    InetPtonA(AF_INET, "127.0.0.1", &sa.sin_addr);

    if (connect(s, (sockaddr*)&sa, sizeof(sa)) != 0) {
        WriteLogA("selftest: client connect failed");
        closesocket(s);
        WSACleanup();
        return 3;
    }

    const int W = 640, H = 360;
    uint8_t hs[kHandshakeLen];
    memset(hs, 0, sizeof(hs));
    hs[0] = kMagic0; hs[1] = kMagic1; hs[2] = kMagic2; hs[3] = kMagic3;
    hs[4] = 2; hs[5] = 0;             // ver = 2
    hs[6] = 1;                        // vcodec = JPEG
    hs[7] = 1;                        // acodec = PCM16
    hs[8] = (uint8_t)(W & 0xFF); hs[9] = (uint8_t)(W >> 8);
    hs[10] = (uint8_t)(H & 0xFF); hs[11] = (uint8_t)(H >> 8);
    hs[12] = 30; hs[13] = 0;          // fps
    hs[14] = (uint8_t)(44100 & 0xFF); hs[15] = (uint8_t)(44100 >> 8);
    hs[16] = 2; hs[17] = 0;
    send(s, (const char*)hs, kHandshakeLen, 0);

    std::vector<uint8_t> px, jpg;
    int okFrames = 0;
    for (int n = 1; n <= 30; ++n) {
        BuildTestFrame(&px, W, H, n);
        jpg.clear();
        if (!EncodeJpeg(px.data(), W, H, &jpg)) continue;

        uint8_t hdr[9];
        hdr[0] = 1;
        uint32_t len = (uint32_t)jpg.size();
        hdr[1] = (uint8_t)(len & 0xFF);
        hdr[2] = (uint8_t)((len >> 8) & 0xFF);
        hdr[3] = (uint8_t)((len >> 16) & 0xFF);
        hdr[4] = (uint8_t)((len >> 24) & 0xFF);
        uint32_t pts = (uint32_t)n * 33;
        hdr[5] = (uint8_t)(pts & 0xFF);
        hdr[6] = (uint8_t)((pts >> 8) & 0xFF);
        hdr[7] = (uint8_t)((pts >> 16) & 0xFF);
        hdr[8] = (uint8_t)((pts >> 24) & 0xFF);

        if (send(s, (const char*)hdr, 9, 0) != 9) break;
        if (send(s, (const char*)jpg.data(), (int)jpg.size(), 0) != (int)jpg.size()) break;
        ++okFrames;
        InterlockedExchange(&ctx->sent, okFrames);
        Sleep(20);
    }

    // ---- 顺带验一把文件传输：发一个已知内容的文件，等电脑端应答 ----
    DWORD tv = 3000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tv, sizeof(tv));

    std::string fileName = "selftest_自测.txt";
    std::string fileBody;
    for (int i = 0; i < 20000; ++i) fileBody.push_back((char)('A' + (i % 26)));
    fileBody += "\n阿三投屏 文件传输自测\n";
    uint32_t bodyCrc = Crc32Of((const uint8_t*)fileBody.data(), fileBody.size());

    auto sendFrame = [&](uint8_t type, const uint8_t* p, uint32_t len) -> bool {
        uint8_t hdr[9];
        hdr[0] = type;
        hdr[1] = (uint8_t)(len & 0xFF);
        hdr[2] = (uint8_t)((len >> 8) & 0xFF);
        hdr[3] = (uint8_t)((len >> 16) & 0xFF);
        hdr[4] = (uint8_t)((len >> 24) & 0xFF);
        hdr[5] = hdr[6] = hdr[7] = hdr[8] = 0;
        if (send(s, (const char*)hdr, 9, 0) != 9) return false;
        if (len > 0 && send(s, (const char*)p, (int)len, 0) != (int)len) return false;
        return true;
    };

    bool fileOk = false;
    {
        std::vector<uint8_t> begin;
        uint16_t nl = (uint16_t)fileName.size();
        begin.push_back((uint8_t)(nl & 0xFF));
        begin.push_back((uint8_t)(nl >> 8));
        begin.insert(begin.end(), fileName.begin(), fileName.end());
        unsigned long long size = fileBody.size();
        for (int i = 0; i < 8; ++i) begin.push_back((uint8_t)((size >> (8 * i)) & 0xFF));
        begin.push_back(1);   // kind = 文件

        bool sent = sendFrame(kFrameFileBegin, begin.data(), (uint32_t)begin.size());
        const size_t chunk = 4096;
        for (size_t off = 0; sent && off < fileBody.size(); off += chunk) {
            size_t n = fileBody.size() - off;
            if (n > chunk) n = chunk;
            sent = sendFrame(kFrameFileChunk, (const uint8_t*)fileBody.data() + off, (uint32_t)n);
        }
        if (sent) {
            uint8_t crcBuf[4];
            crcBuf[0] = (uint8_t)(bodyCrc & 0xFF);
            crcBuf[1] = (uint8_t)((bodyCrc >> 8) & 0xFF);
            crcBuf[2] = (uint8_t)((bodyCrc >> 16) & 0xFF);
            crcBuf[3] = (uint8_t)((bodyCrc >> 24) & 0xFF);
            sent = sendFrame(kFrameFileEnd, crcBuf, 4);
        }

        if (sent) {
            uint8_t hdr[9];
            int got = 0;
            while (got < 9) {
                int r = recv(s, (char*)hdr + got, 9 - got, 0);
                if (r <= 0) break;
                got += r;
            }
            if (got == 9 && hdr[0] == kFrameFileAck) {
                uint32_t len = (uint32_t)hdr[1] | ((uint32_t)hdr[2] << 8) |
                               ((uint32_t)hdr[3] << 16) | ((uint32_t)hdr[4] << 24);
                std::vector<uint8_t> body(len ? len : 1, 0);
                uint32_t rd = 0;
                while (rd < len) {
                    int r = recv(s, (char*)body.data() + rd, (int)(len - rd), 0);
                    if (r <= 0) break;
                    rd += (uint32_t)r;
                }
                if (rd == len && len >= 3) {
                    fileOk = (body[0] == 0);
                    char line[128];
                    sprintf_s(line, sizeof(line), "selftest: ack status=%u msg=%.*s",
                              (unsigned)body[0], (int)(len - 3), (const char*)body.data() + 3);
                    WriteLogA(line);
                }
            }
        }
    }

    Sleep(200);
    closesocket(s);
    WSACleanup();

    char line[128];
    sprintf_s(line, sizeof(line), "selftest: client sent %d frames, file %s",
              okFrames, fileOk ? "accepted" : "rejected");
    WriteLogA(line);
    return fileOk ? 1 : 0;   // 用返回值告诉主线程文件是否收下
}

int RunSelfTest(unsigned short port)
{
    g_logPath = L"";
    WicInit();

    // 清掉上次自测留下的同名文件，保证这次校验的是新写入的那份
    {
        std::wstring pat = RecvDir() + L"\\selftest_自测*.txt";
        WIN32_FIND_DATAW fd;
        HANDLE hFind = FindFirstFileW(pat.c_str(), &fd);
        if (hFind != INVALID_HANDLE_VALUE) {
            do {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                    DeleteFileW((RecvDir() + L"\\" + fd.cFileName).c_str());
                }
            } while (FindNextFileW(hFind, &fd));
            FindClose(hFind);
        }
    }

    if (!NetStart(port)) {
        WriteLogA("selftest: server bind failed");
        return 2;
    }
    WriteLogA("selftest: server started");

    TestCtx ctx;
    ctx.port = port;
    ctx.sent = 0;
    HANDLE th = CreateThread(nullptr, 0, TestClientThread, &ctx, 0, nullptr);

    int frames = 0;
    for (int i = 0; i < 200; ++i) {
        Sleep(100);
        NetStat st;
        NetGetStats(&st);
        frames = st.frames;
        if (frames >= 30) break;
    }

    DWORD clientRc = 0;
    if (th) {
        WaitForSingleObject(th, 8000);
        GetExitCodeThread(th, &clientRc);
        CloseHandle(th);
    }

    char line[256];
    sprintf_s(line, sizeof(line), "selftest: server received frames = %d", frames);
    WriteLogA(line);

    // 落盘最后一帧，人工看方向/颜色
    EnterCriticalSection(&g_frame.cs);
    int w = g_frame.w;
    int h = g_frame.h;
    std::vector<uint8_t> copy = g_frame.px;
    LeaveCriticalSection(&g_frame.cs);

    if (w > 0 && h > 0 && !copy.empty()) {
        std::wstring dir = ModuleDir() + L"\\selftest";
        CreateDirectoryW(dir.c_str(), nullptr);
        std::wstring out = dir + L"\\loopback.bmp";
        if (SaveBmp32(out.c_str(), copy.data(), w, h, w * 4)) {
            WriteLogA("selftest: loopback.bmp saved");
        } else {
            WriteLogA("selftest: loopback.bmp save failed");
        }
    }

    // 校验收到的文件：内容逐字节比，且大小对
    bool filePass = false;
    {
        for (int i = 0; i < 30 && !filePass; ++i) {
            if (g_file.doneCount > 0 && g_file.lastOk) {
                std::wstring path = RecvDir() + L"\\" + Widen(g_file.lastName);
                FILE* f = nullptr;
                if (_wfopen_s(&f, path.c_str(), L"rb") == 0 && f) {
                    fseek(f, 0, SEEK_END);
                    long sz = ftell(f);
                    fseek(f, 0, SEEK_SET);
                    std::string expect;
                    for (int k = 0; k < 20000; ++k) expect.push_back((char)('A' + (k % 26)));
                    expect += "\n阿三投屏 文件传输自测\n";
                    std::string got;
                    if (sz > 0) {
                        got.resize((size_t)sz);
                        size_t rd = fread(&got[0], 1, (size_t)sz, f);
                        got.resize(rd);
                    }
                    fclose(f);
                    filePass = (got == expect);
                    char l2[256];
                    sprintf_s(l2, sizeof(l2), "selftest: file on disk %ld bytes, content %s",
                              sz, filePass ? "match" : "MISMATCH");
                    WriteLogA(l2);
                }
                break;
            }
            Sleep(100);
        }
    }

    NetStop();
    sprintf_s(line, sizeof(line), "selftest: %s (frames=%d file=%s ack=%lu)",
              (frames >= 30 && filePass) ? "PASS" : "FAIL", frames,
              filePass ? "ok" : "bad", (unsigned long)clientRc);
    WriteLogA(line);
    return (frames >= 30 && filePass) ? 0 : 1;
}

// ---------------------------------------------------------------- 二维码导出
int ExportQrMatrix(const char* text, const wchar_t* path)
{
    std::vector<uint8_t> mods;
    int size = 0;
    if (!QrBuild(text, &mods, &size)) return 2;

    FILE* f = nullptr;
    if (_wfopen_s(&f, path, L"wb") != 0 || !f) return 3;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            fputc(mods[(size_t)y * size + x] ? '1' : '0', f);
        }
        fputc('\n', f);
    }
    fclose(f);
    return 0;
}

int ExportQrRgba(const char* text, const wchar_t* path, int scale)
{
    std::vector<uint8_t> mods;
    int size = 0;
    if (!QrBuild(text, &mods, &size)) return 2;
    if (scale < 1) scale = 1;
    if (scale > 16) scale = 16;

    const int quiet = 4;
    int dim = (size + quiet * 2) * scale;
    std::vector<uint8_t> rgba((size_t)dim * dim * 4, 0xFF);

    for (int my = 0; my < size; ++my) {
        for (int mx = 0; mx < size; ++mx) {
            uint8_t v = mods[(size_t)my * size + mx] ? 0 : 255;
            for (int dy = 0; dy < scale; ++dy) {
                for (int dx = 0; dx < scale; ++dx) {
                    int px = (mx + quiet) * scale + dx;
                    int py = (my + quiet) * scale + dy;
                    size_t i = ((size_t)py * dim + px) * 4;
                    rgba[i + 0] = v;
                    rgba[i + 1] = v;
                    rgba[i + 2] = v;
                    rgba[i + 3] = 255;
                }
            }
        }
    }

    FILE* f = nullptr;
    if (_wfopen_s(&f, path, L"wb") != 0 || !f) return 3;
    fwrite(rgba.data(), 1, rgba.size(), f);
    fclose(f);

    // 尺寸写到同名 .txt，方便脚本读
    std::wstring meta(path);
    meta += L".txt";
    if (_wfopen_s(&f, meta.c_str(), L"wb") == 0 && f) {
        fprintf(f, "%d %d %d\n", dim, dim, scale);
        fclose(f);
    }
    return 0;
}

}  // namespace

// ---------------------------------------------------------------- 公共工具
void WriteLogA(const char* text)
{
    if (!g_logReady) {
        InitializeCriticalSection(&g_logCs);
        g_logReady = true;
    }
    if (g_logPath.empty()) {
        g_logPath = ModuleDir() + L"\\asancast.log";
    }
    EnterCriticalSection(&g_logCs);
    FILE* f = nullptr;
    if (_wfopen_s(&f, g_logPath.c_str(), L"ab") == 0 && f) {
        SYSTEMTIME st;
        GetLocalTime(&st);
        fprintf(f, "[%02d:%02d:%02d] %s\n", st.wHour, st.wMinute, st.wSecond, text ? text : "");
        fclose(f);
    }
    LeaveCriticalSection(&g_logCs);
}

std::wstring Widen(const std::string& s)
{
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring out((size_t)n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &out[0], n);
    return out;
}

std::string Narrow(const std::wstring& s)
{
    if (s.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    std::string out((size_t)n, 0);
    WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), &out[0], n, nullptr, nullptr);
    return out;
}

std::wstring AppDir()
{
    if (!g_exeDir.empty()) return g_exeDir;
    g_exeDir = ModuleDir();
    return g_exeDir;
}

std::string PickLanIp()
{
    std::vector<std::string> all = PickLanIps();
    return all.empty() ? std::string() : all[0];
}

// 收集所有可用局域网地址，有线优先；手机端会逐个尝试
std::vector<std::string> PickLanIps()
{
    ULONG size = 16 * 1024;
    std::vector<uint8_t> buf(size);
    IP_ADAPTER_ADDRESSES* addrs = (IP_ADAPTER_ADDRESSES*)buf.data();

    ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    ULONG rc = GetAdaptersAddresses(AF_INET, flags, nullptr, addrs, &size);
    if (rc == ERROR_BUFFER_OVERFLOW) {
        buf.resize(size);
        addrs = (IP_ADAPTER_ADDRESSES*)buf.data();
        rc = GetAdaptersAddresses(AF_INET, flags, nullptr, addrs, &size);
    }
    std::vector<std::string> out;
    if (rc != NO_ERROR) return out;

    std::vector<std::pair<int, std::string>> scored;

    for (IP_ADAPTER_ADDRESSES* a = addrs; a; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp) continue;
        if (a->IfType == IF_TYPE_SOFTWARE_LOOPBACK || a->IfType == IF_TYPE_TUNNEL) continue;

        bool virt = IsVirtualAdapter(a->Description ? a->Description : L"");
        if (virt) continue;

        for (IP_ADAPTER_UNICAST_ADDRESS* ua = a->FirstUnicastAddress; ua; ua = ua->Next) {
            if (!ua->Address.lpSockaddr || ua->Address.lpSockaddr->sa_family != AF_INET) continue;
            sockaddr_in* sin = (sockaddr_in*)ua->Address.lpSockaddr;
            char ip[64] = {0};
            InetNtopA(AF_INET, &sin->sin_addr, ip, sizeof(ip));
            std::string s(ip);
            if (s.rfind("127.", 0) == 0 || s.rfind("169.254.", 0) == 0) continue;

            int score = 0;
            if (a->IfType == IF_TYPE_ETHERNET_CSMACD) score += 20;   // 有线优先
            else if (a->IfType == IF_TYPE_IEEE80211) score += 12;
            score += 30;
            if (s.rfind("192.168.", 0) == 0 || s.rfind("10.", 0) == 0) score += 3;

            scored.push_back(std::make_pair(score, s));
        }
    }

    std::stable_sort(scored.begin(), scored.end(),
                     [](const std::pair<int, std::string>& x,
                        const std::pair<int, std::string>& y) { return x.first > y.first; });
    for (size_t i = 0; i < scored.size(); ++i) {
        if (std::find(out.begin(), out.end(), scored[i].second) == out.end())
            out.push_back(scored[i].second);
    }
    return out;
}

std::string BuildPairText(const std::string& ip, unsigned short port)
{
    char buf[160];
    sprintf_s(buf, sizeof(buf), "asancast://pair?h=%s&p=%u", ip.c_str(), (unsigned)port);
    return std::string(buf);
}

// 多地址版本：h=ip1,ip2
std::string BuildPairText(const std::vector<std::string>& ips, unsigned short port)
{
    std::string joined;
    for (size_t i = 0; i < ips.size(); ++i) {
        if (i) joined += ",";
        joined += ips[i];
    }
    if (joined.empty()) joined = "127.0.0.1";
    char buf[256];
    sprintf_s(buf, sizeof(buf), "asancast://pair?h=%s&p=%u", joined.c_str(), (unsigned)port);
    return std::string(buf);
}

// ---------------------------------------------------------------- 入口
int APIENTRY wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR, int)
{
    SetProcessDPIAware();

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);

    unsigned short port = kDefaultPort;
    std::wstring mode;
    std::wstring arg1, arg2;
    std::string textArg;

    for (int i = 1; i < argc; ++i) {
        std::wstring a = argv[i];
        if (a == L"--port" && i + 1 < argc) {
            port = (unsigned short)_wtoi(argv[++i]);
            if (port == 0) port = kDefaultPort;
        } else if (a == L"--selftest") {
            mode = L"selftest";
        } else if ((a == L"--qrtext" || a == L"--qrraw") && i + 2 < argc) {
            mode = a;
            textArg = Narrow(argv[++i]);
            arg2 = argv[++i];
        }
    }
    if (argv) LocalFree(argv);

    if (mode == L"selftest") {
        int rc = RunSelfTest(port);
        return rc;
    }
    if (mode == L"--qrtext") {
        return ExportQrMatrix(textArg.c_str(), arg2.c_str());
    }
    if (mode == L"--qrraw") {
        return ExportQrRgba(textArg.c_str(), arg2.c_str(), 6);
    }

    // ---- 单实例 ----
    // 双击两次会起两个进程：第二个绑定 58800 失败，但界面照常显示二维码，
    // 用户以为一切正常，实际收不到画面。这里拦住第二个实例，改为激活已有窗口。
    MutexHold single(L"Local\\AsanCast.SingleInstance");
    if (!single.ok()) {
        HWND prev = FindWindowW(kUiWndClass, nullptr);
        if (prev) {
            if (IsIconic(prev)) ShowWindow(prev, SW_RESTORE);
            ShowWindow(prev, SW_SHOW);
            SetForegroundWindow(prev);
        }
        return 0;
    }

    WicInit();

    std::vector<std::string> ips = PickLanIps();
    if (ips.empty()) ips.push_back("127.0.0.1");
    std::string pair = BuildPairText(ips, port);

    {
        std::string joined;
        for (size_t i = 0; i < ips.size(); ++i) {
            if (i) joined += ",";
            joined += ips[i];
        }
        char line[512];
        sprintf_s(line, sizeof(line), "start: ip=%s port=%u qr=%s",
                  joined.c_str(), (unsigned)port, pair.c_str());
        WriteLogA(line);
    }

    if (!NetStart(port)) {
        wchar_t msg[256];
        swprintf_s(msg, L"端口 %u 被占用，换一个：\n\n阿三投屏.exe --port 58801", (unsigned)port);
        MessageBoxW(nullptr, msg, kAppName, MB_ICONERROR | MB_OK);
        return 1;
    }

    if (!UiCreate(hInst, pair.c_str(), port)) {
        MessageBoxW(nullptr, L"窗口创建失败。", kAppName, MB_ICONERROR | MB_OK);
        NetStop();
        return 1;
    }

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    NetStop();
    WicTerm();
    return 0;
}
