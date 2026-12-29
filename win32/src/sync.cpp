// 阿三信息（AsanInfo）- 手机同步（局域网 + 二维码配对）
// ------------------------------------------------------------------
// 设计要点：
//   1) PC 只做「服务端 + 二维码」，手机扫一下就拿到地址和一次性配对码；
//   2) 数据交换是全量的，但用户按「条」决定要不要合并，不整包覆盖；
//   3) 任何一次写入磁盘前先备份，备份保留最近 30 份；
//   4) 服务端线程绝不碰 g_store，只读写 projects.json，改完后 PostMessage 让
//      界面自己重新加载 —— 面板是单线程的，跨线程碰状态最容易出怪问题。
//
// 协议（全部 UTF-8 JSON，HTTP/1.1，Connection: close）
//   GET  /ping?t=<token>                 -> {ok, app, ver, device, time}
//   GET  /pull?t=<token>                 -> {ok, device, time, store}
//   POST /diff?t=<token>  {store}        -> {ok, items:[{k,kind,label,state,pc,phone}]}
//   POST /apply?t=<token> {store,choices}-> {ok, store, applied}
#include <winsock2.h>
#include <ws2tcpip.h>
#include "common.h"
#include <map>
#include <algorithm>

// ------------------------------------------------------------------ 常量
#define WM_ASANINFO_SYNC_APPLIED (WM_APP + 30)

static const wchar_t* kSyncVer  = L"3.3.0";
static const unsigned short kSyncPortFirst = 18523;
static const unsigned short kSyncPortLast  = 18532;

// ------------------------------------------------------------------ 状态
static CRITICAL_SECTION g_syncCs;
static bool             g_syncCsReady = false;
static volatile bool    g_syncOn      = false;
static SOCKET           g_syncListen  = INVALID_SOCKET;
static HANDLE           g_syncThread  = nullptr;
static HWND             g_syncWnd     = nullptr;
static unsigned short   g_syncPort    = 0;
static char             g_syncToken[16] = {0};
static char             g_syncUrl[112] = {0};
static std::vector<uint8_t> g_syncQr;
static int              g_syncQrSize  = 0;
static std::wstring     g_syncStatus  = L"等待手机扫描…";

static void SyncLock()
{
    if (g_syncCsReady) EnterCriticalSection(&g_syncCs);
}
static void SyncUnlock()
{
    if (g_syncCsReady) LeaveCriticalSection(&g_syncCs);
}

static void SetStatus(const std::wstring& s)
{
    SyncLock();
    g_syncStatus = s;
    SyncUnlock();
    if (g_syncWnd) InvalidateRect(g_syncWnd, nullptr, FALSE);
}

const wchar_t* SyncStatusLine()
{
    return g_syncStatus.c_str();
}

// ------------------------------------------------------------------ JSON 输出
static void SerialJson(const JsonValue& v, std::wstring& out)
{
    switch (v.type)
    {
    case JsonValue::Null:
        out += L"null";
        break;
    case JsonValue::Bool:
        out += v.b ? L"true" : L"false";
        break;
    case JsonValue::Num:
    {
        wchar_t buf[40];
        double d = v.num;
        if (d == (double)(long long)d)
            _snwprintf(buf, 40, L"%lld", (long long)d);
        else
            _snwprintf(buf, 40, L"%.6g", d);
        buf[39] = 0;
        out += buf;
        break;
    }
    case JsonValue::Str:
        out += L"\"" + JsonEscape(v.str) + L"\"";
        break;
    case JsonValue::Arr:
    {
        out += L"[";
        for (size_t i = 0; i < v.arr.size(); ++i)
        {
            if (i) out += L",";
            SerialJson(v.arr[i], out);
        }
        out += L"]";
        break;
    }
    case JsonValue::Obj:
    {
        out += L"{";
        for (size_t i = 0; i < v.obj.size(); ++i)
        {
            if (i) out += L",";
            out += L"\"" + JsonEscape(v.obj[i].first) + L"\":";
            SerialJson(v.obj[i].second, out);
        }
        out += L"}";
        break;
    }
    }
}

static std::wstring JStr(const JsonValue& o, const wchar_t* key)
{
    const JsonValue* v = o.Get(key);
    if (!v) return std::wstring();
    if (v->type == JsonValue::Str) return v->str;
    if (v->type == JsonValue::Num)
    {
        wchar_t buf[40];
        _snwprintf(buf, 40, L"%lld", (long long)v->num);
        buf[39] = 0;
        return buf;
    }
    return std::wstring();
}

static long long JNum(const JsonValue& o, const wchar_t* key)
{
    const JsonValue* v = o.Get(key);
    if (!v) return 0;
    if (v->type == JsonValue::Num) return (long long)v->num;
    if (v->type == JsonValue::Bool) return v->b ? 1 : 0;
    return 0;
}

static bool JBool(const JsonValue& o, const wchar_t* key)
{
    const JsonValue* v = o.Get(key);
    if (!v) return false;
    return v->type == JsonValue::Bool ? v->b : (long long)v->num != 0;
}

static void JSetStr(JsonValue& o, const wchar_t* key, const std::wstring& val)
{
    for (size_t i = 0; i < o.obj.size(); ++i)
    {
        if (o.obj[i].first == key)
        {
            o.obj[i].second.type = JsonValue::Str;
            o.obj[i].second.str = val;
            return;
        }
    }
    JsonValue s;
    s.type = JsonValue::Str;
    s.str = val;
    o.obj.push_back(std::make_pair(std::wstring(key), s));
}

static void JSetNum(JsonValue& o, const wchar_t* key, double val);

static void JSetNumError(JsonValue& o, const wchar_t* key, long long val)
{
    for (size_t i = 0; i < o.obj.size(); ++i)
    {
        if (o.obj[i].first == key)
        {
            o.obj[i].second.type = JsonValue::Num;
            o.obj[i].second.num = (double)val;
            return;
        }
    }
    JsonValue n;
    n.type = JsonValue::Num;
    n.num = (double)val;
    o.obj.push_back(std::make_pair(std::wstring(key), n));
}

static void JSetNum(JsonValue& o, const wchar_t* key, double val)
{
    JSetNumError(o, key, (long long)val);
}

// 数组节点：不存在就建一个空数组
static JsonValue& JArr(JsonValue& o, const wchar_t* key)
{
    for (size_t i = 0; i < o.obj.size(); ++i)
    {
        if (o.obj[i].first == key)
        {
            if (o.obj[i].second.type != JsonValue::Arr)
            {
                o.obj[i].second = JsonValue();
                o.obj[i].second.type = JsonValue::Arr;
            }
            return o.obj[i].second;
        }
    }
    JsonValue a;
    a.type = JsonValue::Arr;
    o.obj.push_back(std::make_pair(std::wstring(key), a));
    return o.obj.back().second;
}

static long long NowMs2()
{
    return (long long)GetTickCount64();
}

// ------------------------------------------------------------------ 数据文件
static std::wstring BackupDir()
{
    return StoreDir() + L"\\backup";
}

static bool EnsureDirW(const std::wstring& dir)
{
    if (dir.empty()) return true;
    if (GetFileAttributesW(dir.c_str()) != INVALID_FILE_ATTRIBUTES) return true;
    // 逐级建，省得 PathIsDirectory 之类的依赖
    std::wstring cur;
    for (size_t i = 0; i < dir.size(); ++i)
    {
        cur += dir[i];
        if (dir[i] == L'\\' || dir[i] == L'/')
        {
            if (cur.size() > 1) CreateDirectoryW(cur.c_str(), nullptr);
        }
    }
    CreateDirectoryW(dir.c_str(), nullptr);
    return GetFileAttributesW(dir.c_str()) != INVALID_FILE_ATTRIBUTES;
}

// 每轮同步前都留一份，出问题能整文件退回
static void BackupStoreOnce()
{
    std::wstring src = StorePathOf();
    std::wstring dir = BackupDir();
    if (!EnsureDirW(dir)) return;

    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t name[96];
    _snwprintf(name, 96, L"\\projects-%04d%02d%02d-%02d%02d%02d-%03d.json",
               st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond,
               (int)(st.wMilliseconds));
    name[95] = 0;
    std::wstring dst = dir + name;
    CopyFileW(src.c_str(), dst.c_str(), FALSE);

    // 只留最近 30 份
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\projects-*.json").c_str(), &fd);
    if (!h) return;
    std::vector<std::wstring> names;
    do
    {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
            names.push_back(fd.cFileName);
    } while (FindNextFileW(h, &fd));
    FindClose(h);

    if (names.size() > 30)
    {
        // 文件名里带时间戳，字典序就是时间序
        std::sort(names.begin(), names.end());
        size_t drop = names.size() - 30;
        for (size_t i = 0; i < drop; ++i)
            DeleteFileW((dir + L"\\" + names[i]).c_str());
    }
}

static bool ReadStoreJson(std::wstring* out)
{
    std::wstring txt;
    if (!FileReadText(StorePathOf(), &txt) || txt.empty()) return false;
    *out = txt;
    return true;
}

// ------------------------------------------------------------------ 差异模型
enum SyncState { kSyncSame = 0, kSyncOnlyPc = 1, kSyncOnlyPhone = 2, kSyncConflict = 3 };

struct SyncItem {
    std::wstring key;
    std::wstring kind;      // proj / page / short / acc / common
    std::wstring label;     // 给人看的：项目 / 页
    std::wstring pid;       // 所属项目 id
    std::wstring pname;     // 所属项目名（手机独有项目要用）
    JsonValue    pc;
    JsonValue    phone;
    bool         hasPc    = false;
    bool         hasPhone = false;
    SyncState    state    = kSyncSame;
};

static bool SamePayload(const std::wstring& kind, const JsonValue& a, const JsonValue& b)
{
    if (kind == L"page")
    {
        return JStr(a, L"name") == JStr(b, L"name") && JStr(a, L"text") == JStr(b, L"text");
    }
    if (kind == L"proj")
    {
        return JStr(a, L"name") == JStr(b, L"name");
    }
    if (kind == L"short" || kind == L"common")
    {
        return JStr(a, L"name") == JStr(b, L"name") &&
               JStr(a, L"target") == JStr(b, L"target") &&
               JNum(a, L"kind") == JNum(b, L"kind");
    }
    if (kind == L"acc")
    {
        return JStr(a, L"account") == JStr(b, L"account") &&
               JStr(a, L"password") == JStr(b, L"password") &&
               JStr(a, L"note") == JStr(b, L"note") &&
               JBool(a, L"sell") == JBool(b, L"sell");
    }
    return false;
}

static void PushItem(std::vector<SyncItem>& out, const std::wstring& key,
                     const std::wstring& kind, const std::wstring& label,
                     const std::wstring& pid, const std::wstring& pname,
                     const JsonValue* pc, const JsonValue* ph)
{
    SyncItem it;
    it.key   = key;
    it.kind  = kind;
    it.label = label;
    it.pid   = pid;
    it.pname = pname;
    it.hasPc    = pc != nullptr;
    it.hasPhone = ph != nullptr;
    if (pc) it.pc = *pc;
    if (ph) it.phone = *ph;
    if (pc && ph)      it.state = SamePayload(kind, *pc, *ph) ? kSyncSame : kSyncConflict;
    else if (pc)       it.state = kSyncOnlyPc;
    else if (ph)       it.state = kSyncOnlyPhone;
    else               it.state = kSyncSame;
    if (it.state == kSyncSame && (!pc || !ph)) return;   // 两边都没有，不留空条目
    out.push_back(it);
}

static const JsonValue* FindProjById(const JsonValue& root, const std::wstring& pid)
{
    const JsonValue* arr = root.Get(L"projects");
    if (!arr || arr->type != JsonValue::Arr) return nullptr;
    for (size_t i = 0; i < arr->arr.size(); ++i)
    {
        if (JStr(arr->arr[i], L"id") == pid) return &arr->arr[i];
    }
    return nullptr;
}

static const JsonValue* FindInArrById(const JsonValue* arr, const std::wstring& id)
{
    if (!arr || arr->type != JsonValue::Arr) return nullptr;
    for (size_t i = 0; i < arr->arr.size(); ++i)
    {
        if (JStr(arr->arr[i], L"id") == id) return &arr->arr[i];
    }
    return nullptr;
}

static const JsonValue* FindInArrByName(const JsonValue* arr, const std::wstring& name)
{
    if (!arr || arr->type != JsonValue::Arr) return nullptr;
    for (size_t i = 0; i < arr->arr.size(); ++i)
    {
        if (JStr(arr->arr[i], L"name") == name) return &arr->arr[i];
    }
    return nullptr;
}

static void CollectItems(const JsonValue& pc, const JsonValue& ph, std::vector<SyncItem>& out)
{
    const JsonValue* pcProjects = pc.Get(L"projects");
    const JsonValue* phProjects = ph.Get(L"projects");

    if (pcProjects && pcProjects->type == JsonValue::Arr)
    {
        for (size_t i = 0; i < pcProjects->arr.size(); ++i)
        {
            const JsonValue& pp = pcProjects->arr[i];
            std::wstring pid   = JStr(pp, L"id");
            std::wstring pname = JStr(pp, L"name");
            if (pid.empty()) continue;
            const JsonValue* qp = FindProjById(ph, pid);
            PushItem(out, L"proj:" + pid, L"proj", pname, pid, pname,
                     &pp, qp);

            // 页
            const JsonValue* pcPages = pp.Get(L"pages");
            const JsonValue* phPages = qp ? qp->Get(L"pages") : nullptr;
            if (pcPages && pcPages->type == JsonValue::Arr)
            {
                for (size_t k = 0; k < pcPages->arr.size(); ++k)
                {
                    const JsonValue& pg = pcPages->arr[k];
                    std::wstring gid = JStr(pg, L"id");
                    if (gid.empty()) continue;
                    const JsonValue* qg = FindInArrById(phPages, gid);
                    PushItem(out, L"page:" + pid + L":" + gid, L"page",
                             pname + L" / " + JStr(pg, L"name"), pid, pname, &pg, qg);
                }
            }
            if (phPages && phPages->type == JsonValue::Arr)
            {
                for (size_t k = 0; k < phPages->arr.size(); ++k)
                {
                    const JsonValue& pg = phPages->arr[k];
                    std::wstring gid = JStr(pg, L"id");
                    if (gid.empty()) continue;
                    if (FindInArrById(pcPages, gid)) continue;   // 已经在上面比过了
                    PushItem(out, L"page:" + pid + L":" + gid, L"page",
                             pname + L" / " + JStr(pg, L"name"), pid, pname, nullptr, &pg);
                }
            }

            // 快捷方式（没 id，只能按名字认）
            const JsonValue* pcSc = pp.Get(L"shortcuts");
            const JsonValue* phSc = qp ? qp->Get(L"shortcuts") : nullptr;
            if (pcSc && pcSc->type == JsonValue::Arr)
            {
                for (size_t k = 0; k < pcSc->arr.size(); ++k)
                {
                    const JsonValue& sc = pcSc->arr[k];
                    std::wstring nm = JStr(sc, L"name");
                    PushItem(out, L"short:" + pid + L":" + nm, L"short",
                             pname + L" / 快捷 " + nm, pid, pname, &sc, FindInArrByName(phSc, nm));
                }
            }
            if (phSc && phSc->type == JsonValue::Arr)
            {
                for (size_t k = 0; k < phSc->arr.size(); ++k)
                {
                    const JsonValue& sc = phSc->arr[k];
                    std::wstring nm = JStr(sc, L"name");
                    if (FindInArrByName(pcSc, nm)) continue;
                    PushItem(out, L"short:" + pid + L":" + nm, L"short",
                             pname + L" / 快捷 " + nm, pid, pname, nullptr, &sc);
                }
            }

            // 账号
            const JsonValue* pcAcc = pp.Get(L"accounts");
            const JsonValue* phAcc = qp ? qp->Get(L"accounts") : nullptr;
            if (pcAcc && pcAcc->type == JsonValue::Arr)
            {
                for (size_t k = 0; k < pcAcc->arr.size(); ++k)
                {
                    const JsonValue& ac = pcAcc->arr[k];
                    std::wstring aid = JStr(ac, L"id");
                    if (aid.empty()) continue;
                    PushItem(out, L"acc:" + pid + L":" + aid, L"acc",
                             pname + L" / 账号 " + JStr(ac, L"account"), pid, pname,
                             &ac, FindInArrById(phAcc, aid));
                }
            }
            if (phAcc && phAcc->type == JsonValue::Arr)
            {
                for (size_t k = 0; k < phAcc->arr.size(); ++k)
                {
                    const JsonValue& ac = phAcc->arr[k];
                    std::wstring aid = JStr(ac, L"id");
                    if (aid.empty()) continue;
                    if (FindInArrById(pcAcc, aid)) continue;
                    PushItem(out, L"acc:" + pid + L":" + aid, L"acc",
                             pname + L" / 账号 " + JStr(ac, L"account"), pid, pname,
                             nullptr, &ac);
                }
            }
        }
    }

    // 只在手机上出现的项目：整棵子树作为一个条目，避免「导了页没导项目」
    if (phProjects && phProjects->type == JsonValue::Arr)
    {
        for (size_t i = 0; i < phProjects->arr.size(); ++i)
        {
            const JsonValue& qp = phProjects->arr[i];
            std::wstring pid = JStr(qp, L"id");
            if (pid.empty()) continue;
            if (FindProjById(pc, pid)) continue;
            std::wstring pname = JStr(qp, L"name");
            PushItem(out, L"proj:" + pid, L"proj", pname, pid, pname, nullptr, &qp);
        }
    }

    // 常用快捷方式库
    const JsonValue* pcCm = pc.Get(L"common");
    const JsonValue* phCm = ph.Get(L"common");
    if (pcCm && pcCm->type == JsonValue::Arr)
    {
        for (size_t k = 0; k < pcCm->arr.size(); ++k)
        {
            const JsonValue& sc = pcCm->arr[k];
            std::wstring nm = JStr(sc, L"name");
            PushItem(out, L"common:" + nm, L"common", L"常用 / " + nm, L"", L"",
                     &sc, FindInArrByName(phCm, nm));
        }
    }
    if (phCm && phCm->type == JsonValue::Arr)
    {
        for (size_t k = 0; k < phCm->arr.size(); ++k)
        {
            const JsonValue& sc = phCm->arr[k];
            std::wstring nm = JStr(sc, L"name");
            if (FindInArrByName(pcCm, nm)) continue;
            PushItem(out, L"common:" + nm, L"common", L"常用 / " + nm, L"", L"",
                     nullptr, &sc);
        }
    }
}

static const wchar_t* StateName(SyncState s)
{
    switch (s)
    {
    case kSyncOnlyPc:    return L"onlyPc";
    case kSyncOnlyPhone: return L"onlyPhone";
    case kSyncConflict:  return L"conflict";
    default:             return L"same";
    }
}

// ------------------------------------------------------------------ 合并
static std::wstring NewIdStamp()
{
    static int seq = 0;
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t buf[64];
    _snwprintf(buf, 64, L"%04d%02d%02d%02d%02d%02d-%d",
               st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, ++seq);
    buf[63] = 0;
    return buf;
}

static JsonValue* MutableProject(JsonValue& root, const std::wstring& pid)
{
    JsonValue& arr = JArr(root, L"projects");
    for (size_t i = 0; i < arr.arr.size(); ++i)
    {
        if (JStr(arr.arr[i], L"id") == pid) return &arr.arr[i];
    }
    return nullptr;
}

// 手机独有的项目：整棵搬过来
static void AppendWholeProject(JsonValue& root, const JsonValue& phProj,
                               const std::wstring& pid, const std::wstring& name,
                               const std::wstring& idSuffix)
{
    JsonValue copy = phProj;
    JSetStr(copy, L"id", pid + idSuffix);
    JSetStr(copy, L"name", name);
    JSetNum(copy, L"updatedAt", (double)NowMs2());
    JArr(root, L"projects").arr.push_back(copy);
}

// 同名副本会越堆越多，追加一个序号，别让两页都叫「xx（手机副本）」
static std::wstring UniqueCopyName(const std::wstring& base, JsonValue& arr, const wchar_t* field)
{
    std::wstring cand = base + L"（手机副本）";
    int n = 1;
    while (true)
    {
        bool clash = false;
        for (size_t i = 0; i < arr.arr.size(); ++i)
        {
            if (JStr(arr.arr[i], field) == cand) { clash = true; break; }
        }
        if (!clash) return cand;
        ++n;
        cand = base + L"（手机副本 " + std::to_wstring(n) + L"）";
    }
}

static void ApplyChoice(JsonValue& root, const JsonValue& phoneRoot,
                        const SyncItem& it, const std::wstring& take)
{
    if (take == L"skip") return;

    if (it.kind == L"proj")
    {
        JsonValue& projs = JArr(root, L"projects");
        JsonValue* pc = MutableProject(root, it.pid);
        if (!pc)
        {
            if (!it.hasPhone) return;
            if (take == L"copy")
                AppendWholeProject(root, it.phone, it.pid, UniqueCopyName(it.pname, projs, L"name"), L"-c");
            else
                AppendWholeProject(root, it.phone, it.pid, JStr(it.phone, L"name"), L"");
            return;
        }
        if (take == L"phone")
        {
            JSetStr(*pc, L"name", JStr(it.phone, L"name"));
            JSetNum(*pc, L"updatedAt", (double)NowMs2());
        }
        else if (take == L"copy" && it.hasPhone)
        {
            AppendWholeProject(root, it.phone, it.pid, UniqueCopyName(JStr(it.phone, L"name"), projs, L"name"),
                               L"-c" + NewIdStamp());
        }
        return;
    }

    if (it.kind == L"common")
    {
        JsonValue& arr = JArr(root, L"common");
        JsonValue item = it.hasPhone ? it.phone : it.pc;
        if (take == L"phone" && it.hasPhone)
        {
            for (size_t i = 0; i < arr.arr.size(); ++i)
            {
                if (JStr(arr.arr[i], L"name") == JStr(it.phone, L"name"))
                {
                    arr.arr[i] = it.phone;
                    return;
                }
            }
            arr.arr.push_back(it.phone);
        }
        else if (take == L"copy" && it.hasPhone)
        {
            JSetStr(item, L"name", JStr(it.phone, L"name") + L"（手机副本）");
            arr.arr.push_back(item);
        }
        return;
    }

    // 其余三类都挂在项目下
    JsonValue* pc = MutableProject(root, it.pid);
    if (!pc)
    {
        if (!it.hasPhone) return;
        // 项目都还没有：建一个同名容器，把内容放进去
        JsonValue empty;
        empty.type = JsonValue::Obj;
        AppendWholeProject(root, empty, it.pid, it.pname, L"");
        pc = MutableProject(root, it.pid);
        if (!pc) return;
    }

    if (it.kind == L"page")
    {
        JsonValue& pages = JArr(*pc, L"pages");
        std::wstring gid = it.hasPc ? JStr(it.pc, L"id")
                        : it.hasPhone ? JStr(it.phone, L"id")
                        : std::wstring();
        if (take == L"phone" && it.hasPhone)
        {
            for (size_t i = 0; i < pages.arr.size(); ++i)
            {
                if (JStr(pages.arr[i], L"id") == gid)
                {
                    pages.arr[i] = it.phone;
                    JSetNum(*pc, L"updatedAt", (double)NowMs2());
                    return;
                }
            }
            pages.arr.push_back(it.phone);
        }
        else if (take == L"copy" && it.hasPhone)
        {
            JsonValue cp = it.phone;
            JSetStr(cp, L"id", gid + L"-c" + NewIdStamp());
            JSetStr(cp, L"name", UniqueCopyName(JStr(it.phone, L"name"), pages, L"name"));
            JSetNum(cp, L"updatedAt", (double)NowMs2());
            pages.arr.push_back(cp);
        }
        JSetNum(*pc, L"updatedAt", (double)NowMs2());
        return;
    }

    if (it.kind == L"short")
    {
        JsonValue& arr = JArr(*pc, L"shortcuts");
        if (take == L"phone" && it.hasPhone)
        {
            for (size_t i = 0; i < arr.arr.size(); ++i)
            {
                if (JStr(arr.arr[i], L"name") == JStr(it.phone, L"name"))
                {
                    arr.arr[i] = it.phone;
                    return;
                }
            }
            arr.arr.push_back(it.phone);
        }
        else if (take == L"copy" && it.hasPhone)
        {
            JsonValue cp = it.phone;
            JSetStr(cp, L"name", JStr(it.phone, L"name") + L"（手机副本）");
            arr.arr.push_back(cp);
        }
        return;
    }

    if (it.kind == L"acc")
    {
        JsonValue& arr = JArr(*pc, L"accounts");
        std::wstring aid = it.hasPc ? JStr(it.pc, L"id") : JStr(it.phone, L"id");
        if (take == L"phone" && it.hasPhone)
        {
            for (size_t i = 0; i < arr.arr.size(); ++i)
            {
                if (JStr(arr.arr[i], L"id") == aid)
                {
                    arr.arr[i] = it.phone;
                    return;
                }
            }
            arr.arr.push_back(it.phone);
        }
        else if (take == L"copy" && it.hasPhone)
        {
            JsonValue cp = it.phone;
            JSetStr(cp, L"id", aid + L"-c" + NewIdStamp());
            JSetStr(cp, L"note", JStr(it.phone, L"note") + L"（手机副本）");
            JSetNum(cp, L"updatedAt", (double)NowMs2());
            arr.arr.push_back(cp);
        }
        return;
    }
}

// 没给选择的条目走默认：只有手机有的直接并进来，冲突的留两份
static std::wstring DefaultTake(const SyncItem& it)
{
    if (it.state == kSyncOnlyPhone) return L"phone";
    if (it.state == kSyncConflict)  return L"copy";
    return L"skip";
}

// ------------------------------------------------------------------ HTTP
static std::string HostName()
{
    char buf[128] = {0};
    if (gethostname(buf, sizeof(buf) - 1) != 0) return "PC";
    return buf;
}

static std::string LanIp()
{
    SOCKET s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s == INVALID_SOCKET) return "127.0.0.1";
    sockaddr_in dst = {};
    dst.sin_family = AF_INET;
    dst.sin_port   = htons(53);
    inet_pton(AF_INET, "223.5.5.5", &dst.sin_addr);
    std::string ip = "127.0.0.1";
    if (connect(s, (sockaddr*)&dst, sizeof(dst)) == 0)
    {
        sockaddr_in src = {};
        int len = sizeof(src);
        if (getsockname(s, (sockaddr*)&src, &len) == 0)
        {
            char buf[32] = {0};
            inet_ntop(AF_INET, &src.sin_addr, buf, sizeof(buf) - 1);
            ip = buf;
        }
    }
    closesocket(s);
    return ip;
}

static bool SendAll(SOCKET s, const char* data, size_t len)
{
    size_t off = 0;
    while (off < len)
    {
        int n = send(s, data + off, (int)(len - off), 0);
        if (n <= 0) return false;
        off += (size_t)n;
    }
    return true;
}

static void SendJson(SOCKET s, int code, const std::wstring& json)
{
    std::string body = WideToUtf8(json);
    char head[256];
    const char* codeTxt = code == 200 ? "OK" : (code == 400 ? "Bad Request" : "Forbidden");
    int n = _snprintf(head, sizeof(head) - 1,
                      "HTTP/1.1 %d %s\r\nContent-Type: application/json; charset=utf-8\r\n"
                      "Content-Length: %d\r\nConnection: close\r\nCache-Control: no-store\r\n\r\n",
                      code, codeTxt, (int)body.size());
    head[sizeof(head) - 1] = 0;
    SendAll(s, head, (size_t)n);
    SendAll(s, body.c_str(), body.size());
}

static std::vector<std::pair<std::wstring, std::wstring>> ParseQuery(const std::wstring& q)
{
    std::vector<std::pair<std::wstring, std::wstring>> out;
    size_t i = 0;
    while (i < q.size())
    {
        size_t amp = q.find(L'&', i);
        if (amp == std::wstring::npos) amp = q.size();
        std::wstring kv = q.substr(i, amp - i);
        size_t eq = kv.find(L'=');
        if (eq != std::wstring::npos)
            out.push_back(std::make_pair(kv.substr(0, eq), kv.substr(eq + 1)));
        i = amp + 1;
    }
    return out;
}

static std::wstring QParam(const std::vector<std::pair<std::wstring, std::wstring>>& q,
                           const wchar_t* key)
{
    for (size_t i = 0; i < q.size(); ++i)
        if (q[i].first == key) return q[i].second;
    return std::wstring();
}

static std::wstring BuildStatusJson()
{
    std::wstring s = L"{\"ok\":true,\"app\":\"AsanInfo\",\"ver\":\"";
    s += kSyncVer;
    s += L"\",\"device\":\"";
    s += JsonEscape(Utf8ToWide(HostName()));
    s += L"\",\"time\":";
    wchar_t buf[32];
    _snwprintf(buf, 32, L"%lld", NowMs2());
    buf[31] = 0;
    s += buf;
    s += L"}";
    return s;
}

static bool CheckToken(const std::wstring& token)
{
    std::wstring want = Utf8ToWide(g_syncToken);
    return !want.empty() && token == want;
}

static void HandleClient(SOCKET c)
{
    // 请求行 + 头
    std::string req;
    char buf[4096];
    size_t headerEnd = std::string::npos;
    while (true)
    {
        int n = recv(c, buf, sizeof(buf), 0);
        if (n <= 0) return;
        req.append(buf, (size_t)n);
        headerEnd = req.find("\r\n\r\n");
        if (headerEnd != std::string::npos) break;
        if (req.size() > 64 * 1024) return;
    }

    std::string head = req.substr(0, headerEnd);
    size_t lineEnd = head.find("\r\n");
    if (lineEnd == std::string::npos) return;
    std::string line = head.substr(0, lineEnd);

    std::string method, path;
    {
        size_t sp1 = line.find(' ');
        if (sp1 == std::string::npos) return;
        method = line.substr(0, sp1);
        size_t sp2 = line.find(' ', sp1 + 1);
        if (sp2 == std::string::npos) sp2 = line.size();
        path = line.substr(sp1 + 1, sp2 - sp1 - 1);
    }

    // Content-Length
    size_t bodyLen = 0;
    {
        std::string lower = head;
        for (size_t i = 0; i < lower.size(); ++i)
            if (lower[i] >= 'A' && lower[i] <= 'Z') lower[i] = (char)(lower[i] - 'A' + 'a');
        size_t p = lower.find("content-length:");
        if (p != std::string::npos)
        {
            p += 15;
            while (p < lower.size() && (lower[p] == ' ' || lower[p] == '\t')) ++p;
            bodyLen = (size_t)atoi(lower.c_str() + p);
        }
    }
    std::string body;
    if (bodyLen > 0)
    {
        size_t have = req.size() - (headerEnd + 4);
        body = req.substr(headerEnd + 4);
        while (body.size() < bodyLen)
        {
            int n = recv(c, buf, sizeof(buf), 0);
            if (n <= 0) break;
            body.append(buf, (size_t)n);
        }
        (void)have;
    }

    std::wstring wpath = Utf8ToWide(path);
    std::wstring query;
    size_t qm = wpath.find(L'?');
    if (qm != std::wstring::npos)
    {
        query = wpath.substr(qm + 1);
        wpath = wpath.substr(0, qm);
    }
    std::wstring token = QParam(ParseQuery(query), L"t");

    if (!CheckToken(token))
    {
        SendJson(c, 403, L"{\"ok\":false,\"err\":\"token\"}");
        return;
    }

    if (method == "GET" && wpath == L"/ping")
    {
        SetStatus(L"手机已连上：" + Utf8ToWide(HostName()));
        SendJson(c, 200, BuildStatusJson());
        return;
    }

    if (method == "GET" && wpath == L"/pull")
    {
        std::wstring storeJson;
        if (!ReadStoreJson(&storeJson))
        {
            SendJson(c, 400, L"{\"ok\":false,\"err\":\"no-store\"}");
            return;
        }
        std::wstring s = L"{\"ok\":true,\"device\":\"";
        s += JsonEscape(Utf8ToWide(HostName()));
        s += L"\",\"time\":";
        wchar_t t[32];
        _snwprintf(t, 32, L"%lld", NowMs2());
        t[31] = 0;
        s += t;
        s += L",\"store\":";
        s += storeJson;
        s += L"}";
        SendJson(c, 200, s);
        return;
    }

    if (method == "POST" && (wpath == L"/diff" || wpath == L"/apply"))
    {
        JsonValue reqJson;
        if (!JsonParse(Utf8ToWide(body), &reqJson))
        {
            SendJson(c, 400, L"{\"ok\":false,\"err\":\"bad-json\"}");
            return;
        }
        const JsonValue* phoneStore = reqJson.Get(L"store");
        if (!phoneStore)
        {
            SendJson(c, 400, L"{\"ok\":false,\"err\":\"no-store\"}");
            return;
        }

        std::wstring pcJson;
        if (!ReadStoreJson(&pcJson))
        {
            SendJson(c, 400, L"{\"ok\":false,\"err\":\"no-store\"}");
            return;
        }
        JsonValue pcRoot;
        if (!JsonParse(pcJson, &pcRoot))
        {
            SendJson(c, 400, L"{\"ok\":false,\"err\":\"pc-json\"}");
            return;
        }

        std::vector<SyncItem> items;
        CollectItems(pcRoot, *phoneStore, items);

        if (wpath == L"/diff")
        {
            std::wstring s = L"{\"ok\":true,\"app\":\"AsanInfo\",\"ver\":\"";
            s += kSyncVer;
            s += L"\",\"device\":\"";
            s += JsonEscape(Utf8ToWide(HostName()));
            s += L"\",\"items\":[";
            for (size_t i = 0; i < items.size(); ++i)
            {
                const SyncItem& it = items[i];
                if (i) s += L",";
                s += L"{\"k\":\"" + JsonEscape(it.key) + L"\",\"kind\":\"" + it.kind +
                     L"\",\"label\":\"" + JsonEscape(it.label) + L"\",\"state\":\"" +
                     std::wstring(StateName(it.state)) + L"\"";
                if (it.hasPc)    { s += L",\"pc\":";    SerialJson(it.pc, s); }
                if (it.hasPhone) { s += L",\"phone\":"; SerialJson(it.phone, s); }
                s += L"}";
            }
            s += L"]}";
            SetStatus(L"已比对：" + std::to_wstring((int)items.size()) + L" 项");
            SendJson(c, 200, s);
            return;
        }

        // /apply
        std::map<std::wstring, std::wstring> choices;
        const JsonValue* ch = reqJson.Get(L"choices");
        if (ch && ch->type == JsonValue::Arr)
        {
            for (size_t i = 0; i < ch->arr.size(); ++i)
            {
                std::wstring k = JStr(ch->arr[i], L"k");
                std::wstring t = JStr(ch->arr[i], L"take");
                if (!k.empty() && !t.empty()) choices[k] = t;
            }
        }

        int applied = 0;
        for (size_t i = 0; i < items.size(); ++i)
        {
            const SyncItem& it = items[i];
            std::wstring take = DefaultTake(it);
            std::map<std::wstring, std::wstring>::iterator f = choices.find(it.key);
            if (f != choices.end()) take = f->second;
            if (take.empty() || take == L"skip") continue;
            if (!it.hasPhone && take != L"pc") continue;    // 手机没有的东西没法「用手机的」
            ApplyChoice(pcRoot, *phoneStore, it, take);
            ++applied;
        }

        std::wstring merged;
        SerialJson(pcRoot, merged);

        BackupStoreOnce();
        FileWriteText(StorePathOf(), merged, false);
        if (g_hwnd) PostMessageW(g_hwnd, WM_ASANINFO_SYNC_APPLIED, 0, 0);

        std::wstring resp = L"{\"ok\":true,\"applied\":";
        wchar_t nb[24];
        _snwprintf(nb, 24, L"%d", applied);
        nb[23] = 0;
        resp += nb;
        resp += L",\"store\":";
        resp += merged;
        resp += L"}";
        SetStatus(L"已合并 " + std::to_wstring(applied) + L" 项，备份已存");
        SendJson(c, 200, resp);
        return;
    }

    SendJson(c, 400, L"{\"ok\":false,\"err\":\"route\"}");
}

static DWORD WINAPI SyncThreadProc(LPVOID)
{
    while (g_syncOn)
    {
        sockaddr_in from = {};
        int flen = sizeof(from);
        SOCKET c = accept(g_syncListen, (sockaddr*)&from, &flen);
        if (c == INVALID_SOCKET) break;
        // 只认内网来源：这个口子只开给同一个 WiFi 里的手机
        unsigned long addr = ntohl(from.sin_addr.s_addr);
        bool lan = (addr >> 24) == 10 ||
                   (addr >> 24) == 127 ||
                   ((addr >> 16) == 0xC0A8) ||                 // 192.168.x.x
                   ((addr >> 20) == 0xAC1);                    // 172.16-31.x.x
        if (!lan)
        {
            closesocket(c);
            continue;
        }
        HandleClient(c);
        closesocket(c);
    }
    return 0;
}

// ------------------------------------------------------------------ 二维码窗口
#define IDC_SYNC_CLOSE 5001

static void PaintSyncWindow(HWND hw)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hw, &ps);
    RECT rc;
    GetClientRect(hw, &rc);
    int W = rc.right, H = rc.bottom;

    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bmp = CreateCompatibleBitmap(dc, W > 0 ? W : 1, H > 0 ? H : 1);
    HGDIOBJ old = SelectObject(mem, bmp);

    HBRUSH bg = CreateSolidBrush(RGB(250, 250, 252));
    FillRect(mem, &rc, bg);
    DeleteObject(bg);

    SetBkMode(mem, TRANSPARENT);
    SetTextColor(mem, RGB(30, 32, 36));
    HFONT fTitle = CreateFontW(-22, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                               CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei");
    HFONT fBody  = CreateFontW(-15, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                               CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei");
    HFONT fMono  = CreateFontW(-13, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                               CLEARTYPE_QUALITY, FIXED_PITCH, L"Consolas");

    HFONT oldFont = (HFONT)SelectObject(mem, fTitle);
    RECT tr = { 20, 16, W - 20, 50 };
    DrawTextW(mem, L"手机同步", -1, &tr, DT_LEFT | DT_SINGLELINE);

    // 二维码白底
    int qrBox = 248;
    int x0 = (W - qrBox) / 2;
    int y0 = 58;
    HBRUSH white = CreateSolidBrush(RGB(255, 255, 255));
    RECT wr = { x0 - 8, y0 - 8, x0 + qrBox + 8, y0 + qrBox + 8 };
    FillRect(mem, &wr, white);
    DeleteObject(white);

    if (g_syncQrSize > 0)
    {
        int cells = g_syncQrSize + 8;               // 四周各留 4 个模块的静区
        int cell = qrBox / cells;
        if (cell < 1) cell = 1;
        int qw = cell * cells;
        int ox = x0 + (qrBox - qw) / 2;
        int oy = y0 + (qrBox - qw) / 2;

        HPEN pen = CreatePen(PS_SOLID, 1, RGB(255, 255, 255));
        HGDIOBJ oldPen = SelectObject(mem, pen);
        HBRUSH blk = CreateSolidBrush(RGB(16, 18, 22));
        for (int y = 0; y < g_syncQrSize; ++y)
        {
            for (int x = 0; x < g_syncQrSize; ++x)
            {
                if (!g_syncQr[(size_t)y * (size_t)g_syncQrSize + (size_t)x]) continue;
                RECT r = { ox + (x + 4) * cell, oy + (y + 4) * cell,
                           ox + (x + 5) * cell, oy + (y + 5) * cell };
                FillRect(mem, &r, blk);
            }
        }
        DeleteObject(blk);
        SelectObject(mem, oldPen);
        DeleteObject(pen);
    }

    int ty = y0 + qrBox + 18;
    SelectObject(mem, fBody);
    SetTextColor(mem, RGB(70, 74, 82));
    RECT r1 = { 20, ty, W - 20, ty + 24 };
    DrawTextW(mem, L"手机「阿三信息」→ 扫一扫 → 选要同步的内容", -1, &r1,
              DT_CENTER | DT_SINGLELINE);

    SelectObject(mem, fMono);
    SetTextColor(mem, RGB(40, 44, 50));
    RECT r2 = { 16, ty + 28, W - 16, ty + 50 };
    DrawTextW(mem, Utf8ToWide(g_syncUrl).c_str(), -1, &r2, DT_CENTER | DT_SINGLELINE);

    RECT r3 = { 16, ty + 50, W - 16, ty + 72 };
    std::wstring tok = L"配对码 ";
    tok += Utf8ToWide(g_syncToken);
    DrawTextW(mem, tok.c_str(), -1, &r3, DT_CENTER | DT_SINGLELINE);

    SelectObject(mem, fBody);
    SetTextColor(mem, RGB(120, 124, 132));
    RECT r4 = { 20, ty + 82, W - 20, ty + 108 };
    const wchar_t* st = SyncStatusLine();
    DrawTextW(mem, st, -1, &r4, DT_CENTER | DT_SINGLELINE);

    SelectObject(mem, oldFont);
    BitBlt(dc, 0, 0, W, H, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteObject(mem);

    DeleteObject(fTitle);
    DeleteObject(fBody);
    DeleteObject(fMono);
    EndPaint(hw, &ps);
}

static LRESULT CALLBACK SyncWndProc(HWND hw, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_PAINT:
        PaintSyncWindow(hw);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) { DestroyWindow(hw); return 0; }
        break;
    case WM_COMMAND:
        if (LOWORD(wp) == IDC_SYNC_CLOSE) { DestroyWindow(hw); return 0; }
        break;
    case WM_CLOSE:
        DestroyWindow(hw);
        return 0;
    case WM_DESTROY:
        SyncStop();
        g_syncWnd = nullptr;
        return 0;
    }
    return DefWindowProcW(hw, msg, wp, lp);
}

// ------------------------------------------------------------------ 起停
static bool StartServer()
{
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return false;

    g_syncPort = 0;
    for (unsigned short p = kSyncPortFirst; p <= kSyncPortLast; ++p)
    {
        SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (s == INVALID_SOCKET) continue;
        BOOL reuse = TRUE;
        setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char*)&reuse, sizeof(reuse));
        sockaddr_in a = {};
        a.sin_family = AF_INET;
        a.sin_port   = htons(p);
        a.sin_addr.s_addr = INADDR_ANY;
        if (bind(s, (sockaddr*)&a, sizeof(a)) == 0 && listen(s, 4) == 0)
        {
            g_syncListen = s;
            g_syncPort   = p;
            break;
        }
        closesocket(s);
    }
    if (g_syncPort == 0) { WSACleanup(); return false; }

    // 一次性配对码
    srand((unsigned)NowMs2());
    for (int i = 0; i < 8; ++i)
    {
        int v = rand() % 16;
        g_syncToken[i] = (char)(v < 10 ? ('0' + v) : ('a' + v - 10));
    }
    g_syncToken[8] = 0;

    std::string ip = LanIp();
    _snprintf(g_syncUrl, sizeof(g_syncUrl) - 1, "ASANINFO1|http://%s:%u|%s",
              ip.c_str(), (unsigned)g_syncPort, g_syncToken);
    g_syncUrl[sizeof(g_syncUrl) - 1] = 0;

    g_syncQrSize = 0;
    g_syncQr.clear();
    if (!QrBuild(g_syncUrl, &g_syncQr, &g_syncQrSize))
    {
        // 二维码太长（不该发生，串只有 50 多字节）
        g_syncQrSize = 0;
    }

    g_syncOn = true;
    g_syncThread = CreateThread(nullptr, 0, SyncThreadProc, nullptr, 0, nullptr);
    if (!g_syncThread)
    {
        g_syncOn = false;
        closesocket(g_syncListen);
        g_syncListen = INVALID_SOCKET;
        WSACleanup();
        return false;
    }
    return true;
}

void SyncStop()
{
    if (!g_syncOn && g_syncListen == INVALID_SOCKET && !g_syncThread) return;
    g_syncOn = false;
    if (g_syncListen != INVALID_SOCKET)
    {
        // 关掉监听让 accept 立刻返回
        shutdown(g_syncListen, SD_BOTH);
        closesocket(g_syncListen);
        g_syncListen = INVALID_SOCKET;
    }
    if (g_syncThread)
    {
        WaitForSingleObject(g_syncThread, 1500);
        CloseHandle(g_syncThread);
        g_syncThread = nullptr;
    }
    if (g_syncCsReady)
    {
        EnterCriticalSection(&g_syncCs);
        g_syncStatus = L"已停止";
        LeaveCriticalSection(&g_syncCs);
    }
    WSACleanup();
}

void SyncOpenWindow()
{
    if (!g_syncCsReady)
    {
        InitializeCriticalSection(&g_syncCs);
        g_syncCsReady = true;
    }
    if (g_syncWnd)
    {
        SetForegroundWindow(g_syncWnd);
        return;
    }

    if (!g_syncOn)
    {
        if (!StartServer())
        {
            MessageBoxW(g_hwnd, L"同步服务起不来：18523-18532 端口都被占用了。\n"
                                L"关掉占端口的程序，或者重启阿三信息再试。",
                        L"手机同步", MB_OK | MB_ICONWARNING);
            return;
        }
        SetStatus(L"等待手机扫描…");
    }

    // 测试用：ASANINFO_SYNCTEST=1 把地址和配对码写到 data\sync-test.txt，
    // 方便脚本直接打接口，不用去读屏幕上的二维码
    {
        wchar_t flag[8] = { 0 };
        if (GetEnvironmentVariableW(L"ASANINFO_SYNCTEST", flag, 8) > 0)
        {
            std::wstring f = StoreDir() + L"\\sync-test.txt";
            std::wstring body = Utf8ToWide(g_syncUrl);
            body += L"\r\nport=" + std::to_wstring((int)g_syncPort);
            body += L"\r\ntoken=" + Utf8ToWide(g_syncToken);
            FileWriteText(f, body, false);
        }
    }

    WNDCLASSEXW wc = {};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = SyncWndProc;
    wc.hInstance     = g_hInst;
    wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"AsanInfoSyncWnd";
    RegisterClassExW(&wc);

    int scale = g_dpi > 0 ? g_dpi : 96;
    int w = MulDiv(360, scale, 96);
    int h = MulDiv(500, scale, 96);

    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);

    g_syncWnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, L"AsanInfoSyncWnd",
                                L"手机同步 - 阿三信息", WS_POPUP | WS_CAPTION | WS_SYSMENU,
                                wa.right - w - 24, wa.top + 40, w, h,
                                nullptr, nullptr, g_hInst, nullptr);
    if (!g_syncWnd)
    {
        SyncStop();
        return;
    }
    ShowWindow(g_syncWnd, SW_SHOW);
    UpdateWindow(g_syncWnd);
    SetForegroundWindow(g_syncWnd);
}

// 数据被同步线程改写后，界面线程重新加载
void SyncOnUiReload()
{
    StoreLoad();
    DocPage* page = ActivePage();
    if (page) DocSetText(page->text);
    RepaintNow();
}
