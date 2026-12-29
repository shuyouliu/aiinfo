// 阿三投屏（AsanCast）- 电脑端接收器
// 技术栈：C++17 + Win32 + Direct2D（显示）+ WIC（JPEG 解码/编码）+ winmm（放音）+ Winsock（收流）
// 依赖：仅系统 DLL，无第三方运行库
#pragma once

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <windowsx.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <mmsystem.h>
#include <iphlpapi.h>
#include <objbase.h>

#include <string>
#include <vector>
#include <algorithm>
#include <atomic>
#include <mutex>
#include <cstdint>
#include <cstdio>
#include <cstring>

// ------------------------------------------------------------------ 产品标识
constexpr wchar_t kAppName[] = L"阿三投屏";
// 窗口标题带版本号：用户下载了哪个包，打开就知道对不对得上
constexpr wchar_t kAppTitle[] = L"阿三投屏 v1.0.2";
constexpr wchar_t kAppSlug[] = L"AsanCast";

// ------------------------------------------------------------------ 协议
// 握手 18 字节（小端）：'A','S','3','C' | ver(u16) | vcodec(u8) | acodec(u8)
//                        | w(u16) | h(u16) | fps(u16) | rate(u16) | ch(u8) | rsv(u8)
// 数据帧 9 字节头：type(u8) | len(u32) | pts(u32) | payload
//   type 1 = 视频 JPEG      2 = 音频 PCM16LE
//   type 3 = 文件开始        payload: nameLen(u16) | name(UTF-8) | size(u64) | kind(u8: 1=文件 2=图片)
//   type 4 = 文件数据        payload: 原始字节（单块建议 64KB）
//   type 5 = 文件结束        payload: crc32(u32)，对整份文件内容，0 表示不校验
//   type 6 = 文件应答(电脑→手机) payload: status(u8: 0=收下 1=失败) | msgLen(u16) | msg(UTF-8)
constexpr unsigned short kDefaultPort = 58800;
constexpr int kHandshakeLen = 18;
constexpr uint8_t kMagic0 = 'A';
constexpr uint8_t kMagic1 = 'S';
constexpr uint8_t kMagic2 = '3';
constexpr uint8_t kMagic3 = 'C';
constexpr size_t kMaxPayload = 16u * 1024u * 1024u;   // 单帧上限 16MB，超了当协议错误断开

constexpr uint8_t kFrameVideo = 1;
constexpr uint8_t kFrameAudio = 2;
constexpr uint8_t kFrameFileBegin = 3;
constexpr uint8_t kFrameFileChunk = 4;
constexpr uint8_t kFrameFileEnd = 5;
constexpr uint8_t kFrameFileAck = 6;
constexpr uint8_t kFramePing = 7;      // 心跳：手机在等录屏授权/画面静止时保活，无负载
// type 8 = 屏幕方向   payload: deg(u8)，电脑端要顺时针转多少度（0/90/180/270）。
// 手机采集尺寸是启动时定死的，横过来之后系统会把画面转 90° 塞进竖缓冲，靠这个把画面转正。
constexpr uint8_t kFrameRotate = 8;

constexpr unsigned long long kMaxFileSize = 2ull * 1024 * 1024 * 1024;   // 单个文件上限 2GB

// 连接状态
enum ConnState {
    CS_IDLE = 0,        // 等待手机连
    CS_WAITING = 1,     // 已握手，等第一帧
    CS_STREAMING = 2,   // 正在收画面
};

// 解好的一帧画面（BGRA 预乘，WIC 输出 32bppPBGRA）
struct FrameSlot {
    CRITICAL_SECTION cs;
    std::vector<uint8_t> px;
    int w;
    int h;
    int stride;
    unsigned long long seq;   // 每解出一帧 +1，UI 靠它判断要不要刷新
};

extern FrameSlot g_frame;

// 网络统计（UI 每 500ms 读一次，算差值得到 fps / 码率）
struct NetStat {
    volatile LONG frames;      // 累计视频帧
    volatile LONG audioBytes;  // 累计音频字节
    volatile LONG totalBytes;  // 累计全部字节
    volatile LONG state;       // ConnState
    char peer[64];             // 对端 IP
};

extern NetStat g_net;
extern unsigned short g_port;

// ------------------------------------------------------------------ 网络
bool NetStart(unsigned short port);
void NetStop();
void NetResetSession();          // 断开当前客户端（手机侧重连用）
void NetGetStats(NetStat* out);
ConnState NetState();

// ------------------------------------------------------------------ 图像
bool WicInit();
void WicTerm();
bool DecodeJpeg(const uint8_t* data, size_t len, int* w, int* h, std::vector<uint8_t>* px);
bool EncodeJpeg(const uint8_t* bgra, int w, int h, std::vector<uint8_t>* out);
bool SaveBmp32(const wchar_t* path, const uint8_t* bgra, int w, int h, int stride);

// ------------------------------------------------------------------ 声音
bool AudioStart(int rate, int channels);
void AudioStop();
void AudioPush(const uint8_t* pcm, int len);
void AudioReset();

// ------------------------------------------------------------------ 二维码
// 返回 size×size 的模块矩阵，1=黑 0=白；text 超过版本 6 容量时返回 false
bool QrBuild(const char* text, std::vector<uint8_t>* modules, int* size);

// ------------------------------------------------------------------ 文件接收
// 传文件时的进度（网络线程写，界面线程读）
struct FileStat {
    volatile LONG active;      // 1 = 正在收
    volatile LONG got;         // 已收字节（超过 2GB 不关心精度）
    volatile LONG total;       // 总字节
    volatile LONG doneCount;   // 本次连接收到几个
    volatile LONG failCount;
    volatile LONG lastOk;      // 最近一次：1 成功 0 失败
    volatile LONG lastBytes;
    volatile LONG seq;         // 每完成一个文件 +1，界面靠它判断要不要提示
    char curName[160];         // UTF-8，正在收的文件名
    char lastName[160];        // UTF-8，最近完成的文件名
};

extern FileStat g_file;

// 收过的文件列表（界面展示 + 另存为用）
struct FileItemView {
    int id;
    wchar_t name[160];        // 手机上的原名
    wchar_t path[520];        // 已经落盘的完整路径
    unsigned long long bytes;
    unsigned int secAgo;      // 距今多少秒
};

int FileListSnapshot(FileItemView* out, int max);                               // 最新的在前
bool FileItemCopyTo(int id, const wchar_t* dstPath, wchar_t* err, size_t errCap); // 另存一份

bool FileRecvBegin(const uint8_t* payload, uint32_t len);                  // 解析头部并建文件
void FileRecvChunk(const uint8_t* data, uint32_t len);                     // 写一块
bool FileRecvEnd(uint32_t crc, uint8_t* status, char* msg, size_t msgCap); // 收尾 + 校验
void FileRecvAbort();                                                      // 连接断了
uint32_t Crc32Of(const uint8_t* data, size_t len);                         // 标准 CRC32（自测用）

// ------------------------------------------------------------------ 当前 WiFi
// 电脑连的是哪个网、密码多少，直接显示在界面上，手机照着连就行
struct WifiInfo {
    bool connected;          // 是否已连上某个 WiFi
    bool hasKey;             // 是否成功读到明文密码
    std::string ssid;        // 热点名（UTF-8）
    std::string password;    // 明文密码（UTF-8）
    std::string auth;        // WPA2PSK / WPA3SAE / open …
};

bool WifiQueryCurrent(WifiInfo* out);
int WifiListSaved(WifiInfo* out, int max);   // 本机保存过的 WiFi，最多 max 条

// ------------------------------------------------------------------ 界面
bool UiCreate(HINSTANCE hInst, const char* qrText, unsigned short port);
void UiRefreshQr(const char* qrText);
void UiFitToPhone(int phoneW, int phoneH);       // 窗口按手机画面比例自适应（比例变了才调）
void UiSetRotation(int deg);                     // 手机报了屏幕方向：电脑端据此把画面转正

// ------------------------------------------------------------------ 工具
std::wstring AppDir();                   // exe 所在目录（不带结尾反斜杠）
std::wstring RecvDir();                  // 接收文件目录：exe\接收文件
std::string PickLanIp();                 // 选一张真实网卡的 IPv4，排除虚拟网卡
std::vector<std::string> PickLanIps();   // 全部可用 IPv4，有线优先（手机端逐个试）
std::string BuildPairText(const std::string& ip, unsigned short port);
std::string BuildPairText(const std::vector<std::string>& ips, unsigned short port);
void WriteLogA(const char* text);        // 写 asancast.log（调试/自测用）
std::wstring Widen(const std::string& s);
std::string Narrow(const std::wstring& s);
