// FloatClock - 数据层
// 文件位置与 Electron 版完全一致：%APPDATA%\FloatClock\projects.json
// 格式同为 v2：{ version, activeProjectId, projects:[{id,name,text,updatedAt}] }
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

// ------------------------------------------------------------------ 文件
static void EnsureDir(const std::wstring& dir)
{
    if (!dir.empty()) SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
}

static std::wstring AppDataDir()
{
    wchar_t appdata[MAX_PATH] = { 0 };
    GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH);
    std::wstring dir = appdata;
    if (!dir.empty() && dir.back() != L'\\') dir += L'\\';
    dir += L"FloatClock";
    EnsureDir(dir);
    return dir;
}

static std::wstring StorePath()
{
    return AppDataDir() + L"\\projects.json";
}

static bool ReadUtf8(const std::wstring& path, std::wstring* out)
{
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;

    LARGE_INTEGER size;
    if (!GetFileSizeEx(h, &size) || size.QuadPart > 32 * 1024 * 1024)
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

static bool WriteUtf8(const std::wstring& path, const std::wstring& text, bool bom)
{
    std::string bytes = WideToUtf8(text);
    if (bom)
    {
        bytes.insert(0, 1, '\xEF');
        bytes.insert(1, 1, '\xBB');
        bytes.insert(2, 1, '\xBF');
    }

    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = bytes.empty() ? TRUE : WriteFile(h, bytes.data(), (DWORD)bytes.size(), &written, nullptr);
    CloseHandle(h);
    return ok != FALSE;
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

// v1 的一行一条数组 → v2 的整块文本，在类型跳变处补空行还原分段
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

static long long NowMs()
{
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    ULARGE_INTEGER u;
    u.LowPart  = ft.dwLowDateTime;
    u.HighPart = ft.dwHighDateTime;
    return (long long)(u.QuadPart / 10000ull) - 11644473600000ll;
}

// ------------------------------------------------------------------ 读写
void StoreLoad()
{
    g_store.version  = 2;
    g_store.projects.clear();
    g_store.activeId.clear();

    std::wstring raw;
    bool loaded = false;
    if (ReadUtf8(StorePath(), &raw))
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

                    const JsonValue* text = item->Get(L"text");
                    if (text && text->type == JsonValue::Str)
                    {
                        p.text = text->str;
                    }
                    else
                    {
                        // v1：items 数组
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
                            p.text = MigrateItems(list);
                        }
                    }

                    const JsonValue* upd = item->Get(L"updatedAt");
                    p.updatedAt = (upd && upd->type == JsonValue::Num) ? (long long)upd->num : NowMs();
                    g_store.projects.push_back(std::move(p));
                }
            }
            const JsonValue* active = root.Get(L"activeProjectId");
            if (active && active->type == JsonValue::Str) g_store.activeId = active->str;
            loaded = true;
        }
    }

    if (!loaded)
    {
        Project p;
        p.id        = NewId();
        p.name      = L"设备管理平台";
        p.text      = kSeedText;
        p.updatedAt = NowMs();
        g_store.projects.push_back(std::move(p));
    }

    if (g_store.projects.empty())
    {
        Project p;
        p.id        = NewId();
        p.name      = L"新项目 1";
        p.text      = L"";
        p.updatedAt = NowMs();
        g_store.projects.push_back(std::move(p));
    }

    bool found = false;
    for (const Project& p : g_store.projects)
    {
        if (p.id == g_store.activeId) { found = true; break; }
    }
    if (!found) g_store.activeId = g_store.projects.front().id;

    StoreSaveNow();
}

static std::wstring SerializeStore()
{
    std::wstring out;
    out += L"{\n";
    out += L"  \"version\": 2,\n";
    out += L"  \"activeProjectId\": \"" + JsonEscape(g_store.activeId) + L"\",\n";
    out += L"  \"projects\": [\n";
    for (size_t i = 0; i < g_store.projects.size(); ++i)
    {
        const Project& p = g_store.projects[i];
        out += L"    {\n";
        out += L"      \"id\": \"" + JsonEscape(p.id) + L"\",\n";
        out += L"      \"name\": \"" + JsonEscape(p.name) + L"\",\n";
        out += L"      \"text\": \"" + JsonEscape(p.text) + L"\",\n";
        out += L"      \"updatedAt\": " + FormatInt(p.updatedAt) + L"\n";
        out += L"    }";
        if (i + 1 < g_store.projects.size()) out += L',';
        out += L"\n";
    }
    out += L"  ]\n";
    out += L"}\n";
    return out;
}

void StoreSaveNow()
{
    WriteUtf8(StorePath(), SerializeStore(), false);
}

void StoreSaveAsync()
{
    if (!g_hwnd) { StoreSaveNow(); return; }
    // 复用 id=2 的定时器做 300ms 防抖
    SetTimer(g_hwnd, 2, 300, nullptr);
}

// ------------------------------------------------------------------ 项目操作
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

std::wstring ActiveNameOr(const wchar_t* fallback)
{
    Project* p = ActiveProject();
    if (p && !p->name.empty()) return p->name;
    return fallback ? fallback : L"";
}

void StoreSelect(const std::wstring& id)
{
    if (g_store.activeId == id) return;
    if (!FindProject(id)) return;
    StoreSaveNow();
    g_store.activeId = id;
    DocSetText(ActiveProject() ? ActiveProject()->text : L"");
    g_search.matches.clear();
    g_search.index = -1;
    UiSearchRun();
    StoreSaveAsync();
}

void StoreAddProject()
{
    StoreSaveNow();
    Project p;
    p.id        = NewId();
    p.name      = L"新项目 " + FormatInt((long long)g_store.projects.size() + 1);
    p.text      = L"";
    p.updatedAt = NowMs();
    g_store.projects.push_back(std::move(p));
    g_store.activeId = g_store.projects.back().id;

    DocSetText(L"");
    g_search.matches.clear();
    g_search.index = -1;
    UiSearchRun();
    StoreSaveAsync();

    // 新建后直接改名（和网页版一致）
    g_nameEdit.text   = g_store.projects.back().name;
    g_nameEdit.caret  = (int)g_nameEdit.text.size();
    g_nameEdit.active = true;
    g_ui.focus        = kFocusName;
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

    std::wstring msg = L"删除项目「" + p->name + L"」？\n\n其中 " +
                       FormatInt(LineCountOf(p->text)) +
                       L" 行内容会一并删除，不可撤销。建议先导出备份。";
    if (MessageBoxW(g_hwnd, msg.c_str(), L"FloatClock", MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) != IDYES)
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
        g_store.activeId = g_store.projects.front().id;
        DocSetText(ActiveProject() ? ActiveProject()->text : L"");
        UiSearchRun();
    }
    StoreSaveNow();
    UiSetToast(L"已删除项目");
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
    p->name = trimmed;
    g_nameEdit.text  = p->name;
    g_nameEdit.caret = (int)g_nameEdit.text.size();
    StoreSaveAsync();
    RepaintNow();
}

// ------------------------------------------------------------------ 导出
std::wstring ProjectToText(const Project& p)
{
    std::wstring out = p.name;
    out += L"\n";
    out += std::wstring(p.name.size(), L'=');
    out += L"\n\n";
    out += p.text;
    out += L"\n";
    return out;
}

std::wstring AllToText()
{
    std::wstring out;
    wchar_t stamp[64];
    GetStamp(stamp, 64);
    out += L"FloatClock 项目信息备份\n";
    out += stamp;
    out += L"\n\n";

    for (size_t i = 0; i < g_store.projects.size(); ++i)
    {
        const Project& p = g_store.projects[i];
        out += L"----- ";
        out += p.name;
        out += L" (";
        out += FormatInt(LineCountOf(p.text));
        out += L" 行) -----\n";
        out += p.text;
        out += L"\n\n";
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
    if (out.empty()) out = L"floatclock";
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
    if (!WriteUtf8(file, body, true))
    {
        MessageBoxW(g_hwnd, L"写入失败，请换一个位置再试。", L"FloatClock", MB_ICONERROR);
        return false;
    }
    return true;
}
