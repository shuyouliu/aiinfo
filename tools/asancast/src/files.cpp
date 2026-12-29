// 阿三投屏 - 文件/图片接收：落盘到 exe 同级的「接收文件」目录
// 协议见 common.h：3=开始 4=数据 5=结束 6=应答
#include "common.h"
#include <shlobj.h>

FileStat g_file;

namespace {

FILE* g_fp = nullptr;
std::wstring g_path;                  // 当前写盘路径
std::string g_nameUtf8;               // 手机上带过来的原名
unsigned long long g_expect = 0;      // 声明大小
unsigned long long g_got = 0;         // 已写字节
uint32_t g_crc = 0xFFFFFFFFu;
bool g_skip = false;                  // 出错后仍要把数据吃掉，保持协议不跑偏
bool g_crcTableReady = false;
uint32_t g_crcTable[256];

void CrcInit()
{
    if (g_crcTableReady) return;
    for (uint32_t i = 0; i < 256; ++i) {
        uint32_t c = i;
        for (int k = 0; k < 8; ++k) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
        g_crcTable[i] = c;
    }
    g_crcTableReady = true;
}

inline uint32_t Crc32Update(uint32_t crc, const uint8_t* p, size_t n)
{
    CrcInit();
    for (size_t i = 0; i < n; ++i) crc = g_crcTable[(crc ^ p[i]) & 0xFF] ^ (crc >> 8);
    return crc;
}

void SetStatName(char* dst, size_t cap, const std::string& s)
{
    if (cap == 0) return;
    size_t n = s.size();
    if (n >= cap) n = cap - 1;
    memcpy(dst, s.data(), n);
    dst[n] = 0;
}

// 文件名清洗：去路径分隔符和控制字符，压长度，保留扩展名
std::wstring SafeName(const std::string& utf8)
{
    std::wstring w;
    if (!utf8.empty()) {
        int n = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), (int)utf8.size(), nullptr, 0);
        if (n > 0) {
            w.resize((size_t)n);
            MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), (int)utf8.size(), &w[0], n);
        }
    }
    if (w.empty()) w = L"file";

    std::wstring clean;
    for (wchar_t c : w) {
        if (c == L'\\' || c == L'/' || c == L':' || c == L'*' || c == L'?' ||
            c == L'"' || c == L'<' || c == L'>' || c == L'|' || c < 32) {
            clean.push_back(L'_');
        } else {
            clean.push_back(c);
        }
    }
    // 去掉首尾空格和点（Windows 不允许结尾是点/空格）
    while (!clean.empty() && (clean.back() == L' ' || clean.back() == L'.')) clean.pop_back();
    while (!clean.empty() && (clean.front() == L' ' || clean.front() == L'.')) clean.erase(clean.begin());
    if (clean.empty()) clean = L"file";
    if (clean.size() > 120) clean.resize(120);
    return clean;
}

// 同名时加 (1)(2)…，不动扩展名
std::wstring UniquePath(const std::wstring& dir, const std::wstring& name)
{
    std::wstring path = dir + L"\\" + name;
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) return path;

    size_t dot = name.find_last_of(L'.');
    std::wstring stem = (dot == std::wstring::npos || dot == 0) ? name : name.substr(0, dot);
    std::wstring ext = (dot == std::wstring::npos || dot == 0) ? L"" : name.substr(dot);

    for (int i = 1; i < 1000; ++i) {
        wchar_t buf[32];
        swprintf_s(buf, L"(%d)", i);
        std::wstring candidate = dir + L"\\" + stem + buf + ext;
        if (GetFileAttributesW(candidate.c_str()) == INVALID_FILE_ATTRIBUTES) return candidate;
    }
    return dir + L"\\" + stem + L"(" + std::to_wstring(GetTickCount64()) + L")" + ext;
}

// ---------------------------------------------------------------- 收过的文件
constexpr int kFileListMax = 24;

struct FileRec {
    int id;
    std::wstring name;
    std::wstring path;
    unsigned long long bytes;
    ULONGLONG tick;
};

FileRec g_list[kFileListMax];
int g_listCount = 0;
int g_nextId = 1;
CRITICAL_SECTION g_listCs;
bool g_listCsReady = false;

void ListPush(const std::wstring& name, const std::wstring& path, unsigned long long bytes)
{
    if (!g_listCsReady) {
        InitializeCriticalSection(&g_listCs);
        g_listCsReady = true;
    }
    EnterCriticalSection(&g_listCs);
    if (g_listCount >= kFileListMax) {
        for (int i = 1; i < kFileListMax; ++i) g_list[i - 1] = g_list[i];
        --g_listCount;
    }
    FileRec& r = g_list[g_listCount++];
    r.id = g_nextId++;
    r.name = name;
    r.path = path;
    r.bytes = bytes;
    r.tick = GetTickCount64();
    LeaveCriticalSection(&g_listCs);
}

void CloseCurrent(bool ok, const char* why)
{
    if (g_fp) {
        fflush(g_fp);
        fclose(g_fp);
        g_fp = nullptr;
    }

    if (!g_skip) {
        InterlockedExchange(&g_file.active, 0);
        InterlockedExchange(&g_file.lastBytes, (LONG)(g_got > 0x7FFFFFFF ? 0x7FFFFFFF : g_got));
        InterlockedExchange(&g_file.lastOk, ok ? 1 : 0);
        if (ok) {
            SetStatName(g_file.lastName, sizeof(g_file.lastName), g_nameUtf8);
            InterlockedIncrement(&g_file.doneCount);
            ListPush(SafeName(g_nameUtf8), g_path, g_got);
        } else {
            InterlockedIncrement(&g_file.failCount);
        }
        InterlockedIncrement(&g_file.seq);

        char line[512];
        sprintf_s(line, sizeof(line), "file: %s %s (%llu bytes)%s%s",
                  ok ? "ok" : "fail", g_nameUtf8.c_str(), g_got,
                  why && why[0] ? " " : "", why ? why : "");
        WriteLogA(line);
    }

    g_path.clear();
    g_nameUtf8.clear();
    g_expect = 0;
    g_got = 0;
    g_crc = 0xFFFFFFFFu;
    g_skip = false;
}

}  // namespace

uint32_t Crc32Of(const uint8_t* data, size_t len)
{
    return ~Crc32Update(0xFFFFFFFFu, data, len);
}

std::wstring RecvDir()
{
    std::wstring dir = AppDir() + L"\\接收文件";
    if (CreateDirectoryW(dir.c_str(), nullptr) == 0) {
        DWORD err = GetLastError();
        if (err != ERROR_ALREADY_EXISTS) {
            // exe 目录不可写（比如装在 Program Files），退到「文档」
            wchar_t docs[MAX_PATH] = {0};
            if (SUCCEEDED(SHGetFolderPathW(nullptr, 0x0005 /*CSIDL_PERSONAL*/, nullptr, 0, docs))) {
                dir = std::wstring(docs) + L"\\阿三投屏接收";
                CreateDirectoryW(dir.c_str(), nullptr);
            }
        }
    }
    return dir;
}

bool FileRecvBegin(const uint8_t* payload, uint32_t len)
{
    // nameLen(u16) | name | size(u64) | kind(u8)
    if (!payload || len < 11) return false;

    uint16_t nameLen = (uint16_t)(payload[0] | (payload[1] << 8));
    if (nameLen == 0 || (uint32_t)nameLen + 2 + 8 + 1 > len) return false;

    std::string name((const char*)(payload + 2), nameLen);
    const uint8_t* p = payload + 2 + nameLen;
    unsigned long long size = 0;
    for (int i = 0; i < 8; ++i) size |= ((unsigned long long)p[i]) << (8 * i);
    uint8_t kind = p[8];
    (void)kind;

    // 上一个还没收完就来了新的：按失败收尾
    if (g_fp) CloseCurrent(false, "superseded");

    g_nameUtf8 = name;
    g_expect = size;
    g_got = 0;
    g_crc = 0xFFFFFFFFu;
    g_skip = false;

    SetStatName(g_file.curName, sizeof(g_file.curName), name);
    InterlockedExchange(&g_file.got, 0);
    InterlockedExchange(&g_file.total, (LONG)(size > 0x7FFFFFFF ? 0x7FFFFFFF : size));
    InterlockedExchange(&g_file.active, 1);

    if (size > kMaxFileSize) {
        g_skip = true;
        InterlockedExchange(&g_file.active, 0);
        InterlockedIncrement(&g_file.failCount);
        InterlockedIncrement(&g_file.seq);
        WriteLogA("file: refused, too large");
        return false;
    }

    std::wstring dir = RecvDir();
    g_path = UniquePath(dir, SafeName(name));

    if (_wfopen_s(&g_fp, g_path.c_str(), L"wb") != 0 || !g_fp) {
        g_fp = nullptr;
        g_skip = true;
        InterlockedExchange(&g_file.active, 0);
        InterlockedIncrement(&g_file.failCount);
        InterlockedIncrement(&g_file.seq);
        WriteLogA("file: open failed");
        return false;
    }

    char line[512];
    sprintf_s(line, sizeof(line), "file: begin %s (%llu bytes)", name.c_str(), size);
    WriteLogA(line);
    return true;
}

void FileRecvChunk(const uint8_t* data, uint32_t len)
{
    if (!data || len == 0) return;
    g_crc = Crc32Update(g_crc, data, len);

    if (g_skip || !g_fp) {
        g_got += len;
        return;
    }

    if (g_expect > 0 && g_got + len > g_expect) {
        // 比声明的大：截到声明大小
        len = (uint32_t)(g_expect - g_got);
    }
    if (len > 0) {
        size_t wrote = fwrite(data, 1, len, g_fp);
        g_got += wrote;
        if (wrote != len) {
            CloseCurrent(false, "disk write failed");
            return;
        }
    }
    if (g_got > 0x7FFFFFFF) InterlockedExchange(&g_file.got, 0x7FFFFFFF);
    else InterlockedExchange(&g_file.got, (LONG)g_got);
}

bool FileRecvEnd(uint32_t crc, uint8_t* status, char* msg, size_t msgCap)
{
    bool ok = true;
    const char* why = "";

    if (g_expect > 0 && g_got != g_expect) {
        ok = false;
        why = "size mismatch";
    } else if (crc != 0 && (~g_crc) != crc) {
        ok = false;
        why = "crc mismatch";
    }

    if (ok) {
        CloseCurrent(true, "");
    } else {
        std::wstring badPath = g_path;      // CloseCurrent 会清空 g_path，先留一份
        CloseCurrent(false, why);
        if (!badPath.empty()) DeleteFileW(badPath.c_str());   // 残缺文件删掉
    }

    if (status) *status = ok ? 0 : 1;
    if (msg && msgCap) {
        if (ok) {
            strncpy_s(msg, msgCap, "ok", _TRUNCATE);
        } else {
            strncpy_s(msg, msgCap, why[0] ? why : "failed", _TRUNCATE);
        }
    }
    return ok;
}

void FileRecvAbort()
{
    if (g_fp) {
        std::wstring badPath = g_path;
        CloseCurrent(false, "connection closed");
        if (!badPath.empty()) DeleteFileW(badPath.c_str());   // 半截文件删掉
    }
}

// ---------------------------------------------------------------- 列表查询/另存
int FileListSnapshot(FileItemView* out, int max)
{
    if (!out || max <= 0 || !g_listCsReady) return 0;

    EnterCriticalSection(&g_listCs);
    int n = 0;
    ULONGLONG now = GetTickCount64();
    for (int i = g_listCount - 1; i >= 0 && n < max; --i, ++n) {
        const FileRec& r = g_list[i];
        FileItemView& v = out[n];
        memset(&v, 0, sizeof(v));
        v.id = r.id;
        wcsncpy_s(v.name, r.name.c_str(), _TRUNCATE);
        wcsncpy_s(v.path, r.path.c_str(), _TRUNCATE);
        v.bytes = r.bytes;
        v.secAgo = (unsigned int)((now - r.tick) / 1000);
    }
    LeaveCriticalSection(&g_listCs);
    return n;
}

bool FileItemCopyTo(int id, const wchar_t* dstPath, wchar_t* err, size_t errCap)
{
    if (!dstPath || !dstPath[0]) return false;
    if (err && errCap) err[0] = 0;

    std::wstring src;
    if (g_listCsReady) {
        EnterCriticalSection(&g_listCs);
        for (int i = 0; i < g_listCount; ++i) {
            if (g_list[i].id == id) {
                src = g_list[i].path;
                break;
            }
        }
        LeaveCriticalSection(&g_listCs);
    }
    if (src.empty()) {
        if (err && errCap) wcsncpy_s(err, errCap, L"找不到这条记录", _TRUNCATE);
        return false;
    }
    if (CopyFileW(src.c_str(), dstPath, FALSE)) return true;
    if (err && errCap) {
        swprintf_s(err, errCap, L"复制失败（错误 %lu）", (unsigned long)GetLastError());
    }
    return false;
}
