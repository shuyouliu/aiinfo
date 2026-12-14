// 阿三信息（AsanInfo）- 数据层
// 默认数据目录：<exe 目录>\data（和程序放一起，好找、能整个拷走）
// 想换个位置：菜单「数据目录…」，或者在 exe 旁边写 datadir.txt（UTF-8 单行路径）
// 首次启动时这里没有 projects.json，会把老的 %APPDATA%\FloatClock\projects.json 连同 history 一起复制过来
// 格式 v3：{ version, activeProjectId, activePageId,
//            projects:[{ id, name, updatedAt, pages:[{ id, name, text, updatedAt }] }] }
#include "common.h"
#include <shlobj.h>
#include <commdlg.h>
#include <cstdio>
#include <cstdlib>
#include <cwchar>

// ------------------------------------------------------------------ 字符串工具
std::wstring Utf8ToWide(const std::string& s)
{
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    if (n <= 0) return std::wstring();
    std::wstring out((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &out[0], n);
    return out;
}

std::string WideToUtf8(const std::wstring& s)
{
    if (s.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return std::string();
    std::string out((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), &out[0], n, nullptr, nullptr);
    return out;
}

std::wstring TrimStr(const std::wstring& s)
{
    size_t b = 0, e = s.size();
    while (b < e && (s[b] == L' ' || s[b] == L'\t' || s[b] == L'\r' || s[b] == L'\n')) ++b;
    while (e > b && (s[e - 1] == L' ' || s[e - 1] == L'\t' || s[e - 1] == L'\r' || s[e - 1] == L'\n')) --e;
    return s.substr(b, e - b);
}

std::wstring FormatInt(long long v)
{
    wchar_t buf[32];
    _snwprintf(buf, 32, L"%lld", v);
    buf[31] = L'\0';
    return buf;
}

void GetStamp(wchar_t* buf, int cch)
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    _snwprintf(buf, (size_t)cch, L"%04d-%02d-%02d %02d:%02d:%02d",
               st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    if (cch > 0) buf[cch - 1] = L'\0';
}

int LineCountOf(const std::wstring& text)
{
    int count = 0;
    size_t start = 0;
    while (start <= text.size())
    {
        size_t nl = text.find(L'\n', start);
        size_t end = (nl == std::wstring::npos) ? text.size() : nl;
        if (TrimStr(text.substr(start, end - start)).size() > 0) ++count;
        if (nl == std::wstring::npos) break;
        start = nl + 1;
    }
    return count;
}

long long NowMs()
{
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    ULARGE_INTEGER u;
    u.LowPart  = ft.dwLowDateTime;
    u.HighPart = ft.dwHighDateTime;
    return (long long)(u.QuadPart / 10000ull) - 11644473600000ll;
}

// ------------------------------------------------------------------ 文件
static void EnsureDir(const std::wstring& dir)
{
    if (!dir.empty()) SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
}

bool FileExists(const std::wstring& path)
{
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

long long FileSizeOf(const std::wstring& path)
{
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad)) return 0;
    ULARGE_INTEGER u;
    u.LowPart  = fad.nFileSizeLow;
    u.HighPart = fad.nFileSizeHigh;
    return (long long)u.QuadPart;
}

bool FileReadText(const std::wstring& path, std::wstring* out)
{
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;

    LARGE_INTEGER size;
    if (!GetFileSizeEx(h, &size) || size.QuadPart > 64 * 1024 * 1024)
    {
        CloseHandle(h);
        return false;
    }
    std::string buf((size_t)size.QuadPart, '\0');
    DWORD read = 0;
    BOOL ok = buf.empty() ? TRUE : ReadFile(h, &buf[0], (DWORD)buf.size(), &read, nullptr);
    CloseHandle(h);
    if (!ok) return false;
    if (read < buf.size()) buf.resize(read);
    *out = Utf8ToWide(buf);
    if (!out->empty() && (*out)[0] == 0xFEFF) out->erase(0, 1);
    return true;
}

// 先写 .tmp 再原子替换：断电/崩溃不会把原文件写成半截
bool FileWriteText(const std::wstring& path, const std::wstring& text, bool bom)
{
    std::string bytes = WideToUtf8(text);
    if (bom)
    {
        bytes.insert(0, 1, '\xEF');
        bytes.insert(1, 1, '\xBB');
        bytes.insert(2, 1, '\xBF');
    }

    std::wstring tmp = path + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = bytes.empty() ? TRUE : WriteFile(h, bytes.data(), (DWORD)bytes.size(), &written, nullptr);
    if (ok && written < bytes.size()) ok = FALSE;
    FlushFileBuffers(h);
    CloseHandle(h);
    if (!ok)
    {
        DeleteFileW(tmp.c_str());
        return false;
    }
    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING))
    {
        DeleteFileW(tmp.c_str());
        return false;
    }
    return true;
}

bool FileAppendText(const std::wstring& path, const std::wstring& text)
{
    std::string bytes = WideToUtf8(text);
    HANDLE h = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr,
                           OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = bytes.empty() ? TRUE : WriteFile(h, bytes.data(), (DWORD)bytes.size(), &written, nullptr);
    CloseHandle(h);
    return ok != FALSE;
}

// ------------------------------------------------------------------ 目录
static std::wstring AppDataDir()
{
    wchar_t appdata[MAX_PATH] = { 0 };
    GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH);
    std::wstring dir = appdata;
    if (!dir.empty() && dir.back() != L'\\') dir += L'\\';
    dir += kAppSlug;
    return dir;
}

static std::wstring ExeDir()
{
    wchar_t path[MAX_PATH] = { 0 };
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring s = path;
    size_t p = s.find_last_of(L"\\/");
    return (p == std::wstring::npos) ? std::wstring(L".") : s.substr(0, p);
}

static std::wstring DataDirFile()
{
    return ExeDir() + L"\\datadir.txt";
}

// 目录能不能写：装在 Program Files 里时不能，得回退到 %APPDATA%
static bool DirWritable(const std::wstring& dir)
{
    std::wstring probe = dir + L"\\~fc_probe.tmp";
    HANDLE h = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    CloseHandle(h);
    return true;
}

std::wstring StoreDir()
{
    if (!g_cfg.dataDir.empty()) return g_cfg.dataDir;

    std::wstring chosen;
    std::wstring raw;
    if (FileReadText(DataDirFile(), &raw)) chosen = TrimStr(raw);
    if (chosen.empty()) chosen = ExeDir() + L"\\data";

    EnsureDir(chosen);
    if (!DirWritable(chosen))
    {
        chosen = AppDataDir();
        EnsureDir(chosen);
    }
    g_cfg.dataDir = chosen;
    return chosen;
}

std::wstring HistoryDir()
{
    std::wstring dir = StoreDir() + L"\\history";
    EnsureDir(dir);
    return dir;
}

std::wstring StorePathOf()
{
    return StoreDir() + L"\\projects.json";
}

static void MoveDirContents(const std::wstring& from, const std::wstring& to)
{
    if (from.empty() || to.empty()) return;
    if (_wcsicmp(from.c_str(), to.c_str()) == 0) return;
    EnsureDir(to);

    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((from + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do
    {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        std::wstring src = from + L"\\" + fd.cFileName;
        std::wstring dst = to + L"\\" + fd.cFileName;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) MoveDirContents(src, dst);
        else if (!FileExists(dst)) MoveFileW(src.c_str(), dst.c_str());
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

// 把数据搬到新目录并记住。moveFiles=true 时连现有 json 和 history 一起搬走。
bool SetStoreDir(const std::wstring& dir, bool moveFiles)
{
    std::wstring target = TrimStr(dir);
    if (target.empty()) return false;
    while (target.size() > 3 && (target.back() == L'\\' || target.back() == L'/')) target.pop_back();

    EnsureDir(target);
    if (!DirWritable(target))
    {
        MessageBoxW(g_hwnd, L"这个目录没有写权限，换一个再试。", kAppName, MB_ICONERROR);
        return false;
    }

    StoreSaveNow();
    HistoryFlush();

    std::wstring oldDir = StoreDir();
    if (_wcsicmp(oldDir.c_str(), target.c_str()) == 0) return true;

    // datadir.txt 是唯一记住目录的地方
    FileWriteText(DataDirFile(), target, false);

    if (moveFiles)
    {
        std::wstring oldJson = oldDir + L"\\projects.json";
        std::wstring newJson = target + L"\\projects.json";
        if (FileExists(oldJson))
        {
            // 目标已有数据就留个 .bak，防手滑
            if (FileExists(newJson)) CopyFileW(newJson.c_str(), (newJson + L".bak").c_str(), FALSE);
            if (!MoveFileExW(oldJson.c_str(), newJson.c_str(), MOVEFILE_REPLACE_EXISTING))
                CopyFileW(oldJson.c_str(), newJson.c_str(), FALSE);
        }
        MoveDirContents(oldDir + L"\\history", target + L"\\history");
    }

    g_cfg.dataDir = target;
    HistoryInit();
    return true;
}

// 弹文件夹选择框
bool PickStoreDir()
{
    BROWSEINFOW bi;
    ZeroMemory(&bi, sizeof(bi));
    bi.hwndOwner = g_hwnd;
    bi.lpszTitle = L"选择阿三信息保存数据的位置";
    bi.ulFlags   = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE | BIF_USENEWUI;

    LPITEMIDLIST pidl = SHBrowseForFolderW(&bi);
    if (!pidl) return false;

    wchar_t path[MAX_PATH] = { 0 };
    bool ok = SHGetPathFromIDListW(pidl, path) != FALSE;
    CoTaskMemFree(pidl);
    if (!ok || !path[0]) return false;

    std::wstring dir = path;
    std::wstring msg = L"把数据保存到：\n" + dir +
                       L"\n\n现有的项目和修改历史会一起搬过去。继续？";
    if (MessageBoxW(g_hwnd, msg.c_str(), kAppName, MB_ICONQUESTION | MB_YESNO | MB_DEFBUTTON1) != IDYES)
        return false;

    if (!SetStoreDir(dir, true))
    {
        UiSetToast(L"目录切换失败");
        return false;
    }
    UiSetStatus(L"数据目录：" + StoreDir());
    return true;
}

// ------------------------------------------------------------------ 迁移
static std::wstring ItemKind(const std::wstring& raw)
{
    std::wstring t = TrimStr(raw);
    if (t.empty()) return L"blank";
    if (t.rfind(L"-D", 0) == 0 || t.rfind(L"--", 0) == 0) return L"param";
    if (t.find(L"://") != std::wstring::npos) return L"link";
    if (!t.empty() && t[0] == L'/') return L"path";
    if (t.size() > 2 && iswalpha((wint_t)t[0]) && t[1] == L':') return L"path";
    if (t.rfind(L"~/", 0) == 0) return L"path";
    return L"other";
}

// v1 的一行一条数组 → 整块文本，在类型跳变处补空行还原分段
static std::wstring MigrateItems(const std::vector<std::wstring>& items)
{
    std::vector<std::wstring> lines;
    bool hasPrev = false;
    std::wstring prevKind;
    for (const std::wstring& raw : items)
    {
        if (TrimStr(raw).empty()) continue;
        std::wstring kind = ItemKind(raw);
        if (hasPrev && kind != prevKind && !lines.empty() && !lines.back().empty())
        {
            lines.push_back(L"");
        }
        lines.push_back(raw);
        prevKind = kind;
        hasPrev = true;
    }

    std::wstring out;
    for (size_t i = 0; i < lines.size(); ++i)
    {
        if (i) out += L'\n';
        out += lines[i];
    }
    return out;
}

// ------------------------------------------------------------------ 种子数据（全占位，不含真实环境）
static const wchar_t* kSeedText =
    L"原型：http://10.0.0.10:8080/doc.html\n"
    L"需求文档：http://10.0.0.10:8080/device.pdf\n"
    L"\n"
    L"/opt/app/deploy\n"
    L"\n"
    L"10.0.0.10\n"
    L"http://10.0.0.10:8080/login  demo/demo123\n"
    L"\n"
    L"-Dspring.cloud.nacos.discovery.service=demo-local\n"
    L"-Dxxl-job.enable=false\n"
    L"-Dspring.kafka.consumer.group-id=testdemo-local\n"
    L"\n"
    L"v1.0.0.0\n"
    L"\n"
    L"http://10.0.0.10:8081  demo/demo123\n"
    L"https://devops.example.com/\n"
    L"\n"
    L"10.0.0.10  3306  demo_user  1.0.0\n"
    L"mysql 10.0.0.10";

static std::wstring NewId()
{
    static unsigned seq = 0;
    wchar_t buf[64];
    _snwprintf(buf, 64, L"p_%llx%x", (unsigned long long)GetTickCount64(), ++seq);
    buf[63] = L'\0';
    return buf;
}

// ------------------------------------------------------------------ 读写
static void AddDefaultPage(Project& p, const std::wstring& text)
{
    DocPage g;
    g.id        = NewId();
    g.name      = L"默认";
    g.text      = text;
    g.updatedAt = p.updatedAt;
    p.pages.push_back(std::move(g));
}

// 老版本数据在 %APPDATA%\FloatClock（2.0 及更早），首次迁到新目录时复制一份过来
// 递归复制目录内容，已存在的文件不覆盖（复制不移动，旧版本还能继续用）
static void CopyTree(const std::wstring& from, const std::wstring& to)
{
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((from + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    EnsureDir(to);
    do
    {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        std::wstring src = from + L"\\" + fd.cFileName;
        std::wstring dst = to + L"\\" + fd.cFileName;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) CopyTree(src, dst);
        else if (!FileExists(dst)) CopyFileW(src.c_str(), dst.c_str(), FALSE);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

static void MigrateLegacyStore()
{
    std::wstring newPath = StorePathOf();
    if (FileExists(newPath)) return;

    wchar_t appdata[MAX_PATH] = { 0 };
    GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH);
    std::wstring legacyDir = std::wstring(appdata) + L"\\FloatClock";
    std::wstring legacy = legacyDir + L"\\projects.json";
    if (!FileExists(legacy)) return;
    if (_wcsicmp(legacy.c_str(), newPath.c_str()) == 0) return;
    CopyFileW(legacy.c_str(), newPath.c_str(), FALSE);

    // 修改历史一起搬过来，别让用户重启后看不到旧版本
    std::wstring newDir = StoreDir();
    if (_wcsicmp(legacyDir.c_str(), newDir.c_str()) != 0)
        CopyTree(legacyDir + L"\\history", newDir + L"\\history");
}

void StoreLoad()
{
    g_store.version = 4;
    g_store.projects.clear();
    g_store.activeId.clear();
    g_store.activePageId.clear();

    MigrateLegacyStore();

    std::wstring raw;
    bool loaded = false;
    if (FileReadText(StorePathOf(), &raw))
    {
        JsonValue root;
        if (JsonParse(raw, &root) && root.type == JsonValue::Obj)
        {
            const JsonValue* projects = root.Get(L"projects");
            if (projects && projects->type == JsonValue::Arr)
            {
                for (size_t i = 0; i < projects->arr.size(); ++i)
                {
                    const JsonValue* item = projects->At(i);
                    if (!item || item->type != JsonValue::Obj) continue;
                    const JsonValue* name = item->Get(L"name");
                    if (!name || name->type != JsonValue::Str) continue;

                    Project p;
                    p.name = name->str;
                    const JsonValue* id = item->Get(L"id");
                    p.id = (id && id->type == JsonValue::Str && !id->str.empty()) ? id->str : NewId();

                    const JsonValue* upd = item->Get(L"updatedAt");
                    p.updatedAt = (upd && upd->type == JsonValue::Num) ? (long long)upd->num : NowMs();

                    const JsonValue* pages = item->Get(L"pages");
                    if (pages && pages->type == JsonValue::Arr)
                    {
                        for (size_t k = 0; k < pages->arr.size(); ++k)
                        {
                            const JsonValue* pg = pages->At(k);
                            if (!pg || pg->type != JsonValue::Obj) continue;
                            DocPage g;
                            const JsonValue* gid = pg->Get(L"id");
                            g.id = (gid && gid->type == JsonValue::Str && !gid->str.empty()) ? gid->str : NewId();
                            const JsonValue* gname = pg->Get(L"name");
                            g.name = (gname && gname->type == JsonValue::Str && !gname->str.empty())
                                     ? gname->str : L"默认";
                            const JsonValue* gtext = pg->Get(L"text");
                            if (gtext && gtext->type == JsonValue::Str) g.text = gtext->str;
                            const JsonValue* gupd = pg->Get(L"updatedAt");
                            g.updatedAt = (gupd && gupd->type == JsonValue::Num) ? (long long)gupd->num : p.updatedAt;
                            p.pages.push_back(std::move(g));
                        }
                    }

                    // v2 的整块 text / v1 的 items 数组 → 一页「默认」
                    if (p.pages.empty())
                    {
                        const JsonValue* text = item->Get(L"text");
                        if (text && text->type == JsonValue::Str)
                        {
                            AddDefaultPage(p, text->str);
                        }
                        else
                        {
                            std::wstring migrated;
                            const JsonValue* items = item->Get(L"items");
                            if (items && items->type == JsonValue::Arr)
                            {
                                std::vector<std::wstring> list;
                                for (size_t k = 0; k < items->arr.size(); ++k)
                                {
                                    const JsonValue* it = items->At(k);
                                    if (!it) continue;
                                    if (it->type == JsonValue::Str) list.push_back(it->str);
                                    else if (it->type == JsonValue::Obj)
                                    {
                                        const JsonValue* tx = it->Get(L"text");
                                        if (tx && tx->type == JsonValue::Str) list.push_back(tx->str);
                                    }
                                }
                                migrated = MigrateItems(list);
                            }
                            AddDefaultPage(p, migrated);
                        }
                    }

                    // 项目快捷方式
                    const JsonValue* scs = item->Get(L"shortcuts");
                    if (scs && scs->type == JsonValue::Arr)
                    {
                        for (size_t k = 0; k < scs->arr.size(); ++k)
                        {
                            const JsonValue* it = scs->At(k);
                            if (!it || it->type != JsonValue::Obj) continue;
                            const JsonValue* tg = it->Get(L"target");
                            if (!tg || tg->type != JsonValue::Str || tg->str.empty()) continue;
                            Shortcut sc;
                            sc.target = tg->str;
                            const JsonValue* nm = it->Get(L"name");
                            sc.name   = (nm && nm->type == JsonValue::Str && !nm->str.empty()) ? nm->str : tg->str;
                            const JsonValue* kd = it->Get(L"kind");
                            sc.kind   = (kd && kd->type == JsonValue::Num) ? (int)kd->num : 0;
                            p.shortcuts.push_back(std::move(sc));
                        }
                    }

                    g_store.projects.push_back(std::move(p));

                    // 本项目账号（含卖状态历史）
                    {
                        Project& back = g_store.projects.back();
                        const JsonValue* accs = item->Get(L"accounts");
                        if (accs && accs->type == JsonValue::Arr)
                        {
                            for (size_t k = 0; k < accs->arr.size(); ++k)
                            {
                                const JsonValue* it = accs->At(k);
                                if (!it || it->type != JsonValue::Obj) continue;
                                Account a;
                                const JsonValue* aid = it->Get(L"id");
                                a.id = (aid && aid->type == JsonValue::Str && !aid->str.empty()) ? aid->str : NewId();
                                const JsonValue* acc = it->Get(L"account");
                                if (acc && acc->type == JsonValue::Str) a.account = acc->str;
                                if (a.account.empty()) continue;
                                const JsonValue* pwd = it->Get(L"password");
                                if (pwd && pwd->type == JsonValue::Str) a.password = pwd->str;
                                const JsonValue* nt = it->Get(L"note");
                                if (nt && nt->type == JsonValue::Str) a.note = nt->str;
                                const JsonValue* sl = it->Get(L"sell");
                                if (sl) a.sell = (sl->type == JsonValue::Bool) ? sl->b
                                                      : (sl->type == JsonValue::Num && sl->num != 0);
                                const JsonValue* au = it->Get(L"updatedAt");
                                a.updatedAt = (au && au->type == JsonValue::Num) ? (long long)au->num : back.updatedAt;
                                const JsonValue* ca = it->Get(L"createdAt");
                                a.createdAt = (ca && ca->type == JsonValue::Num) ? (long long)ca->num : a.updatedAt;

                                const JsonValue* hs = it->Get(L"hist");
                                if (hs && hs->type == JsonValue::Arr)
                                {
                                    for (size_t h = 0; h < hs->arr.size(); ++h)
                                    {
                                        const JsonValue* he = hs->At(h);
                                        if (!he || he->type != JsonValue::Obj) continue;
                                        AccHistEntry e;
                                        const JsonValue* t = he->Get(L"t");
                                        e.t = (t && t->type == JsonValue::Num) ? (long long)t->num : a.updatedAt;
                                        const JsonValue* to = he->Get(L"to");
                                        if (to) e.to = (to->type == JsonValue::Bool) ? to->b
                                                           : (to->type == JsonValue::Num && to->num != 0);
                                        const JsonValue* hn = he->Get(L"note");
                                        if (hn && hn->type == JsonValue::Str) e.note = hn->str;
                                        a.hist.push_back(std::move(e));
                                    }
                                }
                                back.accounts.push_back(std::move(a));
                            }
                        }
                    }
                }
            }
            // 常用快捷方式库
            g_store.common.clear();
            const JsonValue* common = root.Get(L"common");
            if (common && common->type == JsonValue::Arr)
            {
                for (size_t i = 0; i < common->arr.size(); ++i)
                {
                    const JsonValue* it = common->At(i);
                    if (!it || it->type != JsonValue::Obj) continue;
                    Shortcut sc;
                    const JsonValue* nm = it->Get(L"name");
                    const JsonValue* tg = it->Get(L"target");
                    if (!tg || tg->type != JsonValue::Str || tg->str.empty()) continue;
                    sc.target = tg->str;
                    sc.name   = (nm && nm->type == JsonValue::Str && !nm->str.empty()) ? nm->str : tg->str;
                    const JsonValue* kd = it->Get(L"kind");
                    sc.kind   = (kd && kd->type == JsonValue::Num) ? (int)kd->num : 0;
                    g_store.common.push_back(std::move(sc));
                }
            }
            const JsonValue* active = root.Get(L"activeProjectId");
            if (active && active->type == JsonValue::Str) g_store.activeId = active->str;
            const JsonValue* activePage = root.Get(L"activePageId");
            if (activePage && activePage->type == JsonValue::Str) g_store.activePageId = activePage->str;
            loaded = true;
        }
    }

    if (!loaded)
    {
        Project p;
        p.id        = NewId();
        p.name      = L"设备管理平台";
        p.updatedAt = NowMs();
        AddDefaultPage(p, kSeedText);
        g_store.projects.push_back(std::move(p));
    }

    if (g_store.projects.empty())
    {
        Project p;
        p.id        = NewId();
        p.name      = L"新项目 1";
        p.updatedAt = NowMs();
        AddDefaultPage(p, L"");
        g_store.projects.push_back(std::move(p));
    }

    // 任何项目都不能没有页
    for (Project& p : g_store.projects)
    {
        if (p.pages.empty()) AddDefaultPage(p, L"");
        if (p.updatedAt <= 0) p.updatedAt = NowMs();
    }

    bool found = false;
    for (const Project& p : g_store.projects)
    {
        if (p.id == g_store.activeId) { found = true; break; }
    }
    if (!found) g_store.activeId = g_store.projects.front().id;

    // 当前页 id 为空或指向别处（比如别人手改过文件）时，落到该项目的第一页
    Project* act = ActiveProject();
    if (act && !FindPage(act, g_store.activePageId))
        g_store.activePageId = act->pages.front().id;

    HistoryInit();
    StoreSaveNow();
}

static std::wstring SerializeStore()
{
    std::wstring out;
    out += L"{\n";
    out += L"  \"version\": 4,\n";
    out += L"  \"activeProjectId\": \"" + JsonEscape(g_store.activeId) + L"\",\n";
    out += L"  \"activePageId\": \"" + JsonEscape(g_store.activePageId) + L"\",\n";
    out += L"  \"projects\": [\n";
    for (size_t i = 0; i < g_store.projects.size(); ++i)
    {
        const Project& p = g_store.projects[i];
        out += L"    {\n";
        out += L"      \"id\": \"" + JsonEscape(p.id) + L"\",\n";
        out += L"      \"name\": \"" + JsonEscape(p.name) + L"\",\n";
        out += L"      \"updatedAt\": " + FormatInt(p.updatedAt) + L",\n";
        out += L"      \"pages\": [\n";
        for (size_t k = 0; k < p.pages.size(); ++k)
        {
            const DocPage& g = p.pages[k];
            out += L"        {\n";
            out += L"          \"id\": \"" + JsonEscape(g.id) + L"\",\n";
            out += L"          \"name\": \"" + JsonEscape(g.name) + L"\",\n";
            out += L"          \"text\": \"" + JsonEscape(g.text) + L"\",\n";
            out += L"          \"updatedAt\": " + FormatInt(g.updatedAt) + L"\n";
            out += L"        }";
            if (k + 1 < p.pages.size()) out += L',';
            out += L"\n";
        }
        out += L"      ]"; 
        // 项目快捷方式
        if (!p.shortcuts.empty())
        {
            out += L",\n      \"shortcuts\": [\n";
            for (size_t k = 0; k < p.shortcuts.size(); ++k)
            {
                const Shortcut& sc = p.shortcuts[k];
                out += L"        { \"name\": \"" + JsonEscape(sc.name) + L"\", \"target\": \""
                     + JsonEscape(sc.target) + L"\", \"kind\": " + FormatInt(sc.kind) + L" }";
                if (k + 1 < p.shortcuts.size()) out += L',';
                out += L"\n";
            }
            out += L"      ]";
        }

        // 本项目账号（含卖状态历史，只有真变过状态才有记录）
        if (!p.accounts.empty())
        {
            out += L",\n      \"accounts\": [\n";
            for (size_t k = 0; k < p.accounts.size(); ++k)
            {
                const Account& a = p.accounts[k];
                out += L"        { \"id\": \"" + JsonEscape(a.id) + L"\", "
                       L"\"account\": \"" + JsonEscape(a.account) + L"\", "
                       L"\"password\": \"" + JsonEscape(a.password) + L"\", "
                       L"\"note\": \"" + JsonEscape(a.note) + L"\", "
                       L"\"sell\": " + (a.sell ? L"true" : L"false") + L", "
                       L"\"createdAt\": " + FormatInt(a.createdAt > 0 ? a.createdAt : a.updatedAt) + L", "
                       L"\"updatedAt\": " + FormatInt(a.updatedAt);
                if (a.hist.empty())
                {
                    out += L" }";
                }
                else
                {
                    out += L",\n          \"hist\": [\n";
                    for (size_t h = 0; h < a.hist.size(); ++h)
                    {
                        const AccHistEntry& e = a.hist[h];
                        out += L"            { \"t\": " + FormatInt(e.t) +
                               L", \"to\": " + (e.to ? L"true" : L"false") +
                               L", \"note\": \"" + JsonEscape(e.note) + L"\" }";
                        if (h + 1 < a.hist.size()) out += L',';
                        out += L"\n";
                    }
                    out += L"          ] }";
                }
                if (k + 1 < p.accounts.size()) out += L',';
                out += L"\n";
            }
            out += L"      ]\n";
        }
        else
        {
            out += L"\n";
        }
        out += L"    }";
        if (i + 1 < g_store.projects.size()) out += L',';
        out += L"\n";
    }
    out += L"  ]";
    if (!g_store.common.empty())
    {
        out += L",\n  \"common\": [\n";
        for (size_t i = 0; i < g_store.common.size(); ++i)
        {
            const Shortcut& sc = g_store.common[i];
            out += L"    { \"name\": \"" + JsonEscape(sc.name) + L"\", \"target\": \""
                 + JsonEscape(sc.target) + L"\", \"kind\": " + FormatInt(sc.kind) + L" }";
            if (i + 1 < g_store.common.size()) out += L',';
            out += L"\n";
        }
        out += L"  ]\n";
    }
    else
    {
        out += L"\n";
    }
    out += L"}\n";
    return out;
}

void StoreAddShortcut(const Shortcut& sc)
{
    Project* p = ActiveProject();
    if (!p) return;
    Shortcut s = sc;
    if (s.name.empty()) s.name = s.target;
    // 同名同目标已存在就不重复加
    for (const Shortcut& c : p->shortcuts)
        if (c.target == s.target && c.name == s.name) return;
    p->shortcuts.push_back(s);
    p->updatedAt = NowMs();
    bool has = false;
    for (const Shortcut& c : g_store.common)
        if (c.target == s.target) { has = true; break; }
    if (!has) g_store.common.push_back(s);
    StoreSaveNow();
    InvalidateAll();
    UiSetToast(L"已添加快捷方式：" + s.name);
}

void StoreRemoveShortcut(int index)
{
    Project* p = ActiveProject();
    if (!p || index < 0 || index >= (int)p->shortcuts.size()) return;
    std::wstring nm = p->shortcuts[(size_t)index].name;
    p->shortcuts.erase(p->shortcuts.begin() + (ptrdiff_t)index);
    p->updatedAt = NowMs();
    StoreSaveNow();
    InvalidateAll();
    UiSetToast(L"已删除快捷方式：" + nm);
}

void StoreRenameShortcut(int index, const std::wstring& name)
{
    Project* p = ActiveProject();
    if (!p || index < 0 || index >= (int)p->shortcuts.size()) return;
    std::wstring nm = TrimStr(name);
    if (nm.empty()) return;
    Shortcut& sc = p->shortcuts[(size_t)index];
    if (sc.name == nm) return;
    std::wstring oldTarget = sc.target;
    sc.name = nm;
    // 常用库里同目标的条目跟着改，下次添加时名字一致
    for (Shortcut& c : g_store.common)
        if (c.target == oldTarget) c.name = nm;
    p->updatedAt = NowMs();
    StoreSaveNow();
    InvalidateAll();
    UiSetToast(L"已改名为：" + nm);
}

void StoreSaveNow()
{
    FileWriteText(StorePathOf(), SerializeStore(), false);
}

void StoreSaveAsync()
{
    if (!g_hwnd) { StoreSaveNow(); return; }
    // id=2 的定时器做 120ms 防抖：连续打字只落盘一次
    SetTimer(g_hwnd, 2, 120, nullptr);
}

// 编辑器里的内容 → 当前页
void StoreSyncActiveText(){
    DocPage* g = ActivePage();
    if (!g) return;
    std::wstring now = DocGetText();
    if (now == g->text) return;
    g->text      = now;
    g->updatedAt = NowMs();
    Project* p = ActiveProject();
    if (p) p->updatedAt = g->updatedAt;
}

void StoreMarkDirty()
{
    StoreSyncActiveText();
    HistoryTouch();
    StoreSaveAsync();
}

// ------------------------------------------------------------------ 项目 / 页 查找
Project* FindProject(const std::wstring& id)
{
    for (Project& p : g_store.projects)
    {
        if (p.id == id) return &p;
    }
    return nullptr;
}

Project* ActiveProject()
{
    return FindProject(g_store.activeId);
}

DocPage* FindPage(Project* p, const std::wstring& id)
{
    if (!p) return nullptr;
    for (DocPage& g : p->pages)
    {
        if (g.id == id) return &g;
    }
    return nullptr;
}

DocPage* ActivePage()
{
    Project* p = ActiveProject();
    if (!p) return nullptr;
    DocPage* g = FindPage(p, g_store.activePageId);
    if (g) return g;
    return p->pages.empty() ? nullptr : &p->pages.front();
}

int PageIndexOf(const std::wstring& id)
{
    Project* p = ActiveProject();
    if (!p) return -1;
    for (size_t i = 0; i < p->pages.size(); ++i)
    {
        if (p->pages[i].id == id) return (int)i;
    }
    return -1;
}

std::wstring ActiveNameOr(const wchar_t* fallback)
{
    Project* p = ActiveProject();
    if (p && !p->name.empty()) return p->name;
    return fallback ? fallback : L"";
}

// 记住每个项目上次停在哪一页（只在内存里，不落盘）
static std::vector<std::pair<std::wstring, std::wstring>> g_lastPage;

static void RememberPage(const std::wstring& projectId, const std::wstring& pageId)
{
    for (auto& it : g_lastPage)
    {
        if (it.first == projectId) { it.second = pageId; return; }
    }
    g_lastPage.push_back(std::make_pair(projectId, pageId));
}

static std::wstring RecallPage(const std::wstring& projectId)
{
    for (auto& it : g_lastPage)
    {
        if (it.first == projectId) return it.second;
    }
    return std::wstring();
}

// 切到某个项目的某个页，文档跟着换
static void ActivatePage(const std::wstring& projectId, const std::wstring& pageId)
{
    Project* p = FindProject(projectId);
    if (!p || p->pages.empty()) return;

    DocPage* g = FindPage(p, pageId);
    if (!g) g = &p->pages.front();

    // 切走之前把当前页的最后状态记一条，免得同一分钟内的改动被节流吞掉
    HistoryFlush();

    g_store.activeId     = projectId;
    g_store.activePageId = g->id;
    RememberPage(projectId, g->id);

    DocSetText(g->text);
    g_search.matches.clear();
    g_search.index = -1;
    UiSearchRun();
}

void StoreSelect(const std::wstring& id)
{
    if (g_store.activeId == id) return;
    if (!FindProject(id)) return;

    StoreSyncActiveText();
    StoreSaveNow();

    std::wstring want = RecallPage(id);
    ActivatePage(id, want);
    StoreSaveAsync();
}

void StoreSelectPage(const std::wstring& id)
{
    Project* p = ActiveProject();
    if (!p || g_store.activePageId == id) return;
    if (!FindPage(p, id)) return;

    StoreSyncActiveText();
    StoreSaveNow();

    ActivatePage(p->id, id);
    StoreSaveAsync();
    RepaintNow();
}

void StoreAddProject()
{
    StoreSyncActiveText();
    StoreSaveNow();

    Project p;
    p.id        = NewId();
    p.name      = L"新项目 " + FormatInt((long long)g_store.projects.size() + 1);
    p.updatedAt = NowMs();
    AddDefaultPage(p, L"");
    g_store.projects.push_back(std::move(p));

    ActivatePage(g_store.projects.back().id, g_store.projects.back().pages.front().id);
    StoreSaveAsync();

    // 新建后直接改名（和网页版一致）
    g_nameEdit.text   = g_store.projects.back().name;
    g_nameEdit.caret  = (int)g_nameEdit.text.size();
    g_nameEdit.active = true;
    g_ui.focus        = kFocusName;
    RepaintNow();
}

void StoreDuplicateProject(const std::wstring& id)
{
    Project* src = FindProject(id);
    if (!src) return;

    StoreSyncActiveText();
    StoreSaveNow();

    Project p;
    p.id        = NewId();
    p.name      = src->name + L" 副本";
    p.updatedAt = NowMs();
    for (const DocPage& g : src->pages)
    {
        DocPage copy;
        copy.id        = NewId();
        copy.name      = g.name;
        copy.text      = g.text;
        copy.updatedAt = g.updatedAt;
        p.pages.push_back(std::move(copy));
    }
    if (p.pages.empty()) AddDefaultPage(p, L"");

    // 快捷方式和账号一起带过去，副本才是个能用的副本
    p.shortcuts = src->shortcuts;
    p.accounts  = src->accounts;

    g_store.projects.push_back(std::move(p));
    ActivatePage(g_store.projects.back().id, g_store.projects.back().pages.front().id);
    StoreSaveNow();
    UiSetToast(L"已复制项目");
    RepaintNow();
}

void StoreDeleteProject(const std::wstring& id)
{
    if (g_store.projects.size() <= 1)
    {
        UiSetToast(L"至少保留一个项目");
        return;
    }
    Project* p = FindProject(id);
    if (!p) return;

    int lines = 0;
    for (const DocPage& g : p->pages) lines += LineCountOf(g.text);

    std::wstring msg = L"删除项目「" + p->name + L"」？\n\n其中 " + FormatInt(lines) + L" 行内容、" +
                       FormatInt((long long)p->pages.size()) + L" 个页会一并删除，不可撤销。\n建议先导出备份。";
    if (MessageBoxW(g_hwnd, msg.c_str(), kAppName, MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) != IDYES)
    {
        return;
    }

    bool wasActive = (g_store.activeId == id);
    for (size_t i = 0; i < g_store.projects.size(); ++i)
    {
        if (g_store.projects[i].id == id)
        {
            g_store.projects.erase(g_store.projects.begin() + (ptrdiff_t)i);
            break;
        }
    }
    if (wasActive)
    {
        Project& first = g_store.projects.front();
        ActivatePage(first.id, first.pages.front().id);
    }
    StoreSaveNow();
    UiSetToast(L"已删除项目");
    RepaintNow();
}

void StoreRenameProject(const std::wstring& id, const std::wstring& name)
{
    Project* p = FindProject(id);
    if (!p) return;
    std::wstring trimmed = TrimStr(name);
    if (trimmed.empty())
    {
        UiSetToast(L"项目名不能为空");
        return;
    }
    if (trimmed == p->name) return;
    p->name      = trimmed;
    p->updatedAt = NowMs();
    StoreSaveAsync();
    RepaintNow();
}

// 左栏拖动排序：把第 from 个项目搬到「缝位」toGap。缝位 0 表示插到最前，
// n 表示插到最后；toGap 等于 from 或 from+1 时位置没变，直接返回
void StoreMoveProject(int from, int toGap)
{
    const int n = (int)g_store.projects.size();
    if (from < 0 || from >= n) return;
    if (toGap < 0) toGap = 0;
    if (toGap > n) toGap = n;
    if (toGap == from || toGap == from + 1) return;

    Project moved = std::move(g_store.projects[(size_t)from]);
    g_store.projects.erase(g_store.projects.begin() + (ptrdiff_t)from);

    int dst = (toGap > from) ? toGap - 1 : toGap;
    if (dst < 0) dst = 0;
    if (dst > (int)g_store.projects.size()) dst = (int)g_store.projects.size();
    g_store.projects.insert(g_store.projects.begin() + (ptrdiff_t)dst, std::move(moved));

    StoreSaveAsync();
    RepaintNow();
}

void StoreRenameActive(const std::wstring& name)
{
    Project* p = ActiveProject();
    if (!p) return;
    std::wstring trimmed = TrimStr(name);
    if (trimmed.empty() || trimmed == p->name)
    {
        g_nameEdit.text  = p->name;
        g_nameEdit.caret = (int)g_nameEdit.text.size();
        return;
    }
    p->name      = trimmed;
    p->updatedAt = NowMs();
    g_nameEdit.text  = p->name;
    g_nameEdit.caret = (int)g_nameEdit.text.size();
    StoreSaveAsync();
    RepaintNow();
}

// ------------------------------------------------------------------ 页操作
void StoreAddPage()
{
    Project* p = ActiveProject();
    if (!p) return;

    StoreSyncActiveText();
    StoreSaveNow();

    DocPage g;
    g.id        = NewId();
    g.name      = L"页 " + FormatInt((long long)p->pages.size() + 1);
    g.updatedAt = NowMs();
    p->pages.push_back(std::move(g));

    ActivatePage(p->id, p->pages.back().id);
    StoreSaveAsync();

    // 新建后直接改名，和新建项目一致
    g_pageEdit.text   = p->pages.back().name;
    g_pageEdit.caret  = (int)g_pageEdit.text.size();
    g_pageEdit.active = true;
    g_ui.focus        = kFocusPageName;
    RepaintNow();
}

void StoreDeletePage(const std::wstring& id)
{
    Project* p = ActiveProject();
    if (!p || !FindPage(p, id)) return;
    if (p->pages.size() <= 1)
    {
        UiSetToast(L"至少保留一个页");
        return;
    }

    DocPage* g = FindPage(p, id);
    int lines = LineCountOf(g->text);
    std::wstring msg = L"删除页「" + g->name + L"」？\n\n其中 " + FormatInt(lines) + L" 行内容会一并删除，不可撤销。";
    if (MessageBoxW(g_hwnd, msg.c_str(), kAppName, MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) != IDYES)
        return;

    int index = PageIndexOf(id);
    bool wasActive = (g_store.activePageId == g->id);

    for (size_t i = 0; i < p->pages.size(); ++i)
    {
        if (p->pages[i].id == id)
        {
            p->pages.erase(p->pages.begin() + (ptrdiff_t)i);
            break;
        }
    }

    if (wasActive)
    {
        int next = index;
        if (next >= (int)p->pages.size()) next = (int)p->pages.size() - 1;
        ActivatePage(p->id, p->pages[(size_t)next].id);
    }
    StoreSaveNow();
    UiSetToast(L"已删除页");
    RepaintNow();
}

void StoreRenamePage(const std::wstring& id, const std::wstring& name)
{
    Project* p = ActiveProject();
    DocPage* g = FindPage(p, id);
    if (!g) return;
    std::wstring trimmed = TrimStr(name);
    if (trimmed.empty())
    {
        UiSetToast(L"页名不能为空");
        g_pageEdit.text  = g->name;
        g_pageEdit.caret = (int)g_pageEdit.text.size();
        return;
    }
    if (trimmed != g->name)
    {
        g->name      = trimmed;
        g->updatedAt = NowMs();
        if (p) p->updatedAt = g->updatedAt;
        StoreSaveAsync();
    }
    g_pageEdit.text  = g->name;
    g_pageEdit.caret = (int)g_pageEdit.text.size();
    RepaintNow();
}

void StoreMovePage(const std::wstring& id, int dir)
{
    Project* p = ActiveProject();
    if (!p || dir == 0) return;
    int from = PageIndexOf(id);
    int to   = from + (dir > 0 ? 1 : -1);
    if (from < 0 || to < 0 || to >= (int)p->pages.size()) return;
    std::swap(p->pages[(size_t)from], p->pages[(size_t)to]);
    StoreSaveAsync();
    RepaintNow();
}

// ------------------------------------------------------------------ 导出
std::wstring ProjectToText(const Project& p)
{
    std::wstring out = p.name;
    out += L"\n";
    out += std::wstring(p.name.size(), L'=');
    out += L"\n";
    for (size_t i = 0; i < p.pages.size(); ++i)
    {
        const DocPage& g = p.pages[i];
        out += L"\n----- ";
        out += g.name;
        out += L" (";
        out += FormatInt(LineCountOf(g.text));
        out += L" 行) -----\n";
        out += g.text;
        out += L"\n";
    }
    return out;
}

std::wstring AllToText()
{
    std::wstring out;
    wchar_t stamp[64];
    GetStamp(stamp, 64);
    out += kAppName;
    out += L" 项目信息备份\n";
    out += stamp;
    out += L"\n数据目录：";
    out += StoreDir();
    out += L"\n\n";

    for (size_t i = 0; i < g_store.projects.size(); ++i)
    {
        const Project& p = g_store.projects[i];
        out += L"===== ";
        out += p.name;
        out += L" =====\n";
        for (const DocPage& g : p.pages)
        {
            out += L"\n----- ";
            out += g.name;
            out += L" (";
            out += FormatInt(LineCountOf(g.text));
            out += L" 行) -----\n";
            out += g.text;
            out += L"\n";
        }
        out += L"\n";
    }
    return out;
}

std::wstring SafeFileName(const std::wstring& s)
{
    std::wstring out;
    for (wchar_t c : s)
    {
        if (c == L'\\' || c == L'/' || c == L':' || c == L'*' || c == L'?' ||
            c == L'"' || c == L'<' || c == L'>' || c == L'|' || c < 0x20)
        {
            out.push_back(L'_');
        }
        else
        {
            out.push_back(c);
        }
    }
    out = TrimStr(out);
    if (out.empty()) out = kAppSlug;
    if (out.size() > 60) out.resize(60);
    return out;
}

bool ExportTextDialog(const std::wstring& suggest, const std::wstring& body)
{
    wchar_t file[MAX_PATH];
    lstrcpynW(file, suggest.c_str(), MAX_PATH);

    OPENFILENAMEW ofn;
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner   = g_hwnd;
    ofn.lpstrFilter = L"文本文件 (*.txt)\0*.txt\0所有文件 (*.*)\0*.*\0";
    ofn.lpstrFile   = file;
    ofn.nMaxFile    = MAX_PATH;
    ofn.lpstrDefExt = L"txt";
    ofn.Flags       = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;

    if (!GetSaveFileNameW(&ofn)) return false;
    if (!FileWriteText(file, body, true))
    {
        MessageBoxW(g_hwnd, L"写入失败，请换一个位置再试。", kAppName, MB_ICONERROR);
        return false;
    }
    return true;
}
