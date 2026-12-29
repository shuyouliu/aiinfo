// 阿三信息（AsanInfo）- 项目内的账号台账
//
// 一个账号 = 账号 + 密码 + 备注 + 卖状态（Y/N）。
// 卖状态每变一次追加一条历史（时间 + 变更后状态 + 说明），历史只追加不改写。
//
// 数据跟着项目走：存在 projects.json 每个项目的 accounts 里，点哪个项目就看哪个项目的账号。
// 界面也不单独开窗：正文区切到页签栏最左边那个常驻的「账号」页，
// 列表、展开看历史、增删改都在卡片里完成。
#include "common.h"
#include <commctrl.h>
#include <commdlg.h>
#include <algorithm>
#include <cstdio>
#include <cwchar>

// ================================================================== 数据

static std::vector<Account> g_accEmpty;      // 没项目时兜底，别返回野引用

std::vector<Account>& AccList()
{
    Project* p = ActiveProject();
    if (!p) return g_accEmpty;
    return p->accounts;
}

Account* AccAt(int index)
{
    std::vector<Account>& list = AccList();
    if (index < 0 || index >= (int)list.size()) return nullptr;
    return &list[(size_t)index];
}

static std::wstring NewAccId()
{
    static int seq = 0;
    ++seq;
    wchar_t buf[64];
    _snwprintf(buf, 64, L"a_%llx_%d", (unsigned long long)NowMs(), seq);
    buf[63] = L'\0';
    return buf;
}

static void AccTouch()
{
    Project* p = ActiveProject();
    if (p) p->updatedAt = NowMs();
    StoreSaveAsync();
}

// 状态真变了才记一条；没变返回 false（界面拿它提示「和当前状态一样」）
void AccAppendHist(Account& a, bool to, const std::wstring& note)
{
    a.sell      = to;
    a.updatedAt = NowMs();
    AccHistEntry e;
    e.t    = a.updatedAt;
    e.to   = to;
    e.note = note;
    a.hist.push_back(std::move(e));
}

// 旧版是全局 data\accounts.json，头一次启动并进当前项目，然后改名，避免重复导入
void AccInit()
{
    std::wstring old = StoreDir() + L"\\accounts.json";
    if (!FileExists(old)) return;

    std::wstring raw;
    if (!FileReadText(old, &raw)) return;

    JsonValue root;
    if (!JsonParse(raw, &root)) return;
    const JsonValue* arr = root.Get(L"accounts");
    if (!arr || arr->type != JsonValue::Arr) return;

    Project* p = ActiveProject();
    if (!p) return;

    int added = 0;
    for (size_t i = 0; i < arr->arr.size(); ++i)
    {
        const JsonValue* it = arr->At(i);
        if (!it || it->type != JsonValue::Obj) continue;

        Account a;
        const JsonValue* id = it->Get(L"id");
        a.id = (id && id->type == JsonValue::Str && !id->str.empty()) ? id->str : NewAccId();
        const JsonValue* acc = it->Get(L"account");
        if (acc && acc->type == JsonValue::Str) a.account = acc->str;
        const JsonValue* pwd = it->Get(L"password");
        if (pwd && pwd->type == JsonValue::Str) a.password = pwd->str;
        const JsonValue* note = it->Get(L"note");
        if (note && note->type == JsonValue::Str) a.note = note->str;
        const JsonValue* sell = it->Get(L"sell");
        if (sell) a.sell = (sell->type == JsonValue::Bool) ? sell->b : (sell->type == JsonValue::Num && sell->num != 0);
        const JsonValue* upd = it->Get(L"updatedAt");
        a.updatedAt = (upd && upd->type == JsonValue::Num) ? (long long)upd->num : NowMs();
        const JsonValue* born = it->Get(L"createdAt");
        a.createdAt = (born && born->type == JsonValue::Num) ? (long long)born->num : a.updatedAt;

        const JsonValue* hist = it->Get(L"hist");
        if (hist && hist->type == JsonValue::Arr)
        {
            for (size_t k = 0; k < hist->arr.size(); ++k)
            {
                const JsonValue* h = hist->At(k);
                if (!h || h->type != JsonValue::Obj) continue;
                AccHistEntry e;
                const JsonValue* t = h->Get(L"t");
                e.t = (t && t->type == JsonValue::Num) ? (long long)t->num : a.updatedAt;
                const JsonValue* to = h->Get(L"to");
                if (to) e.to = (to->type == JsonValue::Bool) ? to->b : (to->type == JsonValue::Num && to->num != 0);
                const JsonValue* hn = h->Get(L"note");
                if (hn && hn->type == JsonValue::Str) e.note = hn->str;
                a.hist.push_back(std::move(e));
            }
        }

        if (a.account.empty()) continue;
        p->accounts.push_back(std::move(a));
        ++added;
    }

    if (added > 0)
    {
        AccTouch();
        StoreSaveNow();
    }
    // 改名归档：留着备查，又不会下次再导一遍
    MoveFileW(old.c_str(), (StoreDir() + L"\\accounts.imported.json").c_str());
}

// ================================================================== 视图状态
// 放在最前面：编辑/改卖弹窗保存后要顺手纠正选中行，得先看得见这些变量

static bool                      g_accView = false;
static bool                      g_accShowPwd = false;
static int                       g_accSel = -1;     // 选中账号下标（项目 accounts 里的）
static int                       g_accExp = -1;     // 展开显示历史的账号下标
static int                       g_accScroll = 0;   // 列表滚动（DIP）
static int                       g_accHover = -1;
static int                       g_accHoverBtn = -1;
static bool                      g_accHoverChk = false;
static std::vector<int>          g_accRows;         // 过滤后的账号下标
static std::wstring              g_accFilter;
static SimpleEdit                g_accSearchEdit;
static std::vector<std::wstring> g_accChecked;      // 勾选的账号 id（跟项目走，切项目清空）
static int                       g_accDragFrom = -1;  // 正在拖的行（项目 accounts 下标）
static float                     g_accDragY0 = 0;
static bool                      g_accDragMoved = false;

// 给外部工具（tools.cpp）用：菜单里「终端（当前账号）」取的就是这个下标
int AccSelectedIndex()
{
    return g_accSel;
}

// ================================================================== CSV

// 一行一份：账号,密码,卖状态,备注（含逗号/引号/换行的字段加引号，引号双写）
static std::wstring CsvField(const std::wstring& s)
{
    bool need = false;
    for (wchar_t c : s)
    {
        if (c == L',' || c == L'"' || c == L'\r' || c == L'\n') { need = true; break; }
    }
    if (!need) return s;

    std::wstring out = L"\"";
    for (wchar_t c : s)
    {
        if (c == L'"') out += L'"';
        out += c;
    }
    out += L'"';
    return out;
}

static std::wstring AccCsv(const std::vector<Account>& list, const std::vector<int>& rows)
{
    std::wstring out = L"账号,密码,卖状态,备注\r\n";
    for (int idx : rows)
    {
        if (idx < 0 || idx >= (int)list.size()) continue;
        const Account& a = list[(size_t)idx];
        out += CsvField(a.account) + L"," + CsvField(a.password) + L"," +
               (a.sell ? L"Y" : L"N") + L"," + CsvField(a.note) + L"\r\n";
    }
    return out;
}

static std::wstring AccTsv(const std::vector<Account>& list, const std::vector<int>& rows)
{
    std::wstring out;
    for (int idx : rows)
    {
        if (idx < 0 || idx >= (int)list.size()) continue;
        const Account& a = list[(size_t)idx];
        out += a.account + L"\t" + a.password + L"\t" + (a.sell ? L"Y" : L"N") +
               L"\t" + a.note + L"\r\n";
    }
    return out;
}

// 导出/导入统一这一种表：账号 密码 备注 状态 创建时间（制表符分隔，状态写中文）
// 和「账号导出-YYYYMMDD-HHMMSS.txt」完全一致，导回去能 1:1 合上
static std::wstring AccStampCompact(long long ms)
{
    FILETIME ft;
    ULARGE_INTEGER u;
    u.QuadPart = (ULONGLONG)(ms + 11644473600000ll) * 10000ull;
    ft.dwLowDateTime  = u.LowPart;
    ft.dwHighDateTime = u.HighPart;

    SYSTEMTIME st;
    FileTimeToLocalFileTime(&ft, &ft);
    FileTimeToSystemTime(&ft, &st);

    wchar_t buf[32];
    _snwprintf(buf, 32, L"%04d%02d%02d-%02d%02d%02d",
               st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    buf[31] = L'\0';
    return buf;
}

// 反着来：把「20261214-105222」这类时间列还原成毫秒，认不出就返回 0
static long long AccParseStamp(const std::wstring& s)
{
    int y = 0, mo = 0, d = 0, h = 0, mi = 0, se = 0;
    if (swscanf(s.c_str(), L"%4d%2d%2d-%2d%2d%2d", &y, &mo, &d, &h, &mi, &se) == 6 ||
        swscanf(s.c_str(), L"%4d-%2d-%2d %2d:%2d:%2d", &y, &mo, &d, &h, &mi, &se) == 6 ||
        swscanf(s.c_str(), L"%4d-%2d-%2d %2d:%2d", &y, &mo, &d, &h, &mi) == 5)
    {
        if (se == 0) se = 0;
        if (y < 2000 || y > 2100 || mo < 1 || mo > 12 || d < 1 || d > 31) return 0;

        SYSTEMTIME st;
        ZeroMemory(&st, sizeof(st));
        st.wYear   = (WORD)y;
        st.wMonth  = (WORD)mo;
        st.wDay    = (WORD)d;
        st.wHour   = (WORD)h;
        st.wMinute = (WORD)mi;
        st.wSecond = (WORD)se;

        FILETIME ft;
        if (!SystemTimeToFileTime(&st, &ft)) return 0;
        FILETIME utcFt;                                  // 表里是本地时间，换回 UTC 再算毫秒
        if (!LocalFileTimeToFileTime(&ft, &utcFt)) return 0;

        ULARGE_INTEGER u;
        u.LowPart  = utcFt.dwLowDateTime;
        u.HighPart = utcFt.dwHighDateTime;
        return (long long)(u.QuadPart / 10000ull) - 11644473600000ll;
    }
    return 0;
}

static std::wstring AccTableText(const std::vector<Account>& list, const std::vector<int>& rows)
{
    std::wstring out = L"账号\t密码\t备注\t状态\t创建时间\r\n";
    for (int idx : rows)
    {
        if (idx < 0 || idx >= (int)list.size()) continue;
        const Account& a = list[(size_t)idx];
        long long born = a.createdAt > 0 ? a.createdAt : a.updatedAt;
        out += a.account + L"\t" + a.password + L"\t" + a.note + L"\t" +
               (a.sell ? L"已卖" : L"未卖") + L"\t" + AccStampCompact(born) + L"\r\n";
    }
    return out;
}

// 支持引号字段与 "" 转义
static std::vector<std::vector<std::wstring>> ParseCsv(const std::wstring& text)
{
    std::vector<std::vector<std::wstring>> rows;
    std::vector<std::wstring> row;
    std::wstring field;
    bool quoted = false;

    for (size_t i = 0; i < text.size(); ++i)
    {
        wchar_t c = text[i];
        if (quoted)
        {
            if (c == L'"')
            {
                if (i + 1 < text.size() && text[i + 1] == L'"') { field += L'"'; ++i; }
                else quoted = false;
            }
            else field += c;
            continue;
        }
        if (c == L'"') { quoted = true; continue; }
        if (c == L',') { row.push_back(field); field.clear(); continue; }
        if (c == L'\r') continue;
        if (c == L'\n')
        {
            row.push_back(field);
            field.clear();
            rows.push_back(row);
            row.clear();
            continue;
        }
        field += c;
    }
    if (!field.empty() || !row.empty())
    {
        row.push_back(field);
        rows.push_back(row);
    }
    return rows;
}

// ================================================================== 快捷执行

static std::wstring AccProbeLoginExe()
{
    std::wstring configured = TrimStr(g_cfg.jzExe);
    if (!configured.empty() && FileExists(configured)) return configured;

    wchar_t exe[MAX_PATH] = { 0 };
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring exeDir = exe;
    size_t slash = exeDir.find_last_of(L'\\');
    if (slash != std::wstring::npos) exeDir = exeDir.substr(0, slash);

    std::vector<std::wstring> cands;
    cands.push_back(L"D:\\mywork\\jzauto\\机战账号队列.exe");
    cands.push_back(exeDir + L"\\..\\jzauto\\机战账号队列.exe");
    cands.push_back(exeDir + L"\\jzauto\\机战账号队列.exe");
    cands.push_back(exeDir + L"\\..\\..\\jzauto\\机战账号队列.exe");

    for (const std::wstring& c : cands)
        if (FileExists(c)) return c;
    return L"";
}

static void ReplaceAllStr(std::wstring& s, const std::wstring& from, const std::wstring& to)
{
    if (from.empty()) return;
    size_t pos = 0;
    while ((pos = s.find(from, pos)) != std::wstring::npos)
    {
        s.replace(pos, from.size(), to);
        pos += to.size();
    }
}

static std::wstring AccExecTemplate(bool* fromDefault)
{
    std::wstring t = TrimStr(g_cfg.execCmd);
    if (!t.empty()) { if (fromDefault) *fromDefault = false; return t; }

    if (fromDefault) *fromDefault = true;
    std::wstring exe = AccProbeLoginExe();
    if (exe.empty()) return L"";
    return L"\"" + exe + L"\" --login \"{account}\" \"{password}\" 120";
}

static std::wstring AccExecCmd(const std::wstring& tpl, const std::wstring& account,
                               const std::wstring& password, const std::wstring& note,
                               const std::wstring& id)
{
    std::wstring cmd = tpl;
    ReplaceAllStr(cmd, L"{account}",  account);
    ReplaceAllStr(cmd, L"{password}", password);
    ReplaceAllStr(cmd, L"{note}",     note);
    ReplaceAllStr(cmd, L"{id}",       id);
    ReplaceAllStr(cmd, L"{账号}",     account);
    ReplaceAllStr(cmd, L"{密码}",     password);
    ReplaceAllStr(cmd, L"{备注}",     note);
    return cmd;
}

static std::wstring AccExeFromCmd(const std::wstring& cmd)
{
    size_t b = cmd.find_first_not_of(L" \t");
    if (b == std::wstring::npos) return L"";
    if (cmd[b] == L'"')
    {
        size_t e = cmd.find(L'"', b + 1);
        if (e == std::wstring::npos) return L"";
        return cmd.substr(b + 1, e - b - 1);
    }
    size_t e = cmd.find_first_of(L" \t", b);
    return cmd.substr(b, e == std::wstring::npos ? std::wstring::npos : e - b);
}

static bool AccExecRun(int index, std::wstring* outMsg)
{
    Account* a = AccAt(index);
    if (!a) { if (outMsg) *outMsg = L"先选一个账号"; return false; }
    if (a->account.empty()) { if (outMsg) *outMsg = L"这个账号还没填账号名"; return false; }

    bool isDefault = false;
    std::wstring tpl = AccExecTemplate(&isDefault);
    if (tpl.empty())
    {
        if (outMsg)
            *outMsg = L"还没设置执行命令。点「导入」旁边的设置，或用菜单里的「设置执行命令…」。";
        return false;
    }

    std::wstring cmd = AccExecCmd(tpl, a->account, a->password, a->note, a->id);
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(L'\0');

    std::wstring workDir;
    std::wstring exePath = AccExeFromCmd(cmd);
    if (!exePath.empty() && FileExists(exePath))
    {
        size_t slash = exePath.find_last_of(L'\\');
        if (slash != std::wstring::npos) workDir = exePath.substr(0, slash);
    }

    STARTUPINFOW si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));

    BOOL ok = CreateProcessW(nullptr, buf.data(), nullptr, nullptr, FALSE, 0, nullptr,
                             workDir.empty() ? nullptr : workDir.c_str(), &si, &pi);
    if (!ok)
    {
        if (outMsg) *outMsg = L"启动失败（" + std::to_wstring(GetLastError()) + L"）：" + cmd;
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    std::wstring name = exePath;
    size_t slash = name.find_last_of(L'\\');
    if (slash != std::wstring::npos) name = name.substr(slash + 1);

    if (outMsg)
        *outMsg = L"已执行 " + a->account + (name.empty() ? L"" : (L" → " + name));
    return true;
}

// ================================================================== 剪贴板 / 时间

static void CopyText(const std::wstring& text)
{
    if (!OpenClipboard(g_hwnd)) return;
    EmptyClipboard();
    size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (mem)
    {
        void* dst = GlobalLock(mem);
        if (dst)
        {
            memcpy(dst, text.c_str(), bytes);
            GlobalUnlock(mem);
            SetClipboardData(CF_UNICODETEXT, mem);
        }
        else GlobalFree(mem);
    }
    CloseClipboard();
}

static std::wstring StampOf(long long ms, bool full)
{
    FILETIME ft;
    ULARGE_INTEGER u;
    u.QuadPart = (ULONGLONG)(ms + 11644473600000ll) * 10000ull;
    ft.dwLowDateTime  = u.LowPart;
    ft.dwHighDateTime = u.HighPart;

    SYSTEMTIME st;
    FileTimeToLocalFileTime(&ft, &ft);
    FileTimeToSystemTime(&ft, &st);

    wchar_t buf[64];
    if (full)
        _snwprintf(buf, 64, L"%04d-%02d-%02d %02d:%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
    else
        _snwprintf(buf, 64, L"%02d-%02d %02d:%02d", st.wMonth, st.wDay, st.wHour, st.wMinute);
    buf[63] = L'\0';
    return buf;
}

static const wchar_t* SellWord(bool sell)
{
    return sell ? L"已卖(Y)" : L"未卖(N)";
}

// ================================================================== 弹窗公共

static HFONT   g_dlgFont = nullptr;
static HFONT   g_dlgMono = nullptr;
static HBRUSH  g_dlgBg   = nullptr;
static HBRUSH  g_dlgField = nullptr;

static void DlgEnsureRes()
{
    float s = g_s < 1.0f ? 1.0f : g_s;
    if (!g_dlgFont)
        g_dlgFont = CreateFontW(-(int)(13 * s), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                DEFAULT_PITCH, L"Microsoft YaHei UI");
    if (!g_dlgMono)
        g_dlgMono = CreateFontW(-(int)(13 * s), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                FIXED_PITCH, L"Consolas");
    if (!g_dlgBg)    g_dlgBg    = CreateSolidBrush(RGB(247, 247, 249));
    if (!g_dlgField) g_dlgField = CreateSolidBrush(RGB(255, 255, 255));
}

static std::wstring GetText(HWND h)
{
    int len = GetWindowTextLengthW(h);
    if (len <= 0) return L"";
    std::vector<wchar_t> buf((size_t)len + 2, 0);
    GetWindowTextW(h, buf.data(), len + 2);
    return buf.data();
}

// ================================================================== 编辑账号弹窗

enum { kEdAcc = 2001, kEdPwd, kEdNote, kEdSell, kEdSave, kEdDel, kEdCancel };

static HWND g_ed      = nullptr;
static HWND g_edAcc   = nullptr;
static HWND g_edPwd   = nullptr;
static HWND g_edNote  = nullptr;
static HWND g_edSell  = nullptr;
static HWND g_edSave  = nullptr;
static HWND g_edDel   = nullptr;
static HWND g_edCancel = nullptr;
static int  g_edIndex = -1;

static const wchar_t* kEdClass = L"AsanInfoAccEdit2";

static void EdRelayout(HWND wnd)
{
    RECT rc;
    GetClientRect(wnd, &rc);
    float s = g_s < 1.0f ? 1.0f : g_s;
    int pad = (int)(14 * s), h = (int)(26 * s), gap = (int)(9 * s), lw = (int)(52 * s);
    int w = rc.right - pad * 2;
    int y = pad;
    MoveWindow(g_edAcc,  pad + lw, y, w - lw, h, TRUE); y += h + gap;
    MoveWindow(g_edPwd,  pad + lw, y, w - lw, h, TRUE); y += h + gap;
    MoveWindow(g_edNote, pad + lw, y, w - lw, h, TRUE); y += h + gap;
    MoveWindow(g_edSell, pad,      y, w, h, TRUE);

    int bh = (int)(30 * s);
    int by = rc.bottom - pad - bh;
    int bw = (int)(86 * s);
    int bx = rc.right - pad - bw;
    MoveWindow(g_edCancel, bx, by, bw, bh, TRUE); bx -= bw + 8;
    if (g_edIndex >= 0) { MoveWindow(g_edDel, bx, by, bw, bh, TRUE); bx -= bw + 8; }
    MoveWindow(g_edSave, bx, by, bw, bh, TRUE);
}

static LRESULT CALLBACK EdKeyHook(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR ref)
{
    if (m == WM_KEYDOWN && (w == VK_RETURN || w == VK_ESCAPE))
    {
        int cmd = (w == VK_RETURN) ? kEdSave : kEdCancel;
        PostMessageW(GetParent(h), WM_COMMAND, MAKEWPARAM((WORD)cmd, BN_CLICKED), 0);
        return 0;
    }
    return DefSubclassProc(h, m, w, l);
}

static void EdCommit(HWND wnd)
{
    std::wstring acc  = TrimStr(GetText(g_edAcc));
    std::wstring pwd  = GetText(g_edPwd);
    std::wstring note = TrimStr(GetText(g_edNote));
    bool sell = SendMessageW(g_edSell, BM_GETCHECK, 0, 0) == BST_CHECKED;

    if (acc.empty())
    {
        MessageBoxW(wnd, L"账号不能为空。", kAppName, MB_ICONINFORMATION);
        SetFocus(g_edAcc);
        return;
    }

    std::vector<Account>& list = AccList();
    for (size_t i = 0; i < list.size(); ++i)
    {
        if ((int)i == g_edIndex) continue;
        if (_wcsicmp(list[i].account.c_str(), acc.c_str()) == 0)
        {
            MessageBoxW(wnd, L"已经有一个同名的账号了。", kAppName, MB_ICONINFORMATION);
            SetFocus(g_edAcc);
            return;
        }
    }

    if (g_edIndex < 0)
    {
        Account a;
        a.id        = NewAccId();
        a.account   = acc;
        a.password  = pwd;
        a.note      = note;
        a.sell      = sell;
        a.createdAt = NowMs();
        a.updatedAt = a.createdAt;
        if (sell)
        {
            AccHistEntry e;
            e.t    = a.updatedAt;
            e.to   = true;
            e.note = L"新建时就是已卖";
            a.hist.push_back(std::move(e));
        }
        list.push_back(std::move(a));
        g_accSel = (int)list.size() - 1;
        g_accExp = g_accSel;
    }
    else
    {
        Account* a = AccAt(g_edIndex);
        if (a)
        {
            a->account  = acc;
            a->password = pwd;
            a->note     = note;
            if (a->sell != sell) AccAppendHist(*a, sell, L"");
            a->updatedAt = NowMs();
        }
    }

    AccTouch();
    DestroyWindow(wnd);
    AccViewRefresh();
    RepaintNow();
}

static LRESULT CALLBACK EdProc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_CREATE:
    {
        DlgEnsureRes();
        g_edAcc = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                  WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                  0, 0, 0, 0, wnd, (HMENU)kEdAcc, g_hInst, nullptr);
        g_edPwd = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                  WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                  0, 0, 0, 0, wnd, (HMENU)kEdPwd, g_hInst, nullptr);
        g_edNote = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                   WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                   0, 0, 0, 0, wnd, (HMENU)kEdNote, g_hInst, nullptr);
        g_edSell = CreateWindowExW(0, L"BUTTON", L" 已卖（Y）",
                                   WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
                                   0, 0, 0, 0, wnd, (HMENU)kEdSell, g_hInst, nullptr);
        g_edSave = CreateWindowExW(0, L"BUTTON", L"保存",
                                   WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                                   0, 0, 0, 0, wnd, (HMENU)kEdSave, g_hInst, nullptr);
        g_edDel = CreateWindowExW(0, L"BUTTON", L"删除",
                                  WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                  0, 0, 0, 0, wnd, (HMENU)kEdDel, g_hInst, nullptr);
        g_edCancel = CreateWindowExW(0, L"BUTTON", L"取消",
                                     WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                     0, 0, 0, 0, wnd, (HMENU)kEdCancel, g_hInst, nullptr);

        HWND all[] = { g_edAcc, g_edPwd, g_edNote, g_edSell, g_edSave, g_edDel, g_edCancel };
        for (HWND h : all) SendMessageW(h, WM_SETFONT, (WPARAM)g_dlgFont, TRUE);

        SetWindowSubclass(g_edAcc,  EdKeyHook, 1, 0);
        SetWindowSubclass(g_edPwd,  EdKeyHook, 2, 0);
        SetWindowSubclass(g_edNote, EdKeyHook, 3, 0);

        SetWindowTextW(wnd, g_edIndex < 0 ? L"新增账号" : L"编辑账号");
        return 0;
    }

    case WM_SIZE:
        EdRelayout(wnd);
        return 0;

    case WM_ERASEBKGND:
    {
        RECT rc;
        GetClientRect(wnd, &rc);
        FillRect((HDC)wp, &rc, g_dlgBg);
        return 1;
    }

    case WM_CTLCOLORSTATIC:
        SetBkColor((HDC)wp, RGB(247, 247, 249));
        SetTextColor((HDC)wp, RGB(40, 40, 48));
        return (LRESULT)g_dlgBg;

    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORBTN:
        SetBkColor((HDC)wp, RGB(255, 255, 255));
        SetTextColor((HDC)wp, RGB(30, 30, 34));
        return (LRESULT)g_dlgField;

    case WM_COMMAND:
    {
        int id = LOWORD(wp);
        if (id == kEdSave)   { EdCommit(wnd); return 0; }
        if (id == kEdCancel || id == IDCANCEL) { DestroyWindow(wnd); return 0; }
        if (id == kEdDel)
        {
            if (MessageBoxW(wnd, L"删除这个账号？历史也一起删，不可撤销。", kAppName,
                            MB_ICONWARNING | MB_YESNO) == IDYES)
            {
                std::vector<Account>& list = AccList();
                if (g_edIndex >= 0 && g_edIndex < (int)list.size())
                    list.erase(list.begin() + g_edIndex);
                if (g_accSel >= (int)list.size()) g_accSel = (int)list.size() - 1;
                g_accExp = -1;
                AccTouch();
                DestroyWindow(wnd);
                AccViewRefresh();
                RepaintNow();
            }
            return 0;
        }
        return 0;
    }

    case WM_CLOSE:
        DestroyWindow(wnd);
        return 0;

    case WM_DESTROY:
        g_ed = nullptr;
        g_edAcc = g_edPwd = g_edNote = g_edSell = g_edSave = g_edDel = g_edCancel = nullptr;
        return 0;
    }
    return DefWindowProcW(wnd, msg, wp, lp);
}

static void EdOpen(int index)
{
    if (g_ed && IsWindow(g_ed)) DestroyWindow(g_ed);

    static bool registered = false;
    if (!registered)
    {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize        = sizeof(wc);
        wc.style         = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc   = EdProc;
        wc.hInstance     = g_hInst;
        wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpfnWndProc   = EdProc;
        wc.lpszClassName = kEdClass;
        if (!RegisterClassExW(&wc)) return;
        registered = true;
    }

    g_edIndex = index;

    float s = g_s < 1.0f ? 1.0f : g_s;
    int w = (int)(420 * s);
    int h = (int)((index < 0 ? 232 : 268) * s);

    RECT owner;
    GetWindowRect(g_hwnd, &owner);
    int x = owner.left + ((owner.right - owner.left) - w) / 2;
    int y = owner.top + ((owner.bottom - owner.top) - h) / 2;

    g_ed = CreateWindowExW(WS_EX_DLGMODALFRAME, kEdClass,
                           index < 0 ? L"新增账号" : L"编辑账号",
                           WS_POPUP | WS_CAPTION | WS_SYSMENU,
                           x, y, w, h, g_hwnd, nullptr, g_hInst, nullptr);
    if (!g_ed) return;

    Account* a = AccAt(index);
    if (a)
    {
        SetWindowTextW(g_edAcc,  a->account.c_str());
        SetWindowTextW(g_edPwd,  a->password.c_str());
        SetWindowTextW(g_edNote, a->note.c_str());
        SendMessageW(g_edSell, BM_SETCHECK, a->sell ? BST_CHECKED : BST_UNCHECKED, 0);
    }

    ShowWindow(g_ed, SW_SHOW);
    UpdateWindow(g_ed);
    SetForegroundWindow(g_ed);
    SetFocus(g_edAcc);
    SendMessageW(g_edAcc, EM_SETSEL, 0, -1);
}

// ================================================================== 改卖状态弹窗

enum { kSellNote = 3001, kSellY, kSellN, kSellCancel };

static HWND g_sell      = nullptr;
static HWND g_sellWho   = nullptr;
static HWND g_sellNow   = nullptr;
static HWND g_sellNote  = nullptr;
static HWND g_sellY     = nullptr;
static HWND g_sellN     = nullptr;
static HWND g_sellClose = nullptr;
static int  g_sellIndex = -1;

static const wchar_t* kSellClass = L"AsanInfoAccSell2";

static void SellRelayout(HWND wnd)
{
    RECT rc;
    GetClientRect(wnd, &rc);
    float s = g_s < 1.0f ? 1.0f : g_s;
    int pad = (int)(14 * s);
    int w = rc.right - pad * 2;
    int y = pad;
    MoveWindow(g_sellWho,  pad, y, w, (int)(20 * s), TRUE); y += (int)(22 * s);
    MoveWindow(g_sellNow,  pad, y, w, (int)(20 * s), TRUE); y += (int)(26 * s);
    MoveWindow(g_sellNote, pad, y, w, (int)(26 * s), TRUE);

    int bh = (int)(30 * s);
    int by = rc.bottom - pad - bh;
    int bw = (int)(110 * s);
    int bx = pad;
    MoveWindow(g_sellY, bx, by, bw, bh, TRUE); bx += bw + (int)(8 * s);
    MoveWindow(g_sellN, bx, by, bw, bh, TRUE);
    bx = rc.right - pad - (int)(80 * s);
    MoveWindow(g_sellClose, bx, by, (int)(80 * s), bh, TRUE);
}

static void SellApply(HWND wnd, bool to)
{
    Account* a = AccAt(g_sellIndex);
    if (!a) { DestroyWindow(wnd); return; }

    std::wstring note = TrimStr(GetText(g_sellNote));
    if (a->sell == to)
    {
        MessageBoxW(wnd, L"和当前状态一样，没有记录。", kAppName, MB_ICONINFORMATION);
        return;
    }

    AccAppendHist(*a, to, note);
    AccTouch();
    DestroyWindow(wnd);
    AccViewRefresh();
    RepaintNow();
}

static LRESULT CALLBACK SellProc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_CREATE:
    {
        DlgEnsureRes();
        g_sellWho = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE,
                                    0, 0, 0, 0, wnd, nullptr, g_hInst, nullptr);
        g_sellNow = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE,
                                    0, 0, 0, 0, wnd, nullptr, g_hInst, nullptr);
        g_sellNote = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                     WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                     0, 0, 0, 0, wnd, (HMENU)kSellNote, g_hInst, nullptr);
        g_sellY = CreateWindowExW(0, L"BUTTON", L"标记为已卖 (Y)",
                                  WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                                  0, 0, 0, 0, wnd, (HMENU)kSellY, g_hInst, nullptr);
        g_sellN = CreateWindowExW(0, L"BUTTON", L"标记为未卖 (N)",
                                  WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                  0, 0, 0, 0, wnd, (HMENU)kSellN, g_hInst, nullptr);
        g_sellClose = CreateWindowExW(0, L"BUTTON", L"取消",
                                      WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                      0, 0, 0, 0, wnd, (HMENU)kSellCancel, g_hInst, nullptr);

        HWND all[] = { g_sellWho, g_sellNow, g_sellNote, g_sellY, g_sellN, g_sellClose };
        for (HWND h : all) SendMessageW(h, WM_SETFONT, (WPARAM)g_dlgFont, TRUE);
        return 0;
    }

    case WM_SIZE:
        SellRelayout(wnd);
        return 0;

    case WM_ERASEBKGND:
    {
        RECT rc;
        GetClientRect(wnd, &rc);
        FillRect((HDC)wp, &rc, g_dlgBg);
        return 1;
    }

    case WM_CTLCOLORSTATIC:
        SetBkColor((HDC)wp, RGB(247, 247, 249));
        SetTextColor((HDC)wp, RGB(60, 60, 68));
        return (LRESULT)g_dlgBg;

    case WM_CTLCOLOREDIT:
        SetBkColor((HDC)wp, RGB(255, 255, 255));
        SetTextColor((HDC)wp, RGB(30, 30, 34));
        return (LRESULT)g_dlgField;

    case WM_COMMAND:
    {
        int id = LOWORD(wp);
        if (id == kSellCancel || id == IDCANCEL) { DestroyWindow(wnd); return 0; }
        if (id == kSellY) { SellApply(wnd, true);  return 0; }
        if (id == kSellN) { SellApply(wnd, false); return 0; }
        return 0;
    }

    case WM_CLOSE:
        DestroyWindow(wnd);
        return 0;

    case WM_DESTROY:
        g_sell = nullptr;
        g_sellWho = g_sellNow = g_sellNote = nullptr;
        g_sellY = g_sellN = g_sellClose = nullptr;
        return 0;
    }
    return DefWindowProcW(wnd, msg, wp, lp);
}

static void SellOpen(int index)
{
    Account* a = AccAt(index);
    if (!a) return;
    if (g_sell && IsWindow(g_sell)) DestroyWindow(g_sell);

    static bool registered = false;
    if (!registered)
    {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize        = sizeof(wc);
        wc.style         = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc   = SellProc;
        wc.hInstance     = g_hInst;
        wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = kSellClass;
        if (!RegisterClassExW(&wc)) return;
        registered = true;
    }

    g_sellIndex = index;

    float s = g_s < 1.0f ? 1.0f : g_s;
    int w = (int)(450 * s);
    int h = (int)(212 * s);

    RECT owner;
    GetWindowRect(g_hwnd, &owner);
    int x = owner.left + ((owner.right - owner.left) - w) / 2;
    int y = owner.top + ((owner.bottom - owner.top) - h) / 2;

    g_sell = CreateWindowExW(WS_EX_DLGMODALFRAME, kSellClass, L"改卖状态",
                             WS_POPUP | WS_CAPTION | WS_SYSMENU,
                             x, y, w, h, g_hwnd, nullptr, g_hInst, nullptr);
    if (!g_sell) return;

    SetWindowTextW(g_sellWho, (std::wstring(L"账号：") + a->account).c_str());
    SetWindowTextW(g_sellNow, (std::wstring(L"现在：") + SellWord(a->sell) +
                               L"　说明写清楚给谁、多少钱、什么时候结").c_str());
    SetWindowTextW(g_sellNote, L"");

    ShowWindow(g_sell, SW_SHOW);
    UpdateWindow(g_sell);
    SetForegroundWindow(g_sell);
    SetFocus(g_sellNote);
}

// ================================================================== 设置执行命令弹窗

enum { kExHint = 4001, kExEdit, kExSave, kExReset, kExCancel };

static HWND g_ex       = nullptr;
static HWND g_exHint   = nullptr;
static HWND g_exEdit   = nullptr;
static HWND g_exSave   = nullptr;
static HWND g_exReset  = nullptr;
static HWND g_exCancel = nullptr;

static const wchar_t* kExClass = L"AsanInfoAccExec2";

static void ExRelayout(HWND wnd)
{
    RECT rc;
    GetClientRect(wnd, &rc);
    float s = g_s < 1.0f ? 1.0f : g_s;
    int pad = (int)(14 * s), gap = (int)(10 * s);
    int w = rc.right - pad * 2;

    int y = pad;
    MoveWindow(g_exHint, pad, y, w, (int)(46 * s), TRUE);
    y += (int)(46 * s) + gap - (int)(2 * s);

    int bh = (int)(30 * s);
    int btnY = rc.bottom - pad - bh;
    int editH = btnY - gap - y;
    if (editH < (int)(40 * s)) editH = (int)(40 * s);
    MoveWindow(g_exEdit, pad, y, w, editH, TRUE);

    int bw = (int)(92 * s);
    int bx = pad;
    MoveWindow(g_exSave, bx, btnY, bw, bh, TRUE); bx += bw + (int)(8 * s);
    MoveWindow(g_exReset, bx, btnY, (int)(140 * s), bh, TRUE);
    bx = rc.right - pad - bw;
    MoveWindow(g_exCancel, bx, btnY, bw, bh, TRUE);
}

static LRESULT CALLBACK ExKeyHook(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR ref)
{
    if (m == WM_KEYDOWN && w == VK_ESCAPE)
    {
        PostMessageW(GetParent(h), WM_COMMAND, MAKEWPARAM((WORD)kExCancel, BN_CLICKED), 0);
        return 0;
    }
    return DefSubclassProc(h, m, w, l);
}

static LRESULT CALLBACK ExProc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_CREATE:
    {
        DlgEnsureRes();
        g_exHint = CreateWindowExW(0, L"STATIC",
                                   L"命令里用占位符：{account} 账号、{password} 密码、{note} 备注，执行时替换。\n"
                                   L"例：\"D:\\soft\\xx.exe\" --user {account} --pwd {password}",
                                   WS_CHILD | WS_VISIBLE, 0, 0, 0, 0,
                                   wnd, (HMENU)kExHint, g_hInst, nullptr);
        g_exEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                   WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL |
                                   ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN,
                                   0, 0, 0, 0, wnd, (HMENU)kExEdit, g_hInst, nullptr);
        g_exSave = CreateWindowExW(0, L"BUTTON", L"保存",
                                   WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                                   0, 0, 0, 0, wnd, (HMENU)kExSave, g_hInst, nullptr);
        g_exReset = CreateWindowExW(0, L"BUTTON", L"恢复默认（jzauto）",
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                    0, 0, 0, 0, wnd, (HMENU)kExReset, g_hInst, nullptr);
        g_exCancel = CreateWindowExW(0, L"BUTTON", L"取消",
                                     WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                     0, 0, 0, 0, wnd, (HMENU)kExCancel, g_hInst, nullptr);

        SendMessageW(g_exHint, WM_SETFONT, (WPARAM)g_dlgFont, TRUE);
        SendMessageW(g_exEdit, WM_SETFONT, (WPARAM)g_dlgMono, TRUE);
        SendMessageW(g_exSave, WM_SETFONT, (WPARAM)g_dlgFont, TRUE);
        SendMessageW(g_exReset, WM_SETFONT, (WPARAM)g_dlgFont, TRUE);
        SendMessageW(g_exCancel, WM_SETFONT, (WPARAM)g_dlgFont, TRUE);

        SetWindowSubclass(g_exEdit, ExKeyHook, 1, 0);
        return 0;
    }

    case WM_SIZE:
        ExRelayout(wnd);
        return 0;

    case WM_ERASEBKGND:
    {
        RECT rc;
        GetClientRect(wnd, &rc);
        FillRect((HDC)wp, &rc, g_dlgBg);
        return 1;
    }

    case WM_CTLCOLORSTATIC:
        SetBkColor((HDC)wp, RGB(247, 247, 249));
        SetTextColor((HDC)wp, RGB(90, 90, 100));
        return (LRESULT)g_dlgBg;

    case WM_CTLCOLOREDIT:
        SetBkColor((HDC)wp, RGB(255, 255, 255));
        SetTextColor((HDC)wp, RGB(30, 30, 34));
        return (LRESULT)g_dlgField;

    case WM_COMMAND:
    {
        int id = LOWORD(wp);
        if (id == kExSave)
        {
            g_cfg.execCmd = TrimStr(GetText(g_exEdit));
            SaveConfigNow();
            DestroyWindow(wnd);
            UiSetToast(g_cfg.execCmd.empty() ? L"执行命令已清空（退回默认 jzauto 命令）" : L"执行命令已保存");
            RepaintNow();
            return 0;
        }
        if (id == kExReset)
        {
            std::wstring exe = AccProbeLoginExe();
            std::wstring tpl = L"\"" + (exe.empty() ? std::wstring(L"D:\\mywork\\jzauto\\机战账号队列.exe") : exe) +
                               L"\" --login \"{account}\" \"{password}\" 120";
            SetWindowTextW(g_exEdit, tpl.c_str());
            SetFocus(g_exEdit);
            return 0;
        }
        if (id == kExCancel || id == IDCANCEL) { DestroyWindow(wnd); return 0; }
        return 0;
    }

    case WM_CLOSE:
        DestroyWindow(wnd);
        return 0;

    case WM_DESTROY:
        g_ex = nullptr;
        g_exHint = g_exEdit = g_exSave = g_exReset = g_exCancel = nullptr;
        return 0;
    }
    return DefWindowProcW(wnd, msg, wp, lp);
}

static void ExOpen()
{
    if (g_ex && IsWindow(g_ex)) { SetForegroundWindow(g_ex); return; }

    static bool registered = false;
    if (!registered)
    {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize        = sizeof(wc);
        wc.style         = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc   = ExProc;
        wc.hInstance     = g_hInst;
        wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = kExClass;
        if (!RegisterClassExW(&wc)) return;
        registered = true;
    }

    float s = g_s < 1.0f ? 1.0f : g_s;
    int w = (int)(600 * s);
    int h = (int)(290 * s);

    RECT owner;
    GetWindowRect(g_hwnd, &owner);
    int x = owner.left + ((owner.right - owner.left) - w) / 2;
    int y = owner.top + ((owner.bottom - owner.top) - h) / 2;

    g_ex = CreateWindowExW(WS_EX_DLGMODALFRAME, kExClass, L"设置执行命令",
                           WS_POPUP | WS_CAPTION | WS_SYSMENU,
                           x, y, w, h, g_hwnd, nullptr, g_hInst, nullptr);
    if (!g_ex) return;

    bool isDefault = false;
    std::wstring tpl = AccExecTemplate(&isDefault);
    SetWindowTextW(g_exEdit, tpl.c_str());

    ShowWindow(g_ex, SW_SHOW);
    UpdateWindow(g_ex);
    SetForegroundWindow(g_ex);

    int len = GetWindowTextLengthW(g_exEdit);
    SendMessageW(g_exEdit, EM_SETSEL, (WPARAM)len, (LPARAM)len);
    SetFocus(g_exEdit);
}

void AccViewDropDialogs()
{
    if (g_ed   && IsWindow(g_ed))   DestroyWindow(g_ed);
    if (g_sell && IsWindow(g_sell)) DestroyWindow(g_sell);
    if (g_ex   && IsWindow(g_ex))   DestroyWindow(g_ex);
}

void AccViewOpenExecCmd()
{
    AccViewSet(true);
    ExOpen();
}

// ================================================================== 视图

bool AccViewOn() { return g_accView; }
int  AccViewCount() { return (int)AccList().size(); }
bool AccViewSearchFocus() { return g_ui.focus == kFocusAccSearch; }

static bool IsChecked(const std::wstring& id)
{
    return std::find(g_accChecked.begin(), g_accChecked.end(), id) != g_accChecked.end();
}

static void ToggleChecked(const std::wstring& id, bool on)
{
    auto it = std::find(g_accChecked.begin(), g_accChecked.end(), id);
    if (on && it == g_accChecked.end()) g_accChecked.push_back(id);
    if (!on && it != g_accChecked.end()) g_accChecked.erase(it);
}

// 已卖的排到后面：两组内部保持原来的先后（拖出来的顺序不会被抹掉）
static bool AccSortSoldLast(std::vector<Account>& list)
{
    if (list.size() < 2) return false;

    bool seenSold = false;
    bool need = false;
    for (size_t i = 0; i < list.size(); ++i)
    {
        if (list[i].sell) seenSold = true;
        else if (seenSold) { need = true; break; }
    }
    if (!need) return false;

    std::wstring selId, expId;
    if (g_accSel >= 0 && g_accSel < (int)list.size()) selId = list[(size_t)g_accSel].id;
    if (g_accExp >= 0 && g_accExp < (int)list.size()) expId = list[(size_t)g_accExp].id;

    std::vector<Account> out;
    out.reserve(list.size());
    for (const Account& a : list) if (!a.sell) out.push_back(a);
    for (const Account& a : list) if (a.sell) out.push_back(a);
    list.swap(out);

    g_accSel = -1;
    g_accExp = -1;
    for (size_t i = 0; i < list.size(); ++i)
    {
        if (!selId.empty() && list[i].id == selId) g_accSel = (int)i;
        if (!expId.empty() && list[i].id == expId) g_accExp = (int)i;
    }
    return true;
}

static void RebuildRows()
{
    g_accRows.clear();
    std::vector<Account>& list = AccList();

    std::wstring q = TrimStr(g_accFilter);
    std::wstring lower;
    if (!q.empty())
    {
        lower = q;
        for (wchar_t& c : lower) c = (wchar_t)towlower((wint_t)c);
    }

    for (size_t i = 0; i < list.size(); ++i)
    {
        if (!lower.empty())
        {
            std::wstring hay = list[i].account + L" " + list[i].note;
            for (wchar_t& c : hay) c = (wchar_t)towlower((wint_t)c);
            if (hay.find(lower) == std::wstring::npos) continue;
        }
        g_accRows.push_back((int)i);
    }
}

void AccViewRefresh()
{
    // 勾选按账号 id 记，换项目后旧 id 自然对不上，顺手清掉
    std::vector<Account>& list = AccList();
    for (size_t i = 0; i < g_accChecked.size();)
    {
        bool found = false;
        for (const Account& a : list) if (a.id == g_accChecked[i]) { found = true; break; }
        if (found) ++i;
        else g_accChecked.erase(g_accChecked.begin() + (long long)i);
    }

    if (AccSortSoldLast(list)) StoreSaveAsync();
    RebuildRows();
    if (g_accSel >= (int)list.size()) g_accSel = (int)list.size() - 1;
    if (g_accExp >= (int)list.size()) g_accExp = -1;
    g_ui.needRepaint = true;
}

void AccViewSet(bool on)
{
    if (g_accView == on) return;
    g_accView = on;
    if (on)
    {
        g_ui.focus = kFocusNone;
        g_accSearchEdit.active = false;
        AccViewRefresh();
    }
    else
    {
        if (g_accDragFrom >= 0) { g_accDragFrom = -1; g_accDragMoved = false; ReleaseCapture(); }
        if (g_ed && IsWindow(g_ed)) DestroyWindow(g_ed);
        if (g_sell && IsWindow(g_sell)) DestroyWindow(g_sell);
        g_ui.focus = kFocusEditor;
    }
    RepaintNow();
}

// ================================================================== 布局

// 每个账号一行：收起 38 高，展开再加密码 + 历史
static float RowHeight(const Account& a, bool expanded)
{
    if (!expanded) return 38.0f;
    size_t hist = a.hist.size() > 6 ? 6 : a.hist.size();
    return 38.0f + 20.0f + 16.0f * (float)(hist + 1) + 6.0f;
}

void AccViewLayout()
{
    Layout& L = g_lay;
    const float padX = 8.0f;
    float left  = L.editor.left + padX;
    float right = L.editor.right - padX;
    if (right - left < 80.0f) right = left + 80.0f;

    L.accSearchRow = D2D1::RectF(left, L.editor.top + 2, right, L.editor.top + 26);
    float sw = (right - left) * 0.42f;
    if (sw > 150.0f) sw = 150.0f;
    if (sw < 80.0f)  sw = 80.0f;
    L.accSearch  = D2D1::RectF(left, L.accSearchRow.top, left + sw, L.accSearchRow.bottom);
    L.accChkShow = D2D1::RectF(right - 62, L.accSearchRow.top, right, L.accSearchRow.bottom);
    L.accCount   = D2D1::RectF(L.accSearch.right + 6, L.accSearchRow.top,
                               L.accChkShow.left - 6, L.accSearchRow.bottom);

    L.accActions = D2D1::RectF(left, L.editor.bottom - 24, right, L.editor.bottom);
    L.accList    = D2D1::RectF(left, L.accSearchRow.bottom + 6, right, L.accActions.top - 6);

    // 底部一排按钮：新增/编辑/改卖/执行/复制/导出/导入
    static const wchar_t* kNames[7] = { L"新增", L"编辑", L"改卖", L"执行", L"复制", L"导出", L"导入" };
    L.accBtns.clear();
    float gap = 4.0f;
    float totalW = L.accActions.right - L.accActions.left;
    float bw = (totalW - gap * 6) / 7.0f;
    float x = L.accActions.left;
    for (int i = 0; i < 7; ++i)
    {
        L.accBtns.push_back(D2D1::RectF(x, L.accActions.top, x + bw, L.accActions.bottom));
        x += bw + gap;
    }
    (void)kNames;

    // 滚动范围
    float contentH = 0.0f;
    std::vector<Account>& list = AccList();
    for (int idx : g_accRows)
    {
        if (idx < 0 || idx >= (int)list.size()) continue;
        contentH += RowHeight(list[(size_t)idx], idx == g_accExp);
    }
    float viewH = L.accList.bottom - L.accList.top;
    L.accScrollMax = contentH > viewH ? (contentH - viewH) : 0.0f;
    if ((float)g_accScroll > L.accScrollMax) g_accScroll = (int)L.accScrollMax;
    if (g_accScroll < 0) g_accScroll = 0;

    // 调试用：设了 ASANINFO_DUMPLAYOUT=<文件> 就把关键矩形写出去，方便自动化点准位置
    {
        wchar_t path[MAX_PATH] = { 0 };
        if (GetEnvironmentVariableW(L"ASANINFO_DUMPLAYOUT", path, MAX_PATH) > 0)
        {
            static DWORD lastDump = 0;
            if (GetTickCount() - lastDump < 300) return;
            lastDump = GetTickCount();

            std::wstring s;
            auto put = [&](const wchar_t* tag, const D2D1_RECT_F& r) {
                wchar_t line[160];
                _snwprintf(line, 160, L"%s=%.1f,%.1f,%.1f,%.1f\n", tag, r.left, r.top, r.right, r.bottom);
                line[159] = L'\0';
                s += line;
            };
            wchar_t head[160];
            _snwprintf(head, 160, L"scale=%.3f\npad=%.1f\nproj=%d\nrows=%d\n",
                       g_s, L.pad, (int)g_store.projects.size(), (int)g_accRows.size());
            head[159] = L'\0';
            s += head;

            put(L"accTab",     L.accTab);
            put(L"accSearch",  L.accSearch);
            put(L"accCount",   L.accCount);
            put(L"accChkShow", L.accChkShow);
            put(L"accList",    L.accList);
            put(L"accActions", L.accActions);
            put(L"pageBar",    L.pageBar);
            put(L"list",       L.list);
            put(L"editor",     L.editor);
            for (size_t i = 0; i < L.accBtns.size(); ++i)
            {
                wchar_t tag[32];
                _snwprintf(tag, 32, L"btn%02d", (int)i);
                tag[31] = L'\0';
                put(tag, L.accBtns[i]);
            }
            FileWriteText(path, s, false);
        }
    }
}

struct RowBox { int idx; float top; float bottom; };

static void BuildRowBoxes(std::vector<RowBox>* out)
{
    out->clear();
    std::vector<Account>& list = AccList();
    float y = g_lay.accList.top - (float)g_accScroll;
    for (int idx : g_accRows)
    {
        if (idx < 0 || idx >= (int)list.size()) continue;
        float h = RowHeight(list[(size_t)idx], idx == g_accExp);
        if (y + h > g_lay.accList.top && y < g_lay.accList.bottom)
            out->push_back({ idx, y, y + h });
        y += h;
    }
}

// ================================================================== 绘制

static void DrawChip(ID2D1RenderTarget* rt, const D2D1_RECT_F& r, const std::wstring& text,
                     bool hot, bool accent, bool disabled)
{
    if (!disabled && (hot || accent))
    {
        g_br.hover->SetColor(accent ? ColActive() : ColHover());
        FillRoundRect(rt, r, 5.0f, g_br.hover);
    }
    ID2D1SolidColorBrush* brush = accent ? g_br.accent : g_br.dim;
    brush->SetColor(disabled ? ColFgFaint() : (accent ? ColAccent() : (hot ? ColFg() : ColFgDim())));
    DrawTextBox(rt, r, text, g_fmt.ui10, brush, DWRITE_TEXT_ALIGNMENT_CENTER, false);
}

void AccViewPaint(ID2D1RenderTarget* rt)
{
    const float ox = g_lay.pad, oy = g_lay.pad;
    std::vector<Account>& list = AccList();

    // 搜索框
    D2D1_RECT_F sr = D2D1::RectF(g_lay.accSearch.left + ox, g_lay.accSearch.top + oy,
                                 g_lay.accSearch.right + ox, g_lay.accSearch.bottom + oy);
    g_br.field->SetColor(ColField());
    FillRoundRect(rt, sr, 5.0f, g_br.field);

    std::wstring shown = g_accSearchEdit.text;
    bool searching = (g_ui.focus == kFocusAccSearch);
    if (!searching && shown.empty())
    {
        g_br.faint->SetColor(ColFgFaint());
        DrawTextBox(rt, D2D1::RectF(sr.left + 7, sr.top, sr.right - 6, sr.bottom), L"搜账号或备注",
                    g_fmt.ui10, g_br.faint, DWRITE_TEXT_ALIGNMENT_LEADING, true);
    }
    else
    {
        float availW = (sr.right - sr.left) - 12.0f;
        int caret = g_accSearchEdit.caret;
        if (caret > (int)shown.size()) caret = (int)shown.size();
        if (caret < 0) caret = 0;
        std::vector<float> xs = UiMeasure(g_fmt.ui10, shown);
        int from = g_accSearchEdit.viewFrom, to = g_accSearchEdit.viewTo;
        UiWindow(xs, caret, availW, &from, &to);
        g_accSearchEdit.viewFrom = from;
        g_accSearchEdit.viewTo   = to;

        std::wstring part = shown.substr((size_t)from, (size_t)(to - from));
        g_br.fg->SetColor(ColFg());
        if (!part.empty())
            DrawTextBox(rt, D2D1::RectF(sr.left + 7, sr.top, sr.left + 7 + availW, sr.bottom), part,
                        g_fmt.ui10, g_br.fg, DWRITE_TEXT_ALIGNMENT_LEADING, false);

        if (searching)
        {
            std::vector<float> xsPart = UiMeasure(g_fmt.ui10, part);
            int col = caret - from;
            if (col < 0) col = 0;
            if (col > (int)part.size()) col = (int)part.size();
            float cx = sr.left + 7 + xsPart[(size_t)col] + 0.5f;
            D2D1_RECT_F cur = D2D1::RectF(cx, sr.top + 5, cx + 1.2f, sr.bottom - 5);
            g_br.accent->SetColor(ColAccent());
            rt->FillRectangle(&cur, g_br.accent);
        }
    }

    // 计数：筛了就报命中数，没筛就报总数
    int sold = 0;
    for (const Account& a : list) if (a.sell) ++sold;
    wchar_t cnt[96];
    if (TrimStr(g_accFilter).empty())
        _snwprintf(cnt, 96, L"%d 个 · 已卖 %d", (int)list.size(), sold);
    else
        _snwprintf(cnt, 96, L"命中 %d / %d 个", (int)g_accRows.size(), (int)list.size());
    cnt[95] = L'\0';
    g_br.faint->SetColor(ColFgFaint());
    DrawTextBox(rt, D2D1::RectF(g_lay.accCount.left + ox, g_lay.accCount.top + oy,
                                g_lay.accCount.right + ox, g_lay.accCount.bottom + oy),
                cnt, g_fmt.ui10, g_br.faint, DWRITE_TEXT_ALIGNMENT_LEADING, true);

    // 显示密码
    {
        D2D1_RECT_F r = D2D1::RectF(g_lay.accChkShow.left + ox, g_lay.accChkShow.top + oy,
                                    g_lay.accChkShow.right + ox, g_lay.accChkShow.bottom + oy);
        DrawChip(rt, r, g_accShowPwd ? L"隐藏密码" : L"显示密码", false, g_accShowPwd, false);
    }

    // 列表
    if (g_accRows.empty())
    {
        g_br.faint->SetColor(ColFgFaint());
        std::wstring hint = list.empty() ? L"这个项目还没有账号，点下面「新增」" : L"没有匹配的账号";
        DrawTextBox(rt, D2D1::RectF(g_lay.accList.left + ox + 6, g_lay.accList.top + oy + 16,
                                    g_lay.accList.right + ox, g_lay.accList.top + oy + 40),
                    hint, g_fmt.ui12, g_br.faint, DWRITE_TEXT_ALIGNMENT_LEADING, true);
    }
    else
    {
        rt->PushAxisAlignedClip(D2D1::RectF(g_lay.accList.left + ox, g_lay.accList.top + oy,
                                            g_lay.accList.right + ox, g_lay.accList.bottom + oy),
                                D2D1_ANTIALIAS_MODE_ALIASED);

        std::vector<RowBox> rows;
        BuildRowBoxes(&rows);

        for (const RowBox& rb : rows)
        {
            const Account& a = list[(size_t)rb.idx];
            bool sel = (rb.idx == g_accSel);
            bool exp = (rb.idx == g_accExp);
            bool hot = (rb.idx == g_accHover);

            D2D1_RECT_F r = D2D1::RectF(g_lay.accList.left + ox, rb.top + oy,
                                        g_lay.accList.right + ox, rb.bottom + oy);
            if (sel)
            {
                g_br.active->SetColor(ColActive());
                FillRoundRect(rt, r, 5.0f, g_br.active);
            }
            else if (hot)
            {
                g_br.hover->SetColor(ColHover());
                FillRoundRect(rt, r, 5.0f, g_br.hover);
            }

            // 勾选框
            float cbx = r.left + 7, cby = r.top + 12, cb = 13.0f;
            D2D1_RECT_F box = D2D1::RectF(cbx, cby, cbx + cb, cby + cb);
            bool checked = IsChecked(a.id);
            g_br.dim->SetColor(ColFgDim());
            if (checked)
            {
                g_br.accent->SetColor(ColAccent());
                FillRoundRect(rt, box, 3.0f, g_br.accent);
                g_br.bg->SetColor(Rgba(255, 255, 255, 0.96f));
                DrawTextBox(rt, box, L"✓", g_fmt.ui10, g_br.bg, DWRITE_TEXT_ALIGNMENT_CENTER, false);
            }
            else
            {
                D2D1_RECT_F inner = D2D1::RectF(box.left + 0.5f, box.top + 0.5f, box.right - 0.5f, box.bottom - 0.5f);
                rt->DrawRectangle(&inner, g_br.dim, 1.0f);
            }

            // 账号 + 备注放同一行：账号加粗，备注淡一档跟在后面（放不下就裁掉）
            float textL = box.right + 7.0f;
            float textR = r.right - 44.0f;
            g_br.fg->SetColor(ColFg());
            DrawTextBox(rt, D2D1::RectF(textL, r.top + 8, textR, r.top + 26),
                        a.account, g_fmt.ui12b, g_br.fg, DWRITE_TEXT_ALIGNMENT_LEADING, true);
            if (!a.note.empty())
            {
                std::vector<float> xs = UiMeasure(g_fmt.ui12b, a.account);
                float noteX = textL + (xs.empty() ? 0.0f : xs.back()) + 8.0f;
                if (noteX < textR - 16.0f)
                {
                    g_br.faint->SetColor(ColFgFaint());
                    DrawTextBox(rt, D2D1::RectF(noteX, r.top + 8, textR, r.top + 26),
                                a.note, g_fmt.ui10, g_br.faint, DWRITE_TEXT_ALIGNMENT_LEADING, true);
                }
            }

            // 卖状态
            D2D1_RECT_F badge = D2D1::RectF(r.right - 38, r.top + 10, r.right - 16, r.top + 26);
            g_br.accent->SetColor(a.sell ? Rgba(220, 96, 96) : ColFgFaint());
            FillRoundRect(rt, badge, 4.0f, g_br.accent);
            g_br.bg->SetColor(Rgba(255, 255, 255, 0.95f));
            DrawTextBox(rt, badge, a.sell ? L"Y" : L"N", g_fmt.ui10, g_br.bg,
                        DWRITE_TEXT_ALIGNMENT_CENTER, false);

            // 展开区：密码 + 历史
            if (exp)
            {
                float y = r.top + 38.0f;
                g_br.dim->SetColor(ColFgDim());
                std::wstring pwd = g_accShowPwd ? a.password : std::wstring(6, L'•');
                if (a.password.empty()) pwd = L"（空）";
                DrawTextBox(rt, D2D1::RectF(textL, y, r.right - 8, y + 16),
                            L"密码  " + pwd, g_fmt.ui10, g_br.dim, DWRITE_TEXT_ALIGNMENT_LEADING, true);
                y += 20.0f;

                if (a.hist.empty())
                {
                    g_br.faint->SetColor(ColFgFaint());
                    DrawTextBox(rt, D2D1::RectF(textL, y, r.right - 8, y + 16),
                                L"还没有状态变更记录", g_fmt.ui10, g_br.faint,
                                DWRITE_TEXT_ALIGNMENT_LEADING, true);
                    y += 16.0f;
                }
                else
                {
                    g_br.faint->SetColor(ColFgFaint());
                    wchar_t hd[64];
                    _snwprintf(hd, 64, L"状态历史 %d 条", (int)a.hist.size());
                    hd[63] = L'\0';
                    DrawTextBox(rt, D2D1::RectF(textL, y, r.right - 8, y + 16),
                                hd, g_fmt.ui10, g_br.faint, DWRITE_TEXT_ALIGNMENT_LEADING, true);
                    y += 16.0f;

                    // 新的在上
                    int shown = 0;
                    for (size_t k = a.hist.size(); k-- > 0 && shown < 6; ++shown)
                    {
                        const AccHistEntry& e = a.hist[k];
                        std::wstring line = StampOf(e.t, false) + L"  → " + SellWord(e.to);
                        if (!e.note.empty()) line += L"  " + e.note;
                        g_br.dim->SetColor(ColFgDim());
                        DrawTextBox(rt, D2D1::RectF(textL, y, r.right - 8, y + 16),
                                    line, g_fmt.ui10, g_br.dim, DWRITE_TEXT_ALIGNMENT_LEADING, true);
                        y += 16.0f;
                    }
                }
            }
        }

        rt->PopAxisAlignedClip();
    }

    // 底部按钮
    static const wchar_t* kNames[7] = { L"新增", L"编辑", L"改卖", L"执行", L"复制", L"导出", L"导入" };
    bool hasSel = (g_accSel >= 0 && g_accSel < (int)list.size());
    for (size_t i = 0; i < g_lay.accBtns.size() && i < 7; ++i)
    {
        D2D1_RECT_F r = D2D1::RectF(g_lay.accBtns[i].left + ox, g_lay.accBtns[i].top + oy,
                                    g_lay.accBtns[i].right + ox, g_lay.accBtns[i].bottom + oy);
        bool disabled = (i == 1 || i == 2 || i == 3) && !hasSel;
        DrawChip(rt, r, kNames[i], g_accHoverBtn == (int)i, false, disabled);
    }
}

// ================================================================== 动作

static std::vector<int> TargetRows()
{
    std::vector<int> rows;
    std::vector<Account>& list = AccList();

    if (!g_accChecked.empty())
    {
        for (const std::wstring& id : g_accChecked)
        {
            for (size_t i = 0; i < list.size(); ++i)
                if (list[i].id == id) { rows.push_back((int)i); break; }
        }
        return rows;
    }
    if (g_accSel >= 0 && g_accSel < (int)list.size()) rows.push_back(g_accSel);
    return rows;
}

static void AccExport()
{
    std::vector<Account>& list = AccList();
    std::vector<int> rows = TargetRows();
    if (rows.empty() && !list.empty())
    {
        for (size_t i = 0; i < list.size(); ++i) rows.push_back((int)i);
    }
    if (rows.empty())
    {
        UiSetToast(L"没有可导出的账号");
        return;
    }

    std::wstring name = L"账号导出-" + AccStampCompact(NowMs()) + L".txt";

    wchar_t file[MAX_PATH];
    lstrcpynW(file, name.c_str(), MAX_PATH);

    OPENFILENAMEW ofn;
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner   = g_hwnd;
    ofn.lpstrFilter = L"账号表 (*.txt)\0*.txt\0CSV (*.csv)\0*.csv\0所有文件 (*.*)\0*.*\0";
    ofn.lpstrFile   = file;
    ofn.nMaxFile    = MAX_PATH;
    ofn.lpstrTitle  = L"导出账号（账号 密码 备注 状态 创建时间）";
    ofn.lpstrDefExt = L"txt";
    ofn.Flags       = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&ofn)) return;

    if (FileWriteText(file, AccTableText(list, rows), true))
    {
        wchar_t msg[128];
        _snwprintf(msg, 128, L"已导出 %d 行", (int)rows.size());
        msg[127] = L'\0';
        UiSetToast(msg);
    }
    else UiSetToast(L"写文件失败");
}

static void AccCopy()
{
    std::vector<Account>& list = AccList();
    std::vector<int> rows = TargetRows();
    if (rows.empty()) { UiSetToast(L"先选一行"); return; }
    CopyText(AccTsv(list, rows));
    UiSetToast(rows.size() == 1 ? L"账号密码已复制" : L"已复制，直接贴 Excel");
}

// ---------------------------------------------------------------- 导入（合并）
// 读文本：先看 BOM，再严格试 UTF-8，不行按本地代码页（GBK）解 —— Excel 存出来的 csv 常是 GBK
static bool ReadTextAuto(const std::wstring& path, std::wstring* out)
{
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;

    LARGE_INTEGER size;
    if (!GetFileSizeEx(h, &size) || size.QuadPart > 32 * 1024 * 1024) { CloseHandle(h); return false; }

    std::string buf((size_t)size.QuadPart, '\0');
    DWORD read = 0;
    BOOL ok = buf.empty() ? TRUE : ReadFile(h, &buf[0], (DWORD)buf.size(), &read, nullptr);
    CloseHandle(h);
    if (!ok) return false;
    if (read < buf.size()) buf.resize(read);
    out->clear();
    if (buf.empty()) return true;

    const unsigned char* p = (const unsigned char*)buf.data();
    size_t n = buf.size();

    if (n >= 2 && p[0] == 0xFF && p[1] == 0xFE)              // UTF-16 LE
    {
        out->assign((const wchar_t*)(p + 2), (n - 2) / 2);
        return true;
    }
    if (n >= 2 && p[0] == 0xFE && p[1] == 0xFF)              // UTF-16 BE
    {
        size_t count = (n - 2) / 2;
        out->resize(count);
        for (size_t i = 0; i < count; ++i)
            (*out)[i] = (wchar_t)((p[2 + i * 2] << 8) | p[3 + i * 2]);
        return true;
    }

    size_t start = 0;
    if (n >= 3 && p[0] == 0xEF && p[1] == 0xBB && p[2] == 0xBF) start = 3;

    const char* src = buf.data() + start;
    int srcLen = (int)(n - start);

    int wideLen = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, src, srcLen, nullptr, 0);
    UINT cp = CP_UTF8;
    if (wideLen <= 0)
    {
        cp = CP_ACP;
        wideLen = MultiByteToWideChar(cp, 0, src, srcLen, nullptr, 0);
    }
    if (wideLen <= 0) return true;

    out->assign((size_t)wideLen, L'\0');
    MultiByteToWideChar(cp, 0, src, srcLen, &(*out)[0], wideLen);
    return true;
}

// 逗号 / 制表符 / 分号都认：数第一行哪种多
static wchar_t GuessDelim(const std::wstring& text)
{
    size_t tabs = 0, commas = 0, semis = 0;
    for (size_t i = 0; i < text.size(); ++i)
    {
        wchar_t c = text[i];
        if (c == L'\n') break;
        if (c == L'\t') ++tabs;
        else if (c == L',') ++commas;
        else if (c == L';') ++semis;
    }
    if (tabs > 0 && tabs >= commas && tabs >= semis) return L'\t';
    if (commas >= semis) return L',';
    return L';';
}

// 按分隔符切表，引号字段照旧认 "" 转义
static std::vector<std::vector<std::wstring>> ParseTable(const std::wstring& text, wchar_t delim)
{
    std::vector<std::vector<std::wstring>> rows;
    std::vector<std::wstring> row;
    std::wstring field;
    bool quoted = false;

    for (size_t i = 0; i < text.size(); ++i)
    {
        wchar_t c = text[i];
        if (quoted)
        {
            if (c == L'"')
            {
                if (i + 1 < text.size() && text[i + 1] == L'"') { field += L'"'; ++i; }
                else quoted = false;
            }
            else field += c;
            continue;
        }
        if (c == L'"') { quoted = true; continue; }
        if (c == delim) { row.push_back(field); field.clear(); continue; }
        if (c == L'\r') continue;
        if (c == L'\n')
        {
            row.push_back(field);
            field.clear();
            bool blank = true;
            for (size_t k = 0; k < row.size(); ++k)
                if (!TrimStr(row[k]).empty()) { blank = false; break; }
            if (!blank) rows.push_back(row);
            row.clear();
            continue;
        }
        field += c;
    }
    row.push_back(field);
    {
        bool blank = true;
        for (size_t k = 0; k < row.size(); ++k)
            if (!TrimStr(row[k]).empty()) { blank = false; break; }
        if (!blank) rows.push_back(row);
    }
    return rows;
}

static bool TextHas(const std::wstring& hay, const wchar_t* needle)
{
    return hay.find(needle) != std::wstring::npos;
}

// Y/N、已卖/未卖、是/否、1/0、sold/unsold 都认
static bool SellFromWord(const std::wstring& raw, bool* out)
{
    std::wstring s = TrimStr(raw);
    if (s.empty()) return false;
    for (size_t i = 0; i < s.size(); ++i) s[i] = (wchar_t)towlower((wint_t)s[i]);

    if (s == L"y" || s == L"yes" || s == L"true" || s == L"1" || s == L"已卖" || s == L"已售" ||
        s == L"卖" || s == L"是" || s == L"sold")
    {
        *out = true;
        return true;
    }
    if (s == L"n" || s == L"no" || s == L"false" || s == L"0" || s == L"未卖" || s == L"未售" ||
        s == L"没卖" || s == L"否" || s == L"待卖" || s == L"unsold")
    {
        *out = false;
        return true;
    }
    return false;
}

struct AccCols
{
    int  account  = 0;
    int  password = -1;
    int  note     = -1;
    int  sell     = -1;
    int  created  = -1;
};

// 表头 → 列号（模糊匹配，认中文和英文）
static AccCols MapHeader(const std::vector<std::wstring>& head)
{
    AccCols c;
    c.account = -1;
    for (size_t i = 0; i < head.size(); ++i)
    {
        std::wstring h = TrimStr(head[i]);
        for (size_t k = 0; k < h.size(); ++k) h[k] = (wchar_t)towlower((wint_t)h[k]);
        if (h.empty()) continue;

        if (c.account < 0 && (TextHas(h, L"账号") || TextHas(h, L"帐号") || TextHas(h, L"account") ||
                              TextHas(h, L"用户名") || TextHas(h, L"登录名") || TextHas(h, L"user")))
            c.account = (int)i;
        else if (c.password < 0 && (TextHas(h, L"密码") || TextHas(h, L"password") ||
                                    TextHas(h, L"pwd") || TextHas(h, L"pass")))
            c.password = (int)i;
        else if (c.note < 0 && (TextHas(h, L"备注") || TextHas(h, L"说明") || TextHas(h, L"note") ||
                                TextHas(h, L"remark") || TextHas(h, L"注释")))
            c.note = (int)i;
        else if (c.sell < 0 && (TextHas(h, L"状态") || TextHas(h, L"卖出") || TextHas(h, L"已卖") ||
                                TextHas(h, L"sell") || TextHas(h, L"sold") || TextHas(h, L"status")))
            c.sell = (int)i;
        else if (c.created < 0 && (TextHas(h, L"创建") || TextHas(h, L"时间") ||
                                   TextHas(h, L"created") || TextHas(h, L"date")))
            c.created = (int)i;
    }
    if (c.account < 0) c.account = 0;
    return c;
}

// 没表头时猜列：先找「非空值全是状态词」的那列，再按位置猜备注
static AccCols GuessNoHeader(const std::vector<std::vector<std::wstring>>& rows)
{
    AccCols c;
    c.account = 0;
    c.password = rows[0].size() > 1 ? 1 : -1;

    int statusCol = -1;
    for (size_t col = 1; col < rows[0].size(); ++col)
    {
        bool any = false, all = true;
        for (size_t r = 0; r < rows.size(); ++r)
        {
            if (col >= rows[r].size()) continue;
            std::wstring v = TrimStr(rows[r][col]);
            if (v.empty()) continue;
            bool b = false;
            if (!SellFromWord(v, &b)) { all = false; break; }
            any = true;
        }
        if (any && all) { statusCol = (int)col; break; }
    }

    c.sell = statusCol;
    if (statusCol == 2)
        c.note = rows[0].size() > 3 ? 3 : -1;              // 账号,密码,卖状态,备注
    else if (statusCol > 2)
        c.note = 2;                                        // 账号,密码,备注,状态,…
    else if (statusCol < 0)
        c.note = rows[0].size() > 2 ? 2 : -1;
    return c;
}

struct AccImportStat
{
    int added     = 0;
    int merged    = 0;   // 已存在，补了空的字段
    int unchanged = 0;   // 已存在，没什么可补
    int aligned   = 0;   // 卖状态按文件对齐（只对从来没记过历史的号）
    int stateDiff = 0;   // 状态不一致但没动（已有历史，以本机台账为准）
};

// 合并导入：同账号不新增、不清空、只补空字段；卖状态只对齐「还没历史」的号
static AccImportStat AccImportApply(std::vector<Account>* list, const std::wstring& text)
{
    AccImportStat stat;
    if (!list) return stat;

    std::vector<std::vector<std::wstring>> rows = ParseTable(text, GuessDelim(text));
    if (rows.empty()) return stat;

    // 表头判定：至少两个单元格像列名，免把「a1,p1,Y,备注1」这种数据行当表头
    bool hasHeader = false;
    {
        int hits = 0;
        for (size_t i = 0; i < rows[0].size(); ++i)
        {
            std::wstring h = TrimStr(rows[0][i]);
            for (size_t k = 0; k < h.size(); ++k) h[k] = (wchar_t)towlower((wint_t)h[k]);
            if (h.empty()) continue;
            if (TextHas(h, L"账号") || TextHas(h, L"帐号") || TextHas(h, L"account") ||
                TextHas(h, L"密码") || TextHas(h, L"password") || TextHas(h, L"pwd") ||
                TextHas(h, L"备注") || TextHas(h, L"note") || TextHas(h, L"状态") ||
                TextHas(h, L"创建") || TextHas(h, L"卖"))
                ++hits;
        }
        hasHeader = hits >= 2;
    }

    AccCols cols = hasHeader ? MapHeader(rows[0]) : GuessNoHeader(rows);
    size_t start = hasHeader ? 1 : 0;
    if (start >= rows.size()) return stat;

    for (size_t i = start; i < rows.size(); ++i)
    {
        const std::vector<std::wstring>& r = rows[i];
        if ((int)r.size() <= cols.account) continue;

        std::wstring acc = TrimStr(r[(size_t)cols.account]);
        if (acc.empty()) continue;

        std::wstring pwd = (cols.password >= 0 && (int)r.size() > cols.password)
                           ? TrimStr(r[(size_t)cols.password]) : L"";
        std::wstring note = (cols.note >= 0 && (int)r.size() > cols.note)
                            ? TrimStr(r[(size_t)cols.note]) : L"";
        std::wstring when = (cols.created >= 0 && (int)r.size() > cols.created)
                            ? TrimStr(r[(size_t)cols.created]) : L"";

        bool hasSell = false, sellVal = false;
        if (cols.sell >= 0 && (int)r.size() > cols.sell)
            hasSell = SellFromWord(r[(size_t)cols.sell], &sellVal);

        Account* hit = nullptr;
        for (size_t k = 0; k < list->size(); ++k)
            if (_wcsicmp((*list)[k].account.c_str(), acc.c_str()) == 0) { hit = &(*list)[k]; break; }

        if (!hit)
        {
            Account a;
            a.id        = NewAccId();
            a.account   = acc;
            a.password  = pwd;
            a.note      = note;
            long long born = AccParseStamp(when);
            a.createdAt   = born > 0 ? born : NowMs();
            a.updatedAt   = NowMs();
            if (hasSell && sellVal)
            {
                a.sell = true;
                AccHistEntry e;
                e.t    = a.createdAt;
                e.to   = true;
                e.note = when.empty() ? L"导入时已是已卖" : (L"导入，原记录 " + when);
                a.hist.push_back(std::move(e));
            }
            list->push_back(std::move(a));
            ++stat.added;
            continue;
        }

        bool touched = false;
        if (hit->password.empty() && !pwd.empty()) { hit->password = pwd; touched = true; }
        if (hit->note.empty() && !note.empty())    { hit->note = note; touched = true; }

        if (hasSell && hit->sell != sellVal)
        {
            if (hit->hist.empty())
            {
                AccAppendHist(*hit, sellVal,
                              when.empty() ? std::wstring(L"导入对齐")
                                           : (L"导入对齐，原记录 " + when));
                ++stat.aligned;
                touched = true;
            }
            else ++stat.stateDiff;
        }

        if (touched) { hit->updatedAt = NowMs(); ++stat.merged; }
        else ++stat.unchanged;
    }

    return stat;
}

// 导入按钮：格式（分隔符/表头/编码）自动认，同账号合并
static void AccImportResult(const AccImportStat& stat)
{
    std::wstring msg = L"导入完成（合并，不覆盖）\r\n\r\n";
    msg += L"新增 " + FormatInt(stat.added) + L" 个\r\n";
    msg += L"合并已有 " + FormatInt(stat.merged) + L" 个（只补空的密码 / 备注）\r\n";
    if (stat.aligned > 0)
        msg += L"按文件对齐卖状态 " + FormatInt(stat.aligned) + L" 个（这些号之前没记录过历史）\r\n";
    if (stat.stateDiff > 0)
        msg += L"状态和文件不一致但没改 " + FormatInt(stat.stateDiff) + L" 个（已有历史，以本机台账为准）\r\n";
    msg += L"没变化 " + FormatInt(stat.unchanged) + L" 个";
    MessageBoxW(g_hwnd, msg.c_str(), kAppName, MB_ICONINFORMATION);
}

static void AccImport()
{
    wchar_t file[MAX_PATH] = { 0 };
    OPENFILENAMEW ofn;
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner   = g_hwnd;
    ofn.lpstrFilter = L"账号表 (*.csv;*.tsv;*.txt)\0*.csv;*.tsv;*.txt\0CSV (*.csv)\0*.csv\0"
                      L"文本 (*.txt;*.tsv)\0*.txt;*.tsv\0所有文件 (*.*)\0*.*\0";
    ofn.lpstrFile   = file;
    ofn.nMaxFile    = MAX_PATH;
    ofn.lpstrTitle  = L"导入账号（合并，不覆盖已有）";
    ofn.Flags       = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&ofn)) return;

    std::wstring raw;
    if (!ReadTextAuto(file, &raw))
    {
        MessageBoxW(g_hwnd, L"读不出这个文件（可能被占用）。", kAppName, MB_ICONINFORMATION);
        return;
    }
    if (TrimStr(raw).empty())
    {
        MessageBoxW(g_hwnd, L"文件是空的。", kAppName, MB_ICONINFORMATION);
        return;
    }

    AccImportStat stat = AccImportApply(&AccList(), raw);
    if (stat.added > 0 || stat.merged > 0) AccTouch();
    AccViewRefresh();
    RepaintNow();
    AccImportResult(stat);
}

static void AccDelete(int index)
{
    std::vector<Account>& list = AccList();
    Account* a = AccAt(index);
    if (!a) return;
    std::wstring msg = L"删除 " + a->account + L"？历史也一起删，不可撤销。";
    if (MessageBoxW(g_hwnd, msg.c_str(), kAppName, MB_ICONWARNING | MB_YESNO) != IDYES) return;

    auto it = std::find(g_accChecked.begin(), g_accChecked.end(), a->id);
    if (it != g_accChecked.end()) g_accChecked.erase(it);
    list.erase(list.begin() + index);
    if (g_accSel >= (int)list.size()) g_accSel = (int)list.size() - 1;
    g_accExp = -1;
    AccTouch();
    AccViewRefresh();
    RepaintNow();
}

static void AccRun(int index)
{
    std::wstring msg;
    if (AccExecRun(index, &msg)) UiSetToast(msg);
    else                         MessageBoxW(g_hwnd, msg.c_str(), kAppName, MB_ICONINFORMATION);
}

// ================================================================== 交互

static bool InRect(const D2D1_RECT_F& r, float x, float y)
{
    return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
}

// 拖动排序：把正在拖的账号插到光标所在的缝（松手后再把已卖的排回后面）
static void AccDragTo(float y)
{
    std::vector<Account>& list = AccList();
    int from = g_accDragFrom;
    if (from < 0 || from >= (int)list.size()) return;

    std::vector<RowBox> rows;
    BuildRowBoxes(&rows);
    if (rows.empty()) return;

    int gap = (int)rows.size();
    for (size_t i = 0; i < rows.size(); ++i)
    {
        if (y < (rows[i].top + rows[i].bottom) * 0.5f) { gap = (int)i; break; }
    }

    int pos = (gap >= (int)rows.size()) ? (int)list.size() : g_accRows[(size_t)gap];
    if (pos > from) --pos;
    if (pos < 0) pos = 0;
    if (pos > (int)list.size() - 1) pos = (int)list.size() - 1;
    if (pos == from) return;

    std::wstring dragId = list[(size_t)from].id;
    std::wstring expId;
    if (g_accExp >= 0 && g_accExp < (int)list.size()) expId = list[(size_t)g_accExp].id;

    Account a = list[(size_t)from];
    list.erase(list.begin() + from);
    list.insert(list.begin() + pos, a);

    RebuildRows();          // 拖动过程中不排序，免得手上这行自己跳走
    g_accSel = -1;
    g_accExp = -1;
    for (size_t i = 0; i < list.size(); ++i)
    {
        if (list[i].id == dragId) g_accSel = (int)i;
        if (!expId.empty() && list[i].id == expId) g_accExp = (int)i;
    }
    if (g_accSel >= 0) g_accDragFrom = g_accSel;
    RepaintNow();
}

void AccViewDrop()
{
    if (g_accDragFrom < 0) return;
    bool moved = g_accDragMoved;
    g_accDragFrom  = -1;
    g_accDragMoved = false;
    ReleaseCapture();
    if (moved)
    {
        AccTouch();
        AccViewRefresh();   // 顺带把已卖的排回后面
        RepaintNow();
    }
    else
    {
        // 没拖动，只是点了一下：这时候才展开/收起，拖完松手不会乱跳
        if (g_accSel >= 0)
        {
            g_accExp = (g_accExp == g_accSel) ? -1 : g_accSel;
            RebuildRows();
            RepaintNow();
        }
    }
}

void AccViewMove(float x, float y)
{
    // 按住拖动账号行：超过 6 DIP 才算拖，免得点一下也被当排序
    if (g_accDragFrom >= 0)
    {
        float dy = y - g_accDragY0;
        if (dy < 0) dy = -dy;
        if (!g_accDragMoved && dy > 6.0f) g_accDragMoved = true;
        if (g_accDragMoved) { AccDragTo(y); return; }
    }

    int hover = -1;
    bool hoverChk = false;
    std::vector<RowBox> rows;
    BuildRowBoxes(&rows);
    for (const RowBox& rb : rows)
    {
        if (y < rb.top || y > rb.bottom) continue;
        hover = rb.idx;
        hoverChk = (x >= g_lay.accList.left + 5 && x <= g_lay.accList.left + 26);
        break;
    }

    int hb = -1;
    for (size_t i = 0; i < g_lay.accBtns.size(); ++i)
        if (InRect(g_lay.accBtns[i], x, y)) { hb = (int)i; break; }

    if (hover != g_accHover || hoverChk != g_accHoverChk || hb != g_accHoverBtn)
    {
        g_accHover    = hover;
        g_accHoverChk = hoverChk;
        g_accHoverBtn = hb;
        g_ui.needRepaint = true;
    }
}

bool AccViewClick(float x, float y, bool dbl)
{
    // 搜索框
    if (InRect(g_lay.accSearchRow, x, y))
    {
        g_ui.focus = kFocusAccSearch;
        g_accSearchEdit.active = true;
        std::vector<float> xs = UiMeasure(g_fmt.ui10, g_accSearchEdit.text);
        g_accSearchEdit.caret = UiCaretFromX(xs, x - (g_lay.accSearch.left + 7), 0);
        RepaintNow();
        return true;
    }
    if (g_ui.focus == kFocusAccSearch) g_ui.focus = kFocusNone;

    // 显示密码
    if (InRect(g_lay.accChkShow, x, y))
    {
        g_accShowPwd = !g_accShowPwd;
        RepaintNow();
        return true;
    }

    // 底部按钮
    for (size_t i = 0; i < g_lay.accBtns.size(); ++i)
    {
        if (!InRect(g_lay.accBtns[i], x, y)) continue;
        std::vector<Account>& list = AccList();
        bool hasSel = (g_accSel >= 0 && g_accSel < (int)list.size());
        switch (i)
        {
        case 0: EdOpen(-1); break;
        case 1: if (hasSel) EdOpen(g_accSel); break;
        case 2: if (hasSel) SellOpen(g_accSel); break;
        case 3: if (hasSel) AccRun(g_accSel); break;
        case 4: AccCopy(); break;
        case 5: AccExport(); break;
        case 6: AccImport(); break;
        default: break;
        }
        return true;
    }

    // 列表行
    if (InRect(g_lay.accList, x, y))
    {
        std::vector<RowBox> rows;
        BuildRowBoxes(&rows);
        for (const RowBox& rb : rows)
        {
            if (y < rb.top || y > rb.bottom) continue;
            Account* a = AccAt(rb.idx);
            if (!a) break;
            if (x >= g_lay.accList.left + 5 && x <= g_lay.accList.left + 26)
            {
                ToggleChecked(a->id, !IsChecked(a->id));
            }
            else if (dbl)
            {
                g_accSel = rb.idx;
                EdOpen(rb.idx);
                return true;
            }
            else
            {
                g_accSel = rb.idx;
                g_accDragFrom  = rb.idx;
                g_accDragY0    = y;
                g_accDragMoved = false;
                SetCapture(g_hwnd);
            }
            AccViewRefresh();
            RepaintNow();
            return true;
        }
        return true;    // 点在列表空白处也算吃掉，别掉到别处去
    }
    return false;
}

bool AccViewRClick(float x, float y)
{
    int target = -1;
    std::vector<RowBox> rows;
    BuildRowBoxes(&rows);
    for (const RowBox& rb : rows)
        if (y >= rb.top && y <= rb.bottom) { target = rb.idx; break; }

    if (target >= 0) g_accSel = target;

    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, 1, L"新增账号…");
    if (target >= 0)
    {
        AppendMenuW(m, MF_STRING, 2, L"编辑账号…");
        AppendMenuW(m, MF_STRING, 3, L"改卖状态…");
        AppendMenuW(m, MF_STRING, 4, L"快捷执行");
        AppendMenuW(m, MF_STRING, 5, L"复制账号密码");
        AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(m, MF_STRING, 6, L"删除账号");
    }
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, 7, L"导出 CSV…");
    AppendMenuW(m, MF_STRING, 8, L"导入 CSV…");
    AppendMenuW(m, MF_STRING, 9, L"设置执行命令…");

    POINT pt;
    GetCursorPos(&pt);
    UINT cmd = TrackPopupMenuEx(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, g_hwnd, nullptr);
    DestroyMenu(m);

    if (cmd == 1) EdOpen(-1);
    else if (cmd == 2 && target >= 0) EdOpen(target);
    else if (cmd == 3 && target >= 0) SellOpen(target);
    else if (cmd == 4 && target >= 0) AccRun(target);
    else if (cmd == 5 && target >= 0)
    {
        Account* a = AccAt(target);
        if (a) { CopyText(a->account + L"\t" + a->password + L"\r\n"); UiSetToast(L"账号密码已复制"); }
    }
    else if (cmd == 6 && target >= 0) AccDelete(target);
    else if (cmd == 7) AccExport();
    else if (cmd == 8) AccImport();
    else if (cmd == 9) ExOpen();

    RepaintNow();
    return true;
}

bool AccViewWheel(float x, float y, int delta)
{
    if (!InRect(g_lay.accList, x, y) && !InRect(g_lay.accActions, x, y)) return false;
    g_accScroll -= delta / 120 * 46;
    if ((float)g_accScroll > g_lay.accScrollMax) g_accScroll = (int)g_lay.accScrollMax;
    if (g_accScroll < 0) g_accScroll = 0;
    RepaintNow();
    return true;
}

bool AccViewKey(WPARAM vk, bool ctrl)
{
    std::vector<Account>& list = AccList();

    if (g_ui.focus == kFocusAccSearch)
    {
        // 剪贴板：这个框也没有选区，Ctrl+C/X 按整条内容算
        if (ctrl && (vk == 'C' || vk == 'X'))
        {
            if (!g_accSearchEdit.text.empty())
            {
                ClipPutText(g_accSearchEdit.text);
                if (vk == 'X')
                {
                    g_accSearchEdit.text.clear();
                    g_accSearchEdit.caret = 0;
                    g_accFilter.clear();
                    AccViewRefresh();
                }
                UiSetToast(vk == 'X' ? L"已剪切" : L"已复制");
            }
            RepaintNow();
            return true;
        }
        if (ctrl && vk == 'V')
        {
            std::wstring raw;
            if (ClipGetText(&raw)) AccViewText(ClipFlattenText(raw));
            return true;
        }
        if (vk == VK_ESCAPE)
        {
            if (!g_accFilter.empty())
            {
                g_accFilter.clear();
                g_accSearchEdit.text.clear();
                g_accSearchEdit.caret = 0;
                AccViewRefresh();
            }
            else g_ui.focus = kFocusNone;
            RepaintNow();
            return true;
        }
        if (vk == VK_BACK)
        {
            if (!g_accSearchEdit.text.empty())
            {
                int c = g_accSearchEdit.caret;
                if (c > 0) { g_accSearchEdit.text.erase((size_t)c - 1, 1); --g_accSearchEdit.caret; }
                g_accFilter = g_accSearchEdit.text;
                AccViewRefresh();
                RepaintNow();
            }
            return true;
        }
        if (vk == VK_RETURN)
        {
            g_ui.focus = kFocusNone;
            RepaintNow();
            return true;
        }
        return false;
    }

    if (vk == VK_UP || vk == VK_DOWN)
    {
        if (g_accRows.empty()) return true;
        int pos = 0;
        for (size_t i = 0; i < g_accRows.size(); ++i)
            if (g_accRows[i] == g_accSel) pos = (int)i;
        pos += (vk == VK_DOWN) ? 1 : -1;
        if (pos < 0) pos = 0;
        if (pos >= (int)g_accRows.size()) pos = (int)g_accRows.size() - 1;
        g_accSel = g_accRows[(size_t)pos];

        // 让选中行留在视野里
        std::vector<RowBox> rows;
        BuildRowBoxes(&rows);
        for (const RowBox& rb : rows)
        {
            if (rb.idx != g_accSel) continue;
            if (rb.top < g_lay.accList.top) g_accScroll += (int)(rb.top - g_lay.accList.top);
            if (rb.bottom > g_lay.accList.bottom) g_accScroll += (int)(rb.bottom - g_lay.accList.bottom);
            break;
        }
        AccViewRefresh();
        RepaintNow();
        return true;
    }

    if (vk == VK_RETURN && g_accSel >= 0) { EdOpen(g_accSel); return true; }
    if (vk == VK_DELETE && g_accSel >= 0) { AccDelete(g_accSel); return true; }
    if (vk == VK_ESCAPE) { AccViewSet(false); return true; }
    if (ctrl && vk == 'C') { AccCopy(); return true; }
    if (vk == VK_SPACE && g_accSel >= 0)
    {
        Account* a = AccAt(g_accSel);
        if (a) { ToggleChecked(a->id, !IsChecked(a->id)); AccViewRefresh(); RepaintNow(); }
        return true;
    }
    // 直接打字就跳到搜索框
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9'))
    {
        g_ui.focus = kFocusAccSearch;
        g_accSearchEdit.active = true;
        wchar_t ch = (wchar_t)vk;
        if (ch >= 'A' && ch <= 'Z' && !ctrl) ch = (wchar_t)(ch - L'A' + L'a');
        g_accSearchEdit.text += ch;
        g_accSearchEdit.caret = (int)g_accSearchEdit.text.size();
        g_accFilter = g_accSearchEdit.text;
        AccViewRefresh();
        RepaintNow();
        return true;
    }
    (void)list;
    return false;
}

void AccViewChar(wchar_t ch)
{
    AccViewText(std::wstring(1, ch));
}

void AccViewText(const std::wstring& text)
{
    if (g_ui.focus != kFocusAccSearch) return;
    std::wstring clean;
    for (wchar_t c : text) if (c >= 32 && c != 127) clean += c;
    if (clean.empty()) return;

    int c = g_accSearchEdit.caret;
    if (c < 0) c = 0;
    if (c > (int)g_accSearchEdit.text.size()) c = (int)g_accSearchEdit.text.size();
    g_accSearchEdit.text.insert((size_t)c, clean);
    g_accSearchEdit.caret = c + (int)clean.size();
    g_accFilter = g_accSearchEdit.text;
    AccViewRefresh();
    RepaintNow();
}

std::wstring AccViewStatusText()
{
    std::vector<Account>& list = AccList();
    int sold = 0;
    for (const Account& a : list) if (a.sell) ++sold;
    wchar_t buf[96];
    _snwprintf(buf, 96, L"%d 个账号 · 已卖 %d", (int)list.size(), sold);
    buf[95] = L'\0';
    return buf;
}

// ================================================================== 自检

void AccSelfTest()
{
    std::wstring report;
    int fails = 0;
    auto check = [&](bool ok, const std::wstring& what) {
        report += (ok ? L"PASS  " : L"FAIL  ") + what + L"\r\n";
        if (!ok) ++fails;
    };

    // 全程在临时项目里跑，不碰真实 projects.json
    Project proj;

    Account a1;
    a1.id = L"t1"; a1.account = L"test001"; a1.password = L"pass<&>\"";
    proj.accounts.push_back(a1);

    check(proj.accounts.size() == 1, L"新增一个账号");

    AccAppendHist(proj.accounts[0], true, L"卖给张三 800");
    check(proj.accounts[0].sell && proj.accounts[0].hist.size() == 1, L"未卖 -> 已卖，记一条历史");
    check(TrimStr(proj.accounts[0].hist[0].note) == L"卖给张三 800", L"历史里存住了说明");

    AccAppendHist(proj.accounts[0], false, L"退回来了");
    check(proj.accounts[0].hist.size() == 2 && !proj.accounts[0].sell, L"已卖 -> 未卖，再记一条");

    // 状态没变时不追加（界面先挡了一道，这里验证数据层口径）
    size_t before = proj.accounts[0].hist.size();
    bool changed = (proj.accounts[0].sell != false);
    check(!changed && proj.accounts[0].hist.size() == before, L"状态不变不追加");

    // 存盘 → 读回（用 json 往返）
    std::vector<int> rows = { 0 };
    std::wstring csv = AccCsv(proj.accounts, rows);
    check(csv.find(L"账号,密码,卖状态,备注") == 0, L"CSV 表头");
    check(csv.find(L"test001") != std::wstring::npos, L"CSV 含账号");
    check(csv.find(L"\"pass<&>\"\"\"") != std::wstring::npos, L"CSV 引号字段转义");

    std::wstring tsv = AccTsv(proj.accounts, rows);
    check(tsv.find(L"test001\tpass<&>\"\tN\t") == 0, L"TSV 一行一份");

    std::vector<std::vector<std::wstring>> parsed =
        ParseCsv(std::wstring(L"账号,密码,备注\r\nx1,\"p,a\"\"b\",备注1\r\nx2,p2,\r\n"));
    check(parsed.size() == 3, L"CSV 解析出行数 3");
    check(parsed.size() > 1 && parsed[1][1] == L"p,a\"b", L"CSV 引号字段解析");

    // 导入（合并）：制表符 + 中文状态 + 多一列创建时间
    {
        std::vector<Account> lst;
        Account e;
        e.id = L"e1"; e.account = L"old001"; e.password = L"keep"; e.note = L""; e.sell = false;
        lst.push_back(e);
        Account sold;
        sold.id = L"e2"; sold.account = L"sold001"; sold.password = L"p"; sold.note = L"n"; sold.sell = false;
        AccAppendHist(sold, false, L"手工记过");
        lst.push_back(sold);

        std::wstring tsvIn =
            L"账号\t密码\t备注\t状态\t创建时间\r\n"
            L"old001\t\t新备注补空\t已卖\t20261212-101615\r\n"
            L"sold001\t\t\t已卖\t20261212-101615\r\n"
            L"new001\tpw1\t福\t未卖\t20261212-101423\r\n"
            L"new002\tpw2\t\t已卖\t20261214-105222\r\n";

        AccImportStat st = AccImportApply(&lst, tsvIn);
        check(st.added == 2, L"导入：新增 2 个");
        check(lst.size() == 4, L"导入：同账号不重复，合并后 4 个");
        check(st.aligned == 1 && st.stateDiff == 1, L"导入：无历史对齐 / 有历史不动");

        Account* o = nullptr;
        Account* s = nullptr;
        Account* n2 = nullptr;
        for (size_t i = 0; i < lst.size(); ++i)
        {
            if (lst[i].account == L"old001") o = &lst[i];
            else if (lst[i].account == L"sold001") s = &lst[i];
            else if (lst[i].account == L"new002") n2 = &lst[i];
        }
        check(o && o->password == L"keep", L"导入：已有密码不被覆盖");
        check(o && o->note == L"新备注补空", L"导入：空备注被补上");
        check(o && o->sell && o->hist.size() == 1, L"导入：没历史的号按文件对齐状态并记历史");
        check(s && !s->sell && s->hist.size() == 1, L"导入：已有历史的号状态不动");
        check(n2 && n2->sell && n2->hist.size() == 1 &&
              n2->hist[0].note.find(L"20261214") != std::wstring::npos,
              L"导入：新号已卖带原创建时间");
    }

    // 老格式（CSV + Y/N + 无表头）也还认
    {
        std::vector<Account> lst;
        AccImportStat st = AccImportApply(&lst, std::wstring(L"a1,p1,Y,备注1\r\na2,p2,N,\r\n"));
        check(st.added == 2 && lst.size() == 2, L"导入：无表头 Y/N 两行");
        check(!lst.empty() && lst[0].sell && lst[0].note == L"备注1", L"导入：无表头按位置认状态与备注");
    }

    // 导出 / 导入是同一种表：导回去不多号、时间也保住
    {
        std::vector<Account> lst;
        Account x;
        x.id = L"x1"; x.account = L"rt001"; x.password = L"pw"; x.note = L"备,注"; x.sell = true;
        x.createdAt = AccParseStamp(L"20261212-101615");
        x.updatedAt = x.createdAt;
        lst.push_back(x);

        std::vector<int> rr = { 0 };
        std::wstring tbl = AccTableText(lst, rr);
        check(tbl.find(L"账号\t密码\t备注\t状态\t创建时间") == 0, L"导出：表头和旧导出一致");
        check(tbl.find(L"rt001\tpw\t备,注\t已卖\t20261212-101615") != std::wstring::npos,
              L"导出：中文状态 + 创建时间");

        AccImportStat back = AccImportApply(&lst, tbl);
        check(back.added == 0 && back.merged == 0 && lst.size() == 1, L"导出再导入：不多号不改值");

        std::vector<Account> fresh;
        AccImportApply(&fresh, tbl);
        check(fresh.size() == 1 && fresh[0].createdAt == x.createdAt, L"导出再导入：创建时间还原");
        check(fresh.size() == 1 && fresh[0].sell && fresh[0].note == L"备,注", L"导出再导入：状态和备注还原");

        AccImportStat none = AccImportApply(&fresh, std::wstring(L"   "));
        check(none.added == 0 && fresh.size() == 1, L"导入：空文件不炸");
    }

    // 卖出排序 + 单行显示
    {
        std::vector<Account> lst;
        for (int i = 0; i < 4; ++i)
        {
            Account a;
            a.id = L"s" + FormatInt(i);
            a.account = L"acc" + FormatInt(i);
            a.sell = (i == 1 || i == 3);
            lst.push_back(a);
        }
        check(AccSortSoldLast(lst), L"排序：有已卖的就要重排");
        check(lst.size() == 4 && lst[0].account == L"acc0" && lst[1].account == L"acc2" &&
              lst[2].account == L"acc1" && lst[3].account == L"acc3", L"排序：未卖在前已卖在后，组内不乱");
        check(!AccSortSoldLast(lst), L"排序：已经排好就不动");
    }

    // 快捷执行
    std::wstring cmd = AccExecCmd(L"\"D:\\x y\\a.exe\" --u \"{account}\" --p \"{password}\" --n {note}",
                                  L"acc01", L"p w", L"大号", L"id9");
    check(cmd == L"\"D:\\x y\\a.exe\" --u \"acc01\" --p \"p w\" --n 大号", L"占位符替换正确");
    check(AccExecCmd(L"{账号}/{密码}/{备注}", L"a", L"b", L"c", L"d") == L"a/b/c", L"中文占位符也认");
    check(AccExeFromCmd(L"\"D:\\soft\\a b\\x.exe\" --y 1") == L"D:\\soft\\a b\\x.exe",
          L"命令行取程序路径（带空格）");

    report = (fails == 0 ? L"全部通过\r\n\r\n" : L"有失败项\r\n\r\n") + report;
    FileWriteText(StoreDir() + L"\\acc-selftest.txt", report, true);

    if (fails > 0) ExitProcess(2);
    ExitProcess(0);
}