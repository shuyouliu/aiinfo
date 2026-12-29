// 阿三投屏 - 接收端网络：监听、握手、收帧、分发到图像/声音
#include "common.h"

FrameSlot g_frame;
NetStat g_net;
unsigned short g_port = kDefaultPort;

namespace {

SOCKET g_listen = INVALID_SOCKET;
HANDLE g_thread = nullptr;
volatile LONG g_stop = 0;
bool g_wsaReady = false;
bool g_frameReady = false;

std::vector<uint8_t> g_jpeg;       // 当前帧压缩数据
std::vector<uint8_t> g_decoded;    // 解码缓冲

void LogState(ConnState st, const char* ip)
{
    InterlockedExchange(&g_net.state, (LONG)st);
    strncpy_s(g_net.peer, sizeof(g_net.peer), ip ? ip : "", _TRUNCATE);
}

bool RecvAll(SOCKET s, uint8_t* buf, int len)
{
    int got = 0;
    while (got < len) {
        int r = recv(s, (char*)(buf + got), len - got, 0);
        if (r <= 0) return false;
        got += r;
    }
    return true;
}

uint32_t ReadU32(const uint8_t* p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

uint16_t ReadU16(const uint8_t* p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

bool SendAll(SOCKET s, const uint8_t* buf, int len)
{
    int sent = 0;
    while (sent < len) {
        int r = send(s, (const char*)(buf + sent), len - sent, 0);
        if (r <= 0) return false;
        sent += r;
    }
    return true;
}

// 文件应答：type 6 | status | msgLen | msg
bool SendFileAck(SOCKET s, uint8_t status, const char* msg)
{
    char body[200];
    size_t n = strlen(msg);
    if (n > 160) n = 160;
    body[0] = (char)status;
    body[1] = (char)(n & 0xFF);
    body[2] = (char)((n >> 8) & 0xFF);
    memcpy(body + 3, msg, n);
    uint32_t total = (uint32_t)(3 + n);

    uint8_t pkt[9 + 200];
    pkt[0] = kFrameFileAck;
    pkt[1] = (uint8_t)(total & 0xFF);
    pkt[2] = (uint8_t)((total >> 8) & 0xFF);
    pkt[3] = (uint8_t)((total >> 16) & 0xFF);
    pkt[4] = (uint8_t)((total >> 24) & 0xFF);
    pkt[5] = pkt[6] = pkt[7] = pkt[8] = 0;
    memcpy(pkt + 9, body, total);
    return SendAll(s, pkt, (int)(9 + total));
}

void PublishFrame(int w, int h)
{
    if (!g_frameReady) return;
    EnterCriticalSection(&g_frame.cs);
    g_frame.px.swap(g_decoded);
    g_frame.w = w;
    g_frame.h = h;
    g_frame.stride = w * 4;
    g_frame.seq += 1;
    LeaveCriticalSection(&g_frame.cs);
}

// 返回 false 表示这条连接该断了
bool ServeClient(SOCKET s, const char* ip)
{
    uint8_t hs[kHandshakeLen];
    if (!RecvAll(s, hs, kHandshakeLen)) return false;
    if (hs[0] != kMagic0 || hs[1] != kMagic1 || hs[2] != kMagic2 || hs[3] != kMagic3) {
        WriteLogA("handshake: magic mismatch");
        return false;
    }

    uint16_t ver = ReadU16(hs + 4);
    uint8_t vcodec = hs[6];
    uint8_t acodec = hs[7];
    uint16_t w = ReadU16(hs + 8);
    uint16_t h = ReadU16(hs + 10);
    uint16_t fps = ReadU16(hs + 12);
    uint16_t rate = ReadU16(hs + 14);
    uint8_t ch = hs[16];

    char line[256];
    sprintf_s(line, sizeof(line), "handshake: ver=%u vcodec=%u acodec=%u %ux%u fps=%u audio=%u/%u from %s",
              ver, vcodec, acodec, w, h, fps, rate, ch, ip);
    WriteLogA(line);

    if (vcodec != 1) return false;                  // 只认 JPEG
    if (acodec == 1 && rate > 0 && ch > 0) AudioStart(rate, ch);
    else AudioStop();

    // 手机画面是竖屏（比如 1280x2832），把窗口调成同样比例，投过来正好铺满
    UiFitToPhone(w, h);

    LogState(CS_WAITING, ip);

    for (;;) {
        if (InterlockedCompareExchange(&g_stop, 0, 0)) return false;

        uint8_t hdr[9];
        if (!RecvAll(s, hdr, 9)) return false;

        uint8_t type = hdr[0];
        uint32_t len = ReadU32(hdr + 1);
        if (len > kMaxPayload) return false;
        if (len == 0) {
            if (type == kFramePing) continue;   // 心跳：手机还在，只是暂时没画面（比如等录屏授权）
            return false;
        }

        g_jpeg.resize(len);
        if (!RecvAll(s, g_jpeg.data(), (int)len)) return false;

        InterlockedAdd(&g_net.totalBytes, (LONG)(len + 9));

        if (type == 1) {
            int dw = 0, dh = 0;
            LARGE_INTEGER t0, t1, freq;
            QueryPerformanceCounter(&t0);
            if (DecodeJpeg(g_jpeg.data(), len, &dw, &dh, &g_decoded)) {
                PublishFrame(dw, dh);
                QueryPerformanceCounter(&t1);
                QueryPerformanceFrequency(&freq);
                LONG fc = InterlockedIncrement(&g_net.frames);
                if (fc == 1 || (fc % 100) == 0) {   // 每 100 帧留一条，便于确认链路在跑
                    char fl[160];
                    sprintf_s(fl, sizeof(fl), "frame %ld: %dx%d %u bytes, decode %.1f ms", fc, dw, dh, len,
                              (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / (double)freq.QuadPart);
                    WriteLogA(fl);
                }
                LogState(CS_STREAMING, ip);
            }
        } else if (type == 2) {
            AudioPush(g_jpeg.data(), (int)len);
            InterlockedAdd(&g_net.audioBytes, (LONG)len);
        } else if (type == kFrameRotate) {
            // 手机屏幕转了：1 字节角度，画面按它转正（横屏时窗口也跟着变横）
            if (len >= 1) UiSetRotation((int)g_jpeg[0]);
        } else if (type == kFrameFileBegin) {
            FileRecvBegin(g_jpeg.data(), len);
        } else if (type == kFrameFileChunk) {
            FileRecvChunk(g_jpeg.data(), len);
        } else if (type == kFrameFileEnd) {
            uint32_t crc = (len >= 4) ? ReadU32(g_jpeg.data()) : 0;
            uint8_t status = 1;
            char msg[160] = "failed";
            FileRecvEnd(crc, &status, msg, sizeof(msg));
            if (!SendFileAck(s, status, msg)) return false;
        }
    }
}

// 每次手机重连都顶掉旧连接：旧连接只是"手机那边已经不要了"，
// 不能因为它占着线程就拒绝新连接。
std::atomic<SOCKET> g_activeSock{INVALID_SOCKET};
std::mutex g_serveMutex;

struct ClientCtx {
    SOCKET s;
    char ip[64];
};

DWORD WINAPI ClientThread(LPVOID arg)
{
    ClientCtx* cx = (ClientCtx*)arg;
    SOCKET s = cx->s;
    char ip[64];
    strncpy_s(ip, sizeof(ip), cx->ip, _TRUNCATE);
    delete cx;

    {
        std::lock_guard<std::mutex> lk(g_serveMutex);   // 同一时刻只服务一个连接
        AudioReset();
        ServeClient(s, ip);
        FileRecvAbort();          // 连接断了，没收完的文件清掉
        AudioStop();
    }
    closesocket(s);               // 谁持有谁关，避免句柄被复用后误关
    LogState(CS_IDLE, "");
    return 0;
}

DWORD WINAPI NetThread(LPVOID)
{
    for (;;) {
        if (InterlockedCompareExchange(&g_stop, 0, 0)) break;

        fd_set rd;
        FD_ZERO(&rd);
        FD_SET(g_listen, &rd);
        TIMEVAL tv;
        tv.tv_sec = 0;
        tv.tv_usec = 300000;
        int sel = select(0, &rd, nullptr, nullptr, &tv);
        if (sel <= 0) continue;

        sockaddr_in addr;
        int alen = sizeof(addr);
        SOCKET c = accept(g_listen, (sockaddr*)&addr, &alen);
        if (c == INVALID_SOCKET) continue;

        char ip[64] = {0};
        InetNtopA(AF_INET, &addr.sin_addr, ip, sizeof(ip));

        int one = 1;
        setsockopt(c, IPPROTO_TCP, TCP_NODELAY, (const char*)&one, sizeof(one));
        int rcvbuf = 1 << 20;
        setsockopt(c, SOL_SOCKET, SO_RCVBUF, (const char*)&rcvbuf, sizeof(rcvbuf));
        // 手机首次投屏要等用户在系统弹窗上点"允许"，给足等待时间，
        // 别让"人还在看弹窗"被当成掉线
        DWORD timeout = 20000;
        setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, (const char*)&timeout, sizeof(timeout));

        // 顶掉旧连接：只 shutdown，让旧线程自己的 recv 立即返回、由它自己 close
        SOCKET old = g_activeSock.exchange(c);
        if (old != INVALID_SOCKET) shutdown(old, SD_BOTH);

        ClientCtx* cx = new ClientCtx;
        cx->s = c;
        strncpy_s(cx->ip, sizeof(cx->ip), ip, _TRUNCATE);
        HANDLE h = CreateThread(nullptr, 0, ClientThread, cx, 0, nullptr);
        if (h) CloseHandle(h);
        else { delete cx; closesocket(c); }
    }
    return 0;
}

}  // namespace

bool NetStart(unsigned short port)
{
    if (!g_frameReady) {
        InitializeCriticalSection(&g_frame.cs);
        g_frame.px.clear();
        g_frame.w = 0;
        g_frame.h = 0;
        g_frame.stride = 0;
        g_frame.seq = 0;
        g_frameReady = true;
    }

    memset((void*)&g_net, 0, sizeof(g_net));
    g_net.state = CS_IDLE;

    memset((void*)&g_file, 0, sizeof(g_file));

    if (!g_wsaReady) {
        WSADATA wsa;
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return false;
        g_wsaReady = true;
    }

    g_port = port;
    g_listen = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (g_listen == INVALID_SOCKET) return false;

    BOOL yes = TRUE;
    setsockopt(g_listen, SOL_SOCKET, SO_REUSEADDR, (const char*)&yes, sizeof(yes));

    sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = INADDR_ANY;
    sa.sin_port = htons(port);

    if (bind(g_listen, (sockaddr*)&sa, sizeof(sa)) != 0) {
        closesocket(g_listen);
        g_listen = INVALID_SOCKET;
        return false;
    }
    if (listen(g_listen, 4) != 0) {
        closesocket(g_listen);
        g_listen = INVALID_SOCKET;
        return false;
    }

    InterlockedExchange(&g_stop, 0);
    g_thread = CreateThread(nullptr, 0, NetThread, nullptr, 0, nullptr);
    return g_thread != nullptr;
}

void NetStop()
{
    InterlockedExchange(&g_stop, 1);
    if (g_thread) {
        WaitForSingleObject(g_thread, 1500);
        CloseHandle(g_thread);
        g_thread = nullptr;
    }
    SOCKET act = g_activeSock.exchange(INVALID_SOCKET);
    if (act != INVALID_SOCKET) shutdown(act, SD_BOTH);
    if (g_listen != INVALID_SOCKET) {
        closesocket(g_listen);
        g_listen = INVALID_SOCKET;
    }
    AudioStop();
    if (g_wsaReady) {
        WSACleanup();
        g_wsaReady = false;
    }
}

void NetResetSession()
{
    AudioReset();
}

void NetGetStats(NetStat* out)
{
    if (!out) return;
    out->frames = InterlockedCompareExchange(&g_net.frames, 0, 0);
    out->audioBytes = InterlockedCompareExchange(&g_net.audioBytes, 0, 0);
    out->totalBytes = InterlockedCompareExchange(&g_net.totalBytes, 0, 0);
    out->state = InterlockedCompareExchange(&g_net.state, 0, 0);
    strncpy_s(out->peer, sizeof(out->peer), g_net.peer, _TRUNCATE);
}

ConnState NetState()
{
    return (ConnState)InterlockedCompareExchange(&g_net.state, 0, 0);
}
