// 阿三信息（AsanInfo）- 账号管理
// 一个账号 = 账号 + 密码 + 备注 + 卖状态（Y/N）。
// 卖状态每变一次追加一条历史（时间 + 变更后状态 + 说明），历史只追加不改写，
// 存在 data\accounts.json 里。点列表某一行，右侧就是它的历史和资料。
// 快捷执行不自己爬窗口：跑一行命令（ini 的 ExecCmd），命令里用 {account} {password}
// 占位，执行时换成选中账号的值。默认模板指向 jzauto 的
// 「机战账号队列.exe --login 账号 密码 等待秒数」，登录过程仍归 jzauto 管。
#include "common.h"
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <uxtheme.h>
#include <algorithm>
#include <cstdio>

#pragma comment(lib, "comctl32.lib")

// ------------------------------------------------------------------ 数据
static std::vector<Account> g_accs;
static const wchar_t* kAccClass      = L"AsanInfoAccounts";
static const wchar_t* kAccEditClass  = L"AsanInfoAccEdit";
static const wchar_t* kAccSellClass  = L"AsanInfoAccSell";

std::wstring AccFilePath()
{
    return StoreDir() + L"\\accounts.json";
}

// 状态栏只显示最后两级（data\accounts.json），全路径太长会把右边挤没了
static std::wstring AccShortPath()
{
    std::wstring fp = AccFilePath();
    size_t p1 = fp.find_last_of(L'\\');
    if (p1 == std::wstring::npos) return fp;
    if (p1 == 0) return fp.substr(1);
    size_t p2 = fp.find_last_of(L'\\', p1 - 1);
    return (p2 == std::wstring::npos) ? fp : fp.substr(p2 + 1);
}

std::vector<Account>& AccList()
{
    return g_accs;
}

static std::wstring NewAccId()
{
    static unsigned seq = 0;
    wchar_t buf[64];
    _snwprintf(buf, 64, L"a_%llx%x", (unsigned long long)GetTickCount64(), ++seq);
    buf[63] = L'\0';
    return buf;
}

// 2026-12-14 10:21
static std::wstring AccStamp(long long ms)
{
    if (ms <= 0) return L"";
    FILETIME ft;
    ULARGE_INTEGER u;
    u.QuadPart = (ULONGLONG)(ms + 11644473600000ll) * 10000ull;
    ft.dwLowDateTime  = u.LowPart;
    ft.dwHighDateTime = u.HighPart;
    FILETIME local;
    FileTimeToLocalFileTime(&ft, &local);
    SYSTEMTIME st;
    FileTimeToSystemTime(&local, &st);

    wchar_t buf[64];
    _snwprintf(buf, 64, L"%04d-%02d-%02d %02d:%02d",
               st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
    buf[63] = L'\0';
    return buf;
}

// 12-14 10:21，列表列用，短
static std::wstring AccStampShort(long long ms)
{
    std::wstring s = AccStamp(ms);
    if (s.size() == 16) return s.substr(5);
    return s;
}

static const wchar_t* SellText(bool sell)
{
    return sell ? L"Y" : L"N";
}

static std::wstring SellWord(bool sell)
{
    return sell ? L"已卖（Y）" : L"未卖（N）";
}

// ------------------------------------------------------------------ 读
void AccLoad()
{
    g_accs.clear();

    std::wstring raw;
    if (!FileReadText(AccFilePath(), &raw)) return;

    JsonValue root;
    if (!JsonParse(raw, &root) || root.type != JsonValue::Obj) return;

    const JsonValue* arr = root.Get(L"accounts");
    if (!arr || arr->type != JsonValue::Arr) return;

    for (size_t i = 0; i < arr->arr.size(); ++i)
    {
        const JsonValue& v = arr->arr[i];
        if (v.type != JsonValue::Obj) continue;

        Account a;
        const JsonValue* f = nullptr;
        if ((f = v.Get(L"id")) && f->type == JsonValue::Str)        a.id = f->str;
        if ((f = v.Get(L"account")) && f->type == JsonValue::Str)   a.account = f->str;
        if ((f = v.Get(L"password")) && f->type == JsonValue::Str)  a.password = f->str;
        if ((f = v.Get(L"note")) && f->type == JsonValue::Str)      a.note = f->str;
        if ((f = v.Get(L"sell")) && f->type == JsonValue::Bool)     a.sell = f->b;
        if ((f = v.Get(L"updatedAt")) && f->type == JsonValue::Num) a.updatedAt = (long long)f->num;
        if (a.id.empty()) a.id = NewAccId();

        if ((f = v.Get(L"hist")) && f->type == JsonValue::Arr)
        {
            for (size_t k = 0; k < f->arr.size(); ++k)
            {
                const JsonValue& h = f->arr[k];
                if (h.type != JsonValue::Obj) continue;
                AccHistEntry e;
                const JsonValue* g = nullptr;
                if ((g = h.Get(L"t")) && g->type == JsonValue::Num)    e.t = (long long)g->num;
                if ((g = h.Get(L"to")) && g->type == JsonValue::Bool)  e.to = g->b;
                if ((g = h.Get(L"note")) && g->type == JsonValue::Str) e.note = g->str;
                a.hist.push_back(std::move(e));
            }
        }
        g_accs.push_back(std::move(a));
    }
}

// ------------------------------------------------------------------ 写
void AccSaveNow()
{
    std::wstring out;
    out.reserve(4096);
    out += L"{\n  \"version\": 1,\n  \"accounts\": [\n";

    for (size_t i = 0; i < g_accs.size(); ++i)
    {
        const Account& a = g_accs[i];
        out += L"    {\n";
        out += L"      \"id\": \"" + JsonEscape(a.id) + L"\",\n";
        out += L"      \"account\": \"" + JsonEscape(a.account) + L"\",\n";
        out += L"      \"password\": \"" + JsonEscape(a.password) + L"\",\n";
        out += L"      \"note\": \"" + JsonEscape(a.note) + L"\",\n";
        out += std::wstring(L"      \"sell\": ") + (a.sell ? L"true" : L"false") + L",\n";
        out += L"      \"updatedAt\": " + FormatInt(a.updatedAt) + L",\n";
        out += L"      \"hist\": [";

        for (size_t k = 0; k < a.hist.size(); ++k)
        {
            const AccHistEntry& h = a.hist[k];
            out += L"\n        { \"t\": " + FormatInt(h.t) +
                   L", \"to\": " + (h.to ? L"true" : L"false") +
                   L", \"note\": \"" + JsonEscape(h.note) + L"\" }";
            if (k + 1 < a.hist.size()) out += L",";
        }
        if (!a.hist.empty()) out += L"\n      ";
        out += L"]\n";
        out += L"    }";
        if (i + 1 < g_accs.size()) out += L",";
        out += L"\n";
    }

    out += L"  ]\n}\n";
    FileWriteText(AccFilePath(), out, false);
}

// ------------------------------------------------------------------ 增删改
static Account* AccAt(int i)
{
    if (i < 0 || i >= (int)g_accs.size()) return nullptr;
    return &g_accs[(size_t)i];
}

static int AccIndexOfId(const std::wstring& id)
{
    for (size_t i = 0; i < g_accs.size(); ++i)
        if (g_accs[i].id == id) return (int)i;
    return -1;
}

// 追加一条状态历史（状态真变了才记）
static bool AccAppendHist(Account& a, bool to, const std::wstring& note)
{
    if (a.sell == to) return false;

    AccHistEntry e;
    e.t    = NowMs();
    e.to   = to;
    e.note = note;
    a.hist.push_back(e);
    a.sell      = to;
    a.updatedAt = e.t;
    return true;
}

// ------------------------------------------------------------------ CSV
static std::wstring CsvField(const std::wstring& s)
{
    bool need = false;
    for (wchar_t c : s)
    {
        if (c == L',' || c == L'"' || c == L'\n' || c == L'\r') { need = true; break; }
    }
    if (!need) return s;

    std::wstring out = L"\"";
    for (wchar_t c : s)
    {
        if (c == L'"') out += L"\"\"";
        else           out += c;
    }
    out += L"\"";
    return out;
}

// 勾选（或选中）的账号导成 CSV 文本
static std::wstring AccCsv(const std::vector<int>& idx)
{
    std::wstring out = L"账号,密码,卖状态,备注\r\n";
    for (int i : idx)
    {
        Account* a = AccAt(i);
        if (!a) continue;
        out += CsvField(a->account) + L"," + CsvField(a->password) + L"," +
               SellText(a->sell) + L"," + CsvField(a->note) + L"\r\n";
    }
    return out;
}

// 不导 CSV，给人看的一行一份（制表符分隔，贴 Excel 也是分列的）
static std::wstring AccTsv(const std::vector<int>& idx)
{
    std::wstring out;
    for (int i : idx)
    {
        Account* a = AccAt(i);
        if (!a) continue;
        out += a->account + L"\t" + a->password + L"\t" + SellText(a->sell) + L"\t" + a->note + L"\r\n";
    }
    return out;
}

// CSV 拆行拆列（支持 "..." 引号，字段里的逗号、双写引号都能过）
static std::vector<std::vector<std::wstring>> ParseCsv(const std::wstring& text)
{
    std::vector<std::vector<std::wstring>> rows;
    std::vector<std::wstring> row;
    std::wstring cell;
    bool inQuote = false;

    for (size_t i = 0; i < text.size(); ++i)
    {
        wchar_t c = text[i];
        if (inQuote)
        {
            if (c == L'"')
            {
                if (i + 1 < text.size() && text[i + 1] == L'"') { cell += L'"'; ++i; }
                else inQuote = false;
            }
            else cell += c;
            continue;
        }
        if (c == L'"')            { inQuote = true; continue; }
        if (c == L',')            { row.push_back(cell); cell.clear(); continue; }
        if (c == L'\r')           { continue; }
        if (c == L'\n')
        {
            row.push_back(cell);
            cell.clear();
            rows.push_back(row);
            row.clear();
            continue;
        }
        cell += c;
    }
    if (!cell.empty() || !row.empty())
    {
        row.push_back(cell);
        rows.push_back(row);
    }
    return rows;
}

// ------------------------------------------------------------------ 快捷执行
// 不自己爬游戏窗口：把一行命令交给系统跑，命令里用占位符带账号密码。
// 模板存在 ini 的 ExecCmd，例如：
//   "D:\mywork\jzauto\机战账号队列.exe" --login "{account}" "{password}" 120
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

// 没配模板就用 jzauto 的默认命令；连 jzauto 都找不到就返回空，让上层提示去设置
static std::wstring AccExecTemplate(bool* fromDefault)
{
    std::wstring t = TrimStr(g_cfg.execCmd);
    if (!t.empty()) { if (fromDefault) *fromDefault = false; return t; }

    if (fromDefault) *fromDefault = true;
    std::wstring exe = AccProbeLoginExe();
    if (exe.empty()) return L"";
    return L"\"" + exe + L"\" --login \"{account}\" \"{password}\" 120";
}

// 占位符替换：中英文写法都认，方便不看文档也能猜对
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

// 从命令行里取程序路径：用于决定工作目录（模板首段可能就是 exe）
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
    if (!a) { if (outMsg) *outMsg = L"没选中账号"; return false; }
    if (a->account.empty()) { if (outMsg) *outMsg = L"这个账号还没填账号名"; return false; }

    bool isDefault = false;
    std::wstring tpl = AccExecTemplate(&isDefault);
    if (tpl.empty())
    {
        if (outMsg)
            *outMsg = L"还没设置执行命令。点「设置执行命令…」填一行，比如：\n"
                      L"\"D:\\soft\\xx.exe\" --user {account} --pwd {password}";
        return false;
    }

    std::wstring cmd = AccExecCmd(tpl, a->account, a->password, a->note, a->id);
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(L'\0');

    // 能认出程序路径就把工作目录设到它旁边，相对路径的配置才找得到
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

    BOOL ok = CreateProcessW(nullptr, buf.data(), nullptr, nullptr, FALSE,
                             0, nullptr, workDir.empty() ? nullptr : workDir.c_str(),
                             &si, &pi);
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
        *outMsg = L"已执行 " + a->account + (name.empty() ? L"" : (L" → " + name)) +
                  (isDefault ? L"（默认 jzauto 命令）" : L"");
    return true;
}

// ------------------------------------------------------------------ 窗口状态
static HWND g_hAcc       = nullptr;
static HWND g_hList      = nullptr;
static HWND g_hInfo      = nullptr;
static HWND g_hHist      = nullptr;
static HWND g_hSearch    = nullptr;
static HWND g_hChkShow   = nullptr;
static HWND g_hBtnAdd    = nullptr;
static HWND g_hBtnEdit   = nullptr;
static HWND g_hBtnSell   = nullptr;
static HWND g_hBtnLogin  = nullptr;
static HWND g_hBtnCopy   = nullptr;
static HWND g_hBtnExport = nullptr;
static HWND g_hBtnImport = nullptr;
static HWND g_hBtnAll    = nullptr;
static HWND g_hBtnJz     = nullptr;
static HWND g_hBtnClose  = nullptr;

static HFONT  g_accFont  = nullptr;
static HFONT  g_accMono  = nullptr;
static HBRUSH g_accBg    = nullptr;
static HBRUSH g_accField = nullptr;

static bool   g_showPwd  = false;

enum {
    kIdList = 1001, kIdInfo, kIdHist, kIdSearch,
    kIdBtnAdd, kIdBtnEdit, kIdBtnSell, kIdBtnLogin,
    kIdBtnCopy, kIdBtnExport, kIdBtnImport, kIdBtnAll,
    kIdBtnJz, kIdBtnClose, kIdChkShow
};

// 列表里被勾上的账号 id（导出用）。刷新列表后按 id 还原。
static std::vector<std::wstring> g_checked;

static bool IsCheckedId(const std::wstring& id)
{
    for (const std::wstring& s : g_checked)
        if (s == id) return true;
    return false;
}

static void ToggleCheckedId(const std::wstring& id, bool on)
{
    for (size_t i = 0; i < g_checked.size(); ++i)
    {
        if (g_checked[i] == id)
        {
            if (!on) g_checked.erase(g_checked.begin() + (long)i);
            return;
        }
    }
    if (on) g_checked.push_back(id);
}

// 列表当前聚焦（蓝底那一行）的账号下标
static int FocusIndex()
{
    if (!g_hList) return -1;
    int sel = (int)SendMessageW(g_hList, LVM_GETNEXTITEM, (WPARAM)-1, LVNI_SELECTED | LVNI_FOCUSED);
    if (sel < 0) sel = (int)SendMessageW(g_hList, LVM_GETNEXTITEM, (WPARAM)-1, LVNI_SELECTED);
    return sel;
}

static bool ItemChecked(int row)
{
    if (!g_hList || row < 0) return false;
    UINT st = (UINT)SendMessageW(g_hList, LVM_GETITEMSTATE, (WPARAM)row, LVIS_STATEIMAGEMASK);
    return ((st & LVIS_STATEIMAGEMASK) >> 12) == 2;
}

// 要导出的行：优先勾选的；一个都没勾就用选中的；再没有就用当前行
static std::vector<int> TargetRows()
{
    std::vector<int> out;
    int n = g_hList ? (int)SendMessageW(g_hList, LVM_GETITEMCOUNT, 0, 0) : 0;

    for (int i = 0; i < n; ++i)
        if (ItemChecked(i)) out.push_back(i);

    if (out.empty() && g_hList)
    {
        int i = -1;
        while ((i = (int)SendMessageW(g_hList, LVM_GETNEXTITEM, (WPARAM)i, LVNI_SELECTED)) >= 0)
            out.push_back(i);
    }
    if (out.empty())
    {
        int f = FocusIndex();
        if (f >= 0) out.push_back(f);
    }
    return out;
}

// ------------------------------------------------------------------ 右侧面板
static void ShowAccountDetail(int index)
{
    if (!g_hHist) return;

    std::wstring body;
    Account* a = AccAt(index);
    if (!a)
    {
        body = L"左边点一个账号，这里显示它的资料和卖状态历史。\r\n\r\n"
               L"勾选（或选中）若干行后点「导出选中」，导出的就是那几个账号。";
        SetWindowTextW(g_hHist, body.c_str());
        return;
    }

    body += L"账号    " + a->account + L"\r\n";
    body += L"密码    " + (a->password.empty() ? std::wstring(L"（空）") : a->password) + L"\r\n";
    body += L"备注    " + (a->note.empty() ? std::wstring(L"（空）") : a->note) + L"\r\n";
    body += L"卖状态  " + SellWord(a->sell) + L"\r\n";
    body += L"\r\n";

    wchar_t line[128];
    _snwprintf(line, 128, L"状态历史 %d 条\r\n", (int)a->hist.size());
    line[127] = L'\0';
    body += line;
    body += L"--------------------------------\r\n";

    if (a->hist.empty())
    {
        body += L"还没改过卖状态。\r\n"
                L"点「改卖状态…」可以记一次变更，顺便写清楚给谁、多少钱、什么时候结。";
    }
    else
    {
        // 新的在最上面，看着方便
        for (size_t k = a->hist.size(); k-- > 0;)
        {
            const AccHistEntry& h = a->hist[k];
            body += AccStamp(h.t) + L"   " + (h.to ? L"→ 已卖(Y)" : L"→ 未卖(N)") + L"\r\n";
            if (!h.note.empty()) body += L"        " + h.note + L"\r\n";
        }
    }
    SetWindowTextW(g_hHist, body.c_str());
}

// ------------------------------------------------------------------ 列表
static void RefreshList(HWND wnd, int keepIndex)
{
    if (!g_hList) return;

    std::wstring filter = g_hSearch ? TrimStr([&]() {
        wchar_t buf[256] = { 0 };
        GetWindowTextW(g_hSearch, buf, 256);
        return std::wstring(buf);
    }()) : std::wstring();

    SendMessageW(g_hList, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(g_hList);

    int shown = 0;
    int focusRow = -1;

    for (size_t i = 0; i < g_accs.size(); ++i)
    {
        Account& a = g_accs[i];
        if (!filter.empty())
        {
            std::wstring hay = a.account + L" " + a.note;
            if (hay.find(filter) == std::wstring::npos) continue;
        }

        LVITEMW it;
        ZeroMemory(&it, sizeof(it));
        it.mask     = LVIF_TEXT | LVIF_PARAM;
        it.iItem    = shown;
        it.iSubItem = 0;
        it.pszText  = (LPWSTR)a.account.c_str();
        it.lParam   = (LPARAM)i;
        int row = (int)SendMessageW(g_hList, LVM_INSERTITEMW, 0, (LPARAM)&it);
        if (row < 0) continue;

        std::wstring pwd = g_showPwd ? a.password : std::wstring(a.password.empty() ? L"" : L"••••••");
        ListView_SetItemText(g_hList, row, 1, (LPWSTR)pwd.c_str());
        ListView_SetItemText(g_hList, row, 2, (LPWSTR)SellText(a.sell));
        ListView_SetItemText(g_hList, row, 3, (LPWSTR)a.note.c_str());

        std::wstring last = a.hist.empty() ? std::wstring(L"")
                                           : AccStampShort(a.hist.back().t) + L" " +
                                             SellText(a.hist.back().to);
        ListView_SetItemText(g_hList, row, 4, (LPWSTR)last.c_str());

        // 勾选状态按 id 还原
        LVITEMW st;
        ZeroMemory(&st, sizeof(st));
        st.mask       = LVIF_STATE;
        st.iItem      = row;
        st.stateMask  = LVIS_STATEIMAGEMASK;
        st.state      = INDEXTOSTATEIMAGEMASK(IsCheckedId(a.id) ? 2 : 1);
        SendMessageW(g_hList, LVM_SETITEMSTATE, (WPARAM)row, (LPARAM)&st);

        if ((int)i == keepIndex) focusRow = row;
        ++shown;
    }

    SendMessageW(g_hList, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g_hList, nullptr, TRUE);

    if (focusRow < 0 && shown > 0) focusRow = 0;
    if (focusRow >= 0)
    {
        ListView_SetItemState(g_hList, focusRow, LVIS_SELECTED | LVIS_FOCUSED,
                              LVIS_SELECTED | LVIS_FOCUSED);
        ListView_EnsureVisible(g_hList, focusRow, FALSE);
    }

    wchar_t info[256];
    _snwprintf(info, 256, L"共 %d 个账号%s；勾选 %d 个，数据文件 %s",
               (int)g_accs.size(),
               filter.empty() ? L"" : L"（已筛选）",
               (int)g_checked.size(), AccShortPath().c_str());
    info[255] = L'\0';
    SetWindowTextW(g_hInfo, info);

    int dataIdx = -1;
    if (focusRow >= 0)
    {
        LVITEMW it;
        ZeroMemory(&it, sizeof(it));
        it.mask  = LVIF_PARAM;
        it.iItem = focusRow;
        if (SendMessageW(g_hList, LVM_GETITEMW, 0, (LPARAM)&it))
            dataIdx = (int)it.lParam;
    }
    ShowAccountDetail(dataIdx);
    (void)wnd;
}

bool g_accWndAlive()
{
    return g_hAcc && IsWindow(g_hAcc);
}

void AccWindowClose()
{
    if (g_accWndAlive()) DestroyWindow(g_hAcc);
}

// ------------------------------------------------------------------ 编辑窗口
static HWND g_hEd        = nullptr;
static HWND g_hEdAcc     = nullptr;
static HWND g_hEdPwd     = nullptr;
static HWND g_hEdNote    = nullptr;
static HWND g_hEdSell    = nullptr;
static HWND g_hEdTitle   = nullptr;
static HWND g_hEdSave    = nullptr;
static HWND g_hEdDel     = nullptr;
static HWND g_hEdCancel  = nullptr;
static int  g_edIndex    = -1;      // -1 = 新增，>=0 = 编辑第几条
static bool g_edSellInit = false;

enum { kEdAcc = 2001, kEdPwd, kEdNote, kEdSell, kEdSave, kEdDel, kEdCancel };

static void EdRelayout(HWND wnd)
{
    RECT rc;
    GetClientRect(wnd, &rc);
    int s   = (int)(g_s < 1.0f ? 1.0f : g_s);
    int pad = 14 * s;
    int lw  = 56 * s;
    int h   = 26 * s;
    int gap = 10 * s;
    int w   = rc.right - pad * 2;

    int y = pad;
    MoveWindow(g_hEdTitle, pad, y, w, 22 * s, TRUE);
    y += 22 * s + gap + 4 * s;

    MoveWindow(g_hEdAcc,  pad + lw, y, w - lw, h, TRUE); y += h + gap;
    MoveWindow(g_hEdPwd,  pad + lw, y, w - lw, h, TRUE); y += h + gap;
    MoveWindow(g_hEdNote, pad + lw, y, w - lw, h, TRUE); y += h + gap;
    MoveWindow(g_hEdSell, pad + lw, y, w - lw, h, TRUE); y += h + gap + 6 * s;

    int bw = 84 * s;
    int bx = rc.right - pad - bw;
    MoveWindow(g_hEdCancel, bx, y, bw, 30 * s, TRUE); bx -= bw + gap;
    MoveWindow(g_hEdDel,    bx, y, bw, 30 * s, TRUE); bx -= bw + gap;
    MoveWindow(g_hEdSave,   bx, y, bw, 30 * s, TRUE);
}

// 回车 = 保存，Esc = 取消；EDIT 控件在非对话框窗口里不会自动转发
static LRESULT CALLBACK EnterKeyHook(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR ref)
{
    if (m == WM_KEYDOWN && (w == VK_RETURN || w == VK_ESCAPE))
    {
        int cmd = (int)(w == VK_RETURN ? (ref ? (DWORD_PTR)1 : 0) : (DWORD_PTR)2);
        PostMessageW(GetParent(h), WM_COMMAND,
                     MAKEWPARAM((WORD)(cmd == 1 ? kEdSave : kEdCancel), BN_CLICKED), 0);
        return 0;
    }
    return DefSubclassProc(h, m, w, l);
}

static void EdOpen(int index);

static LRESULT CALLBACK EdProc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_CREATE:
    {
        g_hEdTitle  = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE,
                                      0, 0, 0, 0, wnd, nullptr, g_hInst, nullptr);
        g_hEdAcc    = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                      WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                      0, 0, 0, 0, wnd, (HMENU)kEdAcc, g_hInst, nullptr);
        g_hEdPwd    = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                      WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                      0, 0, 0, 0, wnd, (HMENU)kEdPwd, g_hInst, nullptr);
        g_hEdNote   = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                      WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                      0, 0, 0, 0, wnd, (HMENU)kEdNote, g_hInst, nullptr);
        g_hEdSell   = CreateWindowExW(0, L"BUTTON", L" 已卖（Y）",
                                      WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
                                      0, 0, 0, 0, wnd, (HMENU)kEdSell, g_hInst, nullptr);
        g_hEdSave   = CreateWindowExW(0, L"BUTTON", L"保存",
                                      WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                                      0, 0, 0, 0, wnd, (HMENU)kEdSave, g_hInst, nullptr);
        g_hEdDel    = CreateWindowExW(0, L"BUTTON", L"删除",
                                      WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                      0, 0, 0, 0, wnd, (HMENU)kEdDel, g_hInst, nullptr);
        g_hEdCancel = CreateWindowExW(0, L"BUTTON", L"取消",
                                      WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                      0, 0, 0, 0, wnd, (HMENU)kEdCancel, g_hInst, nullptr);

        HWND all[] = { g_hEdTitle, g_hEdAcc, g_hEdPwd, g_hEdNote,
                       g_hEdSell, g_hEdSave, g_hEdDel, g_hEdCancel };
        for (HWND h : all) SendMessageW(h, WM_SETFONT, (WPARAM)g_accFont, TRUE);

        SetWindowSubclass(g_hEdAcc,  EnterKeyHook, 1, 1);
        SetWindowSubclass(g_hEdPwd,  EnterKeyHook, 2, 0);
        SetWindowSubclass(g_hEdNote, EnterKeyHook, 3, 0);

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
        FillRect((HDC)wp, &rc, g_accBg);
        return 1;
    }

    case WM_CTLCOLORSTATIC:
        SetBkColor((HDC)wp, RGB(247, 247, 249));
        SetTextColor((HDC)wp, RGB(60, 60, 68));
        return (LRESULT)g_accBg;

    case WM_CTLCOLOREDIT:
        SetBkColor((HDC)wp, RGB(255, 255, 255));
        SetTextColor((HDC)wp, RGB(30, 30, 34));
        return (LRESULT)g_accField;

    case WM_COMMAND:
    {
        int id = LOWORD(wp);
        if (id == kEdCancel || id == IDCANCEL)
        {
            DestroyWindow(wnd);
            return 0;
        }
        if (id == kEdDel)
        {
            Account* a = AccAt(g_edIndex);
            if (!a) return 0;
            std::wstring msg = L"删除账号「" + a->account + L"」？\n\n它的状态历史也会一起删掉。";
            if (MessageBoxW(wnd, msg.c_str(), kAppName, MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) == IDYES)
            {
                std::wstring keepId = a->id;
                g_accs.erase(g_accs.begin() + g_edIndex);
                for (size_t i = 0; i < g_checked.size(); ++i)
                {
                    if (g_checked[i] == keepId) { g_checked.erase(g_checked.begin() + (long)i); break; }
                }
                AccSaveNow();
                DestroyWindow(wnd);
                RefreshList(g_hAcc, -1);
                ShowAccountDetail(-1);
            }
            return 0;
        }
        if (id == kEdSave)
        {
            wchar_t buf[512];
            buf[0] = 0;
            GetWindowTextW(g_hEdAcc, buf, 512);
            std::wstring account = TrimStr(buf);
            if (account.empty())
            {
                MessageBoxW(wnd, L"账号不能为空。", kAppName, MB_ICONINFORMATION);
                SetFocus(g_hEdAcc);
                return 0;
            }

            GetWindowTextW(g_hEdPwd, buf, 512);
            std::wstring password = buf;
            GetWindowTextW(g_hEdNote, buf, 512);
            std::wstring note = buf;
            bool sell = SendMessageW(g_hEdSell, BM_GETCHECK, 0, 0) == BST_CHECKED;

            if (g_edIndex < 0)
            {
                Account a;
                a.id        = NewAccId();
                a.account   = account;
                a.password  = password;
                a.note      = note;
                a.sell      = sell;
                a.updatedAt = NowMs();
                if (sell)
                {
                    // 新建就是已卖：记一条起点，省得历史里一片空白
                    AccHistEntry e;
                    e.t    = a.updatedAt;
                    e.to   = true;
                    e.note = L"新建时就是已卖";
                    a.hist.push_back(e);
                }
                g_accs.push_back(std::move(a));
                AccSaveNow();
                DestroyWindow(wnd);
                RefreshList(g_hAcc, (int)g_accs.size() - 1);
            }
            else
            {
                Account* a = AccAt(g_edIndex);
                if (a)
                {
                    bool changed = (a->sell != sell);
                    a->account  = account;
                    a->password = password;
                    a->note     = note;
                    a->updatedAt = NowMs();
                    if (changed) AccAppendHist(*a, sell, L"");
                    AccSaveNow();
                }
                int keep = g_edIndex;
                DestroyWindow(wnd);
                RefreshList(g_hAcc, keep);
            }
            return 0;
        }
        return 0;
    }

    case WM_CLOSE:
        DestroyWindow(wnd);
        return 0;

    case WM_DESTROY:
        g_hEd = nullptr;
        g_hEdAcc = g_hEdPwd = g_hEdNote = g_hEdSell = nullptr;
        g_hEdTitle = g_hEdSave = g_hEdDel = g_hEdCancel = nullptr;
        return 0;
    }
    return DefWindowProcW(wnd, msg, wp, lp);
}

static void EdCreateClass()
{
    static bool registered = false;
    if (registered) return;

    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = EdProc;
    wc.hInstance     = g_hInst;
    wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = kAccEditClass;
    if (RegisterClassExW(&wc)) registered = true;
}

static void EdOpen(int index)
{
    if (g_hEd && IsWindow(g_hEd))
    {
        SetForegroundWindow(g_hEd);
        return;
    }
    EdCreateClass();

    g_edIndex = index;

    int s = (int)(g_s < 1.0f ? 1.0f : g_s);
    int w = (int)(430 * s);
    int h = (int)(266 * s);

    RECT owner;
    GetWindowRect(g_hAcc ? g_hAcc : g_hwnd, &owner);
    int x = owner.left + ((owner.right - owner.left) - w) / 2;
    int y = owner.top + ((owner.bottom - owner.top) - h) / 2;

    g_hEd = CreateWindowExW(WS_EX_DLGMODALFRAME, kAccEditClass,
                            index < 0 ? L"新增账号" : L"编辑账号",
                            WS_POPUP | WS_CAPTION | WS_SYSMENU,
                            x, y, w, h, g_hAcc ? g_hAcc : g_hwnd, nullptr, g_hInst, nullptr);
    if (!g_hEd) { g_edIndex = -1; return; }

    Account* a = AccAt(index);
    if (a)
    {
        SetWindowTextW(g_hEdAcc, a->account.c_str());
        SetWindowTextW(g_hEdPwd, a->password.c_str());
        SetWindowTextW(g_hEdNote, a->note.c_str());
        SendMessageW(g_hEdSell, BM_SETCHECK, a->sell ? BST_CHECKED : BST_UNCHECKED, 0);
        ShowWindow(g_hEdDel, SW_SHOW);
        SetWindowTextW(g_hEdTitle, L"改完点保存；卖状态变了会自动记一条历史");
    }
    else
    {
        ShowWindow(g_hEdDel, SW_HIDE);
        SetWindowTextW(g_hEdTitle, L"账号、密码必填，备注随便写");
    }

    ShowWindow(g_hEd, SW_SHOW);
    UpdateWindow(g_hEd);
    SetForegroundWindow(g_hEd);
    SetFocus(g_hEdAcc);
    SendMessageW(g_hEdAcc, EM_SETSEL, 0, -1);
}

// ------------------------------------------------------------------ 改卖状态窗口
static HWND g_hSell      = nullptr;
static HWND g_hSellWho   = nullptr;
static HWND g_hSellNow   = nullptr;
static HWND g_hSellNote  = nullptr;
static HWND g_hSellY     = nullptr;
static HWND g_hSellN     = nullptr;
static HWND g_hSellClose = nullptr;
static int  g_sellIndex  = -1;

enum { kSellNote = 3001, kSellY, kSellN, kSellCancel };

static void SellRelayout(HWND wnd)
{
    RECT rc;
    GetClientRect(wnd, &rc);
    int s   = (int)(g_s < 1.0f ? 1.0f : g_s);
    int pad = 14 * s;
    int gap = 10 * s;
    int w   = rc.right - pad * 2;

    int y = pad;
    MoveWindow(g_hSellWho, pad, y, w, 20 * s, TRUE); y += 20 * s + 4 * s;
    MoveWindow(g_hSellNow, pad, y, w, 20 * s, TRUE); y += 20 * s + gap;
    MoveWindow(g_hSellNote, pad, y, w, 26 * s, TRUE); y += 26 * s + gap + 6 * s;

    int bw = 116 * s;
    int bx = rc.right - pad - bw;
    MoveWindow(g_hSellClose, bx, y, bw, 30 * s, TRUE); bx -= bw + gap;
    MoveWindow(g_hSellN,     bx, y, bw, 30 * s, TRUE); bx -= bw + gap;
    MoveWindow(g_hSellY,     bx, y, bw, 30 * s, TRUE);
}

static void SellApply(bool to)
{
    Account* a = AccAt(g_sellIndex);
    if (!a) { if (g_hSell) DestroyWindow(g_hSell); return; }

    wchar_t buf[512] = { 0 };
    GetWindowTextW(g_hSellNote, buf, 512);
    std::wstring note = TrimStr(buf);

    if (!AccAppendHist(*a, to, note))
    {
        MessageBoxW(g_hSell, L"和当前状态一样，没有记录。", kAppName, MB_ICONINFORMATION);
        return;
    }
    AccSaveNow();
    int keep = g_sellIndex;
    DestroyWindow(g_hSell);
    RefreshList(g_hAcc, keep);
}

static LRESULT CALLBACK SellProc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_CREATE:
    {
        g_hSellWho   = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE,
                                       0, 0, 0, 0, wnd, nullptr, g_hInst, nullptr);
        g_hSellNow   = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE,
                                       0, 0, 0, 0, wnd, nullptr, g_hInst, nullptr);
        g_hSellNote  = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                       WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                       0, 0, 0, 0, wnd, (HMENU)kSellNote, g_hInst, nullptr);
        g_hSellY     = CreateWindowExW(0, L"BUTTON", L"标记为已卖 (Y)",
                                       WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                                       0, 0, 0, 0, wnd, (HMENU)kSellY, g_hInst, nullptr);
        g_hSellN     = CreateWindowExW(0, L"BUTTON", L"标记为未卖 (N)",
                                       WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                       0, 0, 0, 0, wnd, (HMENU)kSellN, g_hInst, nullptr);
        g_hSellClose = CreateWindowExW(0, L"BUTTON", L"取消",
                                       WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                       0, 0, 0, 0, wnd, (HMENU)kSellCancel, g_hInst, nullptr);

        HWND all[] = { g_hSellWho, g_hSellNow, g_hSellNote, g_hSellY, g_hSellN, g_hSellClose };
        for (HWND h : all) SendMessageW(h, WM_SETFONT, (WPARAM)g_accFont, TRUE);

        SetWindowTextW(wnd, L"改卖状态");
        return 0;
    }

    case WM_SIZE:
        SellRelayout(wnd);
        return 0;

    case WM_ERASEBKGND:
    {
        RECT rc;
        GetClientRect(wnd, &rc);
        FillRect((HDC)wp, &rc, g_accBg);
        return 1;
    }

    case WM_CTLCOLORSTATIC:
        SetBkColor((HDC)wp, RGB(247, 247, 249));
        SetTextColor((HDC)wp, RGB(60, 60, 68));
        return (LRESULT)g_accBg;

    case WM_CTLCOLOREDIT:
        SetBkColor((HDC)wp, RGB(255, 255, 255));
        SetTextColor((HDC)wp, RGB(30, 30, 34));
        return (LRESULT)g_accField;

    case WM_COMMAND:
    {
        int id = LOWORD(wp);
        if (id == kSellCancel || id == IDCANCEL) { DestroyWindow(wnd); return 0; }
        if (id == kSellY) { SellApply(true);  return 0; }
        if (id == kSellN) { SellApply(false); return 0; }
        return 0;
    }

    case WM_CLOSE:
        DestroyWindow(wnd);
        return 0;

    case WM_DESTROY:
        g_hSell = nullptr;
        g_hSellWho = g_hSellNow = g_hSellNote = nullptr;
        g_hSellY = g_hSellN = g_hSellClose = nullptr;
        return 0;
    }
    return DefWindowProcW(wnd, msg, wp, lp);
}

static void SellOpen(int index)
{
    if (g_hSell && IsWindow(g_hSell))
    {
        DestroyWindow(g_hSell);
    }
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
        wc.hbrBackground = nullptr;
        wc.lpszClassName = kAccSellClass;
        if (!RegisterClassExW(&wc)) return;
        registered = true;
    }

    Account* a = AccAt(index);
    if (!a) return;
    g_sellIndex = index;

    int s = (int)(g_s < 1.0f ? 1.0f : g_s);
    int w = (int)(470 * s);
    int h = (int)(218 * s);

    RECT owner;
    GetWindowRect(g_hAcc ? g_hAcc : g_hwnd, &owner);
    int x = owner.left + ((owner.right - owner.left) - w) / 2;
    int y = owner.top + ((owner.bottom - owner.top) - h) / 2;

    g_hSell = CreateWindowExW(WS_EX_DLGMODALFRAME, kAccSellClass, L"改卖状态",
                              WS_POPUP | WS_CAPTION | WS_SYSMENU,
                              x, y, w, h, g_hAcc ? g_hAcc : g_hwnd, nullptr, g_hInst, nullptr);
    if (!g_hSell) { g_sellIndex = -1; return; }

    SetWindowTextW(g_hSellWho, (std::wstring(L"账号：") + a->account).c_str());
    SetWindowTextW(g_hSellNow, (std::wstring(L"现在：") + SellWord(a->sell) +
                                L"    说明写清楚给谁、多少钱、什么时候结").c_str());
    SetWindowTextW(g_hSellNote, L"");

    ShowWindow(g_hSell, SW_SHOW);
    UpdateWindow(g_hSell);
    SetForegroundWindow(g_hSell);
    SetFocus(g_hSellNote);
}

// ------------------------------------------------------------------ 导入 / 导出
// CSV 可能是 Excel 存的 GBK，也可能带 BOM 的 UTF-8；两种都认
static bool ReadTextAuto(const std::wstring& path, std::wstring* out)
{
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;

    LARGE_INTEGER size;
    if (!GetFileSizeEx(h, &size) || size.QuadPart > 16 * 1024 * 1024)
    {
        CloseHandle(h);
        return false;
    }
    std::string buf((size_t)size.QuadPart, '\0');
    DWORD read = 0;
    BOOL ok = buf.empty() ? TRUE : ReadFile(h, &buf[0], (DWORD)buf.size(), &read, nullptr);
    CloseHandle(h);
    if (!ok) return false;
    buf.resize(read);

    if (buf.size() >= 3 && (unsigned char)buf[0] == 0xEF &&
        (unsigned char)buf[1] == 0xBB && (unsigned char)buf[2] == 0xBF)
    {
        buf.erase(0, 3);
    }

    int chars = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, buf.data(),
                                    (int)buf.size(), nullptr, 0);
    if (chars > 0 || buf.empty())
    {
        std::wstring w((size_t)chars, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, buf.data(), (int)buf.size(), &w[0], chars);
        *out = w;
        return true;
    }

    // 不是 UTF-8，按本机 ANSI（中文 Windows 就是 GBK）
    chars = MultiByteToWideChar(CP_ACP, 0, buf.data(), (int)buf.size(), nullptr, 0);
    std::wstring w((size_t)chars, L'\0');
    MultiByteToWideChar(CP_ACP, 0, buf.data(), (int)buf.size(), &w[0], chars);
    *out = w;
    return true;
}

static void AccImportCsv()
{
    wchar_t file[MAX_PATH] = L"";
    OPENFILENAMEW ofn;
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner   = g_hAcc;
    ofn.lpstrFilter = L"CSV / 文本 (*.csv;*.txt)\0*.csv;*.txt\0所有文件 (*.*)\0*.*\0";
    ofn.lpstrFile   = file;
    ofn.nMaxFile    = MAX_PATH;
    ofn.Flags       = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&ofn)) return;

    std::wstring text;
    if (!ReadTextAuto(file, &text))
    {
        MessageBoxW(g_hAcc, L"文件读不出来。", kAppName, MB_ICONERROR);
        return;
    }

    std::vector<std::vector<std::wstring>> rows = ParseCsv(text);
    int added = 0, skipped = 0;

    for (size_t r = 0; r < rows.size(); ++r)
    {
        std::vector<std::wstring>& row = rows[r];
        if (row.empty()) continue;

        std::wstring account = TrimStr(row.size() > 0 ? row[0] : L"");
        std::wstring pwd     = row.size() > 1 ? TrimStr(row[1]) : L"";
        std::wstring note    = row.size() > 2 ? TrimStr(row[2]) : L"";
        if (account.empty()) continue;

        // 表头行
        if (r == 0 && (account == L"账号" || account == L"帐号" ||
                       _wcsicmp(account.c_str(), L"account") == 0))
            continue;

        bool dup = false;
        for (const Account& a : g_accs)
            if (_wcsicmp(a.account.c_str(), account.c_str()) == 0) { dup = true; break; }
        if (dup) { ++skipped; continue; }

        Account a;
        a.id        = NewAccId();
        a.account   = account;
        a.password  = pwd;
        a.note      = note;
        a.updatedAt = NowMs();
        g_accs.push_back(std::move(a));
        ++added;
    }

    if (added > 0) AccSaveNow();
    RefreshList(g_hAcc, (int)g_accs.size() - 1);

    wchar_t msg[256];
    _snwprintf(msg, 256, L"导入完成：新增 %d 个，跳过重复 %d 个。", added, skipped);
    msg[255] = L'\0';
    MessageBoxW(g_hAcc, msg, kAppName, MB_ICONINFORMATION);
}

static void AccExport()
{
    std::vector<int> rows = TargetRows();
    if (rows.empty())
    {
        MessageBoxW(g_hAcc, L"先勾选（或选中）要导出的账号。", kAppName, MB_ICONINFORMATION);
        return;
    }

    wchar_t stamp[64];
    GetStamp(stamp, 64);
    std::wstring name = L"账号-";
    for (const wchar_t* p = stamp; *p; ++p)
    {
        if (*p == L':' || *p == L' ') name += L'-';
        else                          name += *p;
    }
    name += L".csv";

    wchar_t file[MAX_PATH];
    lstrcpynW(file, name.c_str(), MAX_PATH);

    OPENFILENAMEW ofn;
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner   = g_hAcc;
    ofn.lpstrFilter = L"CSV (*.csv)\0*.csv\0文本 (*.txt)\0*.txt\0所有文件 (*.*)\0*.*\0";
    ofn.lpstrFile   = file;
    ofn.nMaxFile    = MAX_PATH;
    ofn.lpstrDefExt = L"csv";
    ofn.Flags       = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&ofn)) return;

    if (!FileWriteText(file, AccCsv(rows), true))
    {
        MessageBoxW(g_hAcc, L"写入失败，换个位置再试。", kAppName, MB_ICONERROR);
        return;
    }

    wchar_t msg[256];
    _snwprintf(msg, 256, L"已导出 %d 个账号。", (int)rows.size());
    msg[255] = L'\0';
    MessageBoxW(g_hAcc, msg, kAppName, MB_ICONINFORMATION);
}

static void CopyToClipboardOwn(HWND owner, const std::wstring& text)
{
    if (text.empty()) return;
    if (!OpenClipboard(owner)) return;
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

static void AccCopyRows()
{
    std::vector<int> rows = TargetRows();
    if (rows.empty())
    {
        MessageBoxW(g_hAcc, L"先勾选（或选中）要复制的账号。", kAppName, MB_ICONINFORMATION);
        return;
    }
    CopyToClipboardOwn(g_hAcc, AccTsv(rows));
    wchar_t msg[128];
    _snwprintf(msg, 128, L"已复制 %d 行（制表符分隔，直接贴 Excel）", (int)rows.size());
    msg[127] = L'\0';
    SetWindowTextW(g_hInfo, msg);
}

// ------------------------------------------------------------------ 设置执行命令
// 一行命令模板：{account} {password} {note} {id}（也认 {账号}{密码}{备注}）
enum { kExHint = 4001, kExEdit, kExSave, kExReset, kExCancel };

static HWND g_hEx       = nullptr;
static HWND g_hExHint   = nullptr;
static HWND g_hExEdit   = nullptr;
static HWND g_hExSave   = nullptr;
static HWND g_hExReset  = nullptr;
static HWND g_hExCancel = nullptr;

static const wchar_t* kAccExecClass = L"AsanInfoAccExec";

static void ExRelayout(HWND wnd)
{
    RECT rc;
    GetClientRect(wnd, &rc);
    int s   = (int)(g_s < 1.0f ? 1.0f : g_s);
    int pad = 14 * s;
    int gap = 10 * s;
    int w   = rc.right - pad * 2;


    int y = pad;
    MoveWindow(g_hExHint, pad, y, w, 46 * s, TRUE);
    y += 46 * s + gap - 2 * s;

    int bh  = 30 * s;
    int btnY = rc.bottom - pad - bh;
    int editH = btnY - gap - y;
    if (editH < 40 * s) editH = 40 * s;
    MoveWindow(g_hExEdit, pad, y, w, editH, TRUE);

    int bw = 96 * s;
    int bx = pad;
    MoveWindow(g_hExSave,  bx, btnY, bw, bh, TRUE); bx += bw + 8 * s;
    MoveWindow(g_hExReset, bx, btnY, 150 * s, bh, TRUE);

    bx = rc.right - pad - bw;
    MoveWindow(g_hExCancel, bx, btnY, bw, bh, TRUE);
}

// 多行 EDIT 里回车要换行，所以这里只接 Esc
static LRESULT CALLBACK ExKeyHook(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR ref)
{
    if (m == WM_KEYDOWN && w == VK_ESCAPE)
    {
        PostMessageW(GetParent(h), WM_COMMAND, MAKEWPARAM((WORD)kExCancel, BN_CLICKED), 0);
        return 0;
    }
    return DefSubclassProc(h, m, w, l);
}

static void ExSaveNow(HWND wnd)
{
    int len = GetWindowTextLengthW(g_hExEdit);
    std::vector<wchar_t> buf((size_t)len + 2, 0);
    GetWindowTextW(g_hExEdit, buf.data(), len + 2);
    std::wstring tpl = TrimStr(buf.data());

    g_cfg.execCmd = tpl;
    SaveConfigNow();
    DestroyWindow(wnd);

    if (tpl.empty()) SetWindowTextW(g_hInfo, L"执行命令已清空（会退回默认 jzauto 命令）");
    else             SetWindowTextW(g_hInfo, L"执行命令已保存");
}

static LRESULT CALLBACK ExProc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_CREATE:
    {
        g_hExHint = CreateWindowExW(0, L"STATIC",
                                    L"命令里用占位符，执行时换成选中账号的值：{account} 账号、"
                                    L"{password} 密码、{note} 备注。\n"
                                    L"例：\"D:\\soft\\xx.exe\" --user {account} --pwd {password}",
                                    WS_CHILD | WS_VISIBLE, 0, 0, 0, 0,
                                    wnd, (HMENU)kExHint, g_hInst, nullptr);
        g_hExEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                    ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | WS_VSCROLL,
                                    0, 0, 0, 0, wnd, (HMENU)kExEdit, g_hInst, nullptr);
        g_hExSave = CreateWindowExW(0, L"BUTTON", L"保存",
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                                    0, 0, 0, 0, wnd, (HMENU)kExSave, g_hInst, nullptr);
        g_hExReset = CreateWindowExW(0, L"BUTTON", L"恢复默认（jzauto）",
                                     WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                     0, 0, 0, 0, wnd, (HMENU)kExReset, g_hInst, nullptr);
        g_hExCancel = CreateWindowExW(0, L"BUTTON", L"取消",
                                      WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                      0, 0, 0, 0, wnd, (HMENU)kExCancel, g_hInst, nullptr);

        HWND all[] = { g_hExHint, g_hExEdit, g_hExSave, g_hExReset, g_hExCancel };
        for (HWND h : all) SendMessageW(h, WM_SETFONT, (WPARAM)g_accFont, TRUE);
        if (g_hExEdit) SendMessageW(g_hExEdit, WM_SETFONT, (WPARAM)g_accMono, TRUE);

        SetWindowSubclass(g_hExEdit, ExKeyHook, 1, 0);
        return 0;
    }

    case WM_SIZE:
        ExRelayout(wnd);
        return 0;

    case WM_ERASEBKGND:
    {
        RECT rc;
        GetClientRect(wnd, &rc);
        FillRect((HDC)wp, &rc, g_accBg);
        return 1;
    }

    case WM_CTLCOLORSTATIC:
        SetBkColor((HDC)wp, RGB(247, 247, 249));
        SetTextColor((HDC)wp, RGB(90, 90, 100));
        return (LRESULT)g_accBg;

    case WM_CTLCOLOREDIT:
        SetBkColor((HDC)wp, RGB(255, 255, 255));
        SetTextColor((HDC)wp, RGB(30, 30, 34));
        return (LRESULT)g_accField;

    case WM_COMMAND:
    {
        int id = LOWORD(wp);
        if (id == kExSave) { ExSaveNow(wnd); return 0; }
        if (id == kExReset)
        {
            std::wstring exe = AccProbeLoginExe();
            std::wstring tpl = exe.empty()
                ? L"\"" + std::wstring(L"D:\\mywork\\jzauto\\机战账号队列.exe") +
                  L"\" --login \"{account}\" \"{password}\" 120"
                : L"\"" + exe + L"\" --login \"{account}\" \"{password}\" 120";
            SetWindowTextW(g_hExEdit, tpl.c_str());
            SetFocus(g_hExEdit);
            return 0;
        }
        if (id == kExCancel || id == IDCANCEL) { DestroyWindow(wnd); return 0; }
        return 0;
    }

    case WM_CLOSE:
        DestroyWindow(wnd);
        return 0;

    case WM_DESTROY:
        g_hEx = nullptr;
        g_hExHint = g_hExEdit = g_hExSave = g_hExReset = g_hExCancel = nullptr;
        return 0;
    }
    return DefWindowProcW(wnd, msg, wp, lp);
}

static void ExOpen()
{
    if (g_hEx && IsWindow(g_hEx)) { SetForegroundWindow(g_hEx); return; }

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
        wc.hbrBackground = nullptr;
        wc.lpszClassName = kAccExecClass;
        if (!RegisterClassExW(&wc)) return;
        registered = true;
    }

    int s = (int)(g_s < 1.0f ? 1.0f : g_s);
    int w = (int)(620 * s);
    int h = (int)(300 * s);

    RECT owner;
    GetWindowRect(g_hAcc ? g_hAcc : g_hwnd, &owner);
    int x = owner.left + ((owner.right - owner.left) - w) / 2;
    int y = owner.top + ((owner.bottom - owner.top) - h) / 2;

    g_hEx = CreateWindowExW(WS_EX_DLGMODALFRAME, kAccExecClass, L"设置执行命令",
                            WS_POPUP | WS_CAPTION | WS_SYSMENU,
                            x, y, w, h, g_hAcc ? g_hAcc : g_hwnd, nullptr, g_hInst, nullptr);
    if (!g_hEx) return;

    bool isDefault = false;
    std::wstring tpl = AccExecTemplate(&isDefault);
    SetWindowTextW(g_hExEdit, tpl.c_str());

    ShowWindow(g_hEx, SW_SHOW);
    UpdateWindow(g_hEx);
    SetForegroundWindow(g_hEx);

    // 光标放到末尾，改命令最顺手
    int len = GetWindowTextLengthW(g_hExEdit);
    SendMessageW(g_hExEdit, EM_SETSEL, (WPARAM)len, (LPARAM)len);
    SetFocus(g_hExEdit);
}

static void AccToggleAll(bool on)
{
    g_checked.clear();
    if (on)
    {
        for (const Account& a : g_accs) g_checked.push_back(a.id);
    }
    RefreshList(g_hAcc, FocusIndex());
}

// ------------------------------------------------------------------ 主窗口过程
static void AccRelayout(HWND wnd)
{
    if (!g_hList) return;
    RECT rc;
    GetClientRect(wnd, &rc);

    int s      = (int)(g_s < 1.0f ? 1.0f : g_s);
    int pad    = 10 * s;
    int gap    = 8 * s;
    int rowH   = 26 * s;
    int btnH   = 30 * s;
    int histW  = 330 * s;
    int btnW   = 84 * s;

    int top    = pad;
    int left   = pad;
    int right  = rc.right - pad;

    // 第一行：搜索 + 计数 + 显示密码
    int searchW = 240 * s;
    MoveWindow(g_hSearch, left, top, searchW, rowH, TRUE);
    int chkW = 96 * s;
    MoveWindow(g_hChkShow, right - chkW, top + 2 * s, chkW, rowH, TRUE);
    MoveWindow(g_hInfo, left + searchW + gap, top + 4 * s, right - chkW - (left + searchW + gap) - gap,
               rowH, TRUE);

    int listTop = top + rowH + gap;
    int btnTop  = rc.bottom - pad - btnH;
    int listH   = btnTop - gap - listTop;
    if (listH < 80 * s) listH = 80 * s;

    int listW = right - left - histW - gap;
    MoveWindow(g_hList, left, listTop, listW, listH, TRUE);
    MoveWindow(g_hHist, left + listW + gap, listTop, histW, listH, TRUE);

    int x = left;
    HWND btns[] = { g_hBtnAdd, g_hBtnEdit, g_hBtnSell, g_hBtnLogin,
                    g_hBtnCopy, g_hBtnExport, g_hBtnImport, g_hBtnAll,
                    g_hBtnJz, g_hBtnClose };
    int widths[] = { 70, 70, 92, 92, 78, 78, 78, 64, 104, 64 };
    for (int i = 0; i < 10; ++i)
    {
        int w = widths[i] * s;
        MoveWindow(btns[i], x, btnTop, w, btnH, TRUE);
        x += w + 6 * s;
    }
}

static bool g_accClassRegistered = false;

static void AccEnsureCommonControls()
{
    if (g_accClassRegistered) return;
    g_accClassRegistered = true;

    INITCOMMONCONTROLSEX icc;
    icc.dwSize = sizeof(icc);
    icc.dwICC  = ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&icc);
}

static void AccCreateControls(HWND wnd)
{
    g_hSearch = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                0, 0, 0, 0, wnd, (HMENU)kIdSearch, g_hInst, nullptr);
    SendMessageW(g_hSearch, EM_SETCUEBANNER, TRUE, (LPARAM)L"搜账号或备注");

    g_hInfo = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFTNOWORDWRAP | SS_ENDELLIPSIS,
                              0, 0, 0, 0, wnd, (HMENU)kIdInfo, g_hInst, nullptr);

    g_hChkShow = CreateWindowExW(0, L"BUTTON", L" 显示密码",
                                 WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
                                 0, 0, 0, 0, wnd, (HMENU)kIdChkShow, g_hInst, nullptr);

    g_hList = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                              WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT |
                              LVS_SHOWSELALWAYS | LVS_NOSORTHEADER,
                              0, 0, 0, 0, wnd, (HMENU)kIdList, g_hInst, nullptr);
    ListView_SetExtendedListViewStyle(g_hList,
        LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES | LVS_EX_CHECKBOXES | LVS_EX_DOUBLEBUFFER);

    int s = (int)(g_s < 1.0f ? 1.0f : g_s);
    struct Col { const wchar_t* name; int w; };
    static const Col kCols[] = {
        { L"账号",   150 }, { L"密码", 104 }, { L"卖", 44 }, { L"备注", 214 }, { L"最近变更", 96 }
    };
    for (int i = 0; i < 5; ++i)
    {
        LVCOLUMNW col;
        ZeroMemory(&col, sizeof(col));
        col.mask     = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
        col.pszText  = (LPWSTR)kCols[i].name;
        col.cx       = kCols[i].w * s;
        col.iSubItem = i;
        SendMessageW(g_hList, LVM_INSERTCOLUMNW, (WPARAM)i, (LPARAM)&col);
    }

    g_hHist = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                              WS_CHILD | WS_VISIBLE | WS_VSCROLL |
                              ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                              0, 0, 0, 0, wnd, (HMENU)kIdHist, g_hInst, nullptr);

    g_hBtnAdd    = CreateWindowExW(0, L"BUTTON", L"新增",       WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0,0,0,0, wnd, (HMENU)kIdBtnAdd, g_hInst, nullptr);
    g_hBtnEdit   = CreateWindowExW(0, L"BUTTON", L"编辑",       WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0,0,0,0, wnd, (HMENU)kIdBtnEdit, g_hInst, nullptr);
    g_hBtnSell   = CreateWindowExW(0, L"BUTTON", L"改卖状态…",  WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0,0,0,0, wnd, (HMENU)kIdBtnSell, g_hInst, nullptr);
    g_hBtnLogin  = CreateWindowExW(0, L"BUTTON", L"快捷执行",   WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0,0,0,0, wnd, (HMENU)kIdBtnLogin, g_hInst, nullptr);
    g_hBtnCopy   = CreateWindowExW(0, L"BUTTON", L"复制选中",   WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0,0,0,0, wnd, (HMENU)kIdBtnCopy, g_hInst, nullptr);
    g_hBtnExport = CreateWindowExW(0, L"BUTTON", L"导出选中",   WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0,0,0,0, wnd, (HMENU)kIdBtnExport, g_hInst, nullptr);
    g_hBtnImport = CreateWindowExW(0, L"BUTTON", L"导入CSV",    WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0,0,0,0, wnd, (HMENU)kIdBtnImport, g_hInst, nullptr);
    g_hBtnAll    = CreateWindowExW(0, L"BUTTON", L"全选/全不选", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0,0,0,0, wnd, (HMENU)kIdBtnAll, g_hInst, nullptr);
    g_hBtnJz     = CreateWindowExW(0, L"BUTTON", L"设置执行命令…", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0,0,0,0, wnd, (HMENU)kIdBtnJz, g_hInst, nullptr);
    g_hBtnClose  = CreateWindowExW(0, L"BUTTON", L"关闭",       WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0,0,0,0, wnd, (HMENU)kIdBtnClose, g_hInst, nullptr);

    HWND texts[] = { g_hSearch, g_hInfo, g_hChkShow, g_hBtnAdd, g_hBtnEdit, g_hBtnSell,
                     g_hBtnLogin, g_hBtnCopy, g_hBtnExport, g_hBtnImport, g_hBtnAll,
                     g_hBtnJz, g_hBtnClose };
    for (HWND h : texts) SendMessageW(h, WM_SETFONT, (WPARAM)g_accFont, TRUE);
    SendMessageW(g_hList, WM_SETFONT, (WPARAM)g_accFont, TRUE);
    SendMessageW(g_hHist, WM_SETFONT, (WPARAM)g_accMono, TRUE);

    SetWindowTheme(g_hList, L"Explorer", nullptr);
    SetWindowTheme(g_hHist, L"Explorer", nullptr);
}

static LRESULT CALLBACK AccProc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_CREATE:
    {
        int s = (int)(g_s < 1.0f ? 1.0f : g_s);
        g_accFont = CreateFontW(-12 * s, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
        g_accMono = CreateFontW(-12 * s, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                FIXED_PITCH | FF_MODERN, L"Consolas");

        g_accBg    = CreateSolidBrush(RGB(247, 247, 249));
        g_accField = CreateSolidBrush(RGB(255, 255, 255));

        AccCreateControls(wnd);
        AccRelayout(wnd);
        RefreshList(wnd, 0);
        return 0;
    }

    case WM_SIZE:
        AccRelayout(wnd);
        return 0;

    case WM_GETMINMAXINFO:
    {
        MINMAXINFO* mm = (MINMAXINFO*)lp;
        int s = (int)(g_s < 1.0f ? 1.0f : g_s);
        mm->ptMinTrackSize.x = (LONG)(860 * s);
        mm->ptMinTrackSize.y = (LONG)(480 * s);
        return 0;
    }

    case WM_ERASEBKGND:
    {
        RECT rc;
        GetClientRect(wnd, &rc);
        FillRect((HDC)wp, &rc, g_accBg);
        return 1;
    }

    case WM_CTLCOLORSTATIC:
        SetBkColor((HDC)wp, RGB(247, 247, 249));
        SetTextColor((HDC)wp, RGB(60, 60, 68));
        if ((HWND)lp == g_hHist)
        {
            SetBkColor((HDC)wp, RGB(255, 255, 255));
            SetTextColor((HDC)wp, RGB(30, 30, 34));
            return (LRESULT)g_accField;
        }
        return (LRESULT)g_accBg;

    case WM_CTLCOLOREDIT:
        SetBkColor((HDC)wp, RGB(255, 255, 255));
        SetTextColor((HDC)wp, RGB(30, 30, 34));
        return (LRESULT)g_accField;

    case WM_NOTIFY:
    {
        LPNMHDR nh = (LPNMHDR)lp;
        if (nh->idFrom == kIdList)
        {
            if (nh->code == LVN_ITEMCHANGED)
            {
                LPNMLISTVIEW nv = (LPNMLISTVIEW)lp;
                if (nv->iItem < 0) return 0;

                // 勾选框
                if ((nv->uChanged & LVIF_STATE) &&
                    ((nv->uOldState ^ nv->uNewState) & LVIS_STATEIMAGEMASK))
                {
                    bool checked = (((nv->uNewState & LVIS_STATEIMAGEMASK) >> 12) == 2);
                    LVITEMW it;
                    ZeroMemory(&it, sizeof(it));
                    it.mask  = LVIF_PARAM;
                    it.iItem = nv->iItem;
                    if (SendMessageW(g_hList, LVM_GETITEMW, 0, (LPARAM)&it))
                    {
                        int di = (int)it.lParam;
                        if (di >= 0 && di < (int)g_accs.size())
                            ToggleCheckedId(g_accs[(size_t)di].id, checked);
                    }
                    wchar_t info[256];
                    _snwprintf(info, 256, L"共 %d 个账号；勾选 %d 个，数据文件 %s",
                               (int)g_accs.size(), (int)g_checked.size(), AccShortPath().c_str());
                    info[255] = L'\0';
                    SetWindowTextW(g_hInfo, info);
                }

                // 换了一行：右侧跟着换
                if ((nv->uChanged & LVIF_STATE) && (nv->uNewState & LVIS_SELECTED))
                {
                    LVITEMW it;
                    ZeroMemory(&it, sizeof(it));
                    it.mask  = LVIF_PARAM;
                    it.iItem = nv->iItem;
                    if (SendMessageW(g_hList, LVM_GETITEMW, 0, (LPARAM)&it))
                        ShowAccountDetail((int)it.lParam);
                }
                return 0;
            }

            if (nh->code == NM_DBLCLK)
            {
                LPNMITEMACTIVATE ia = (LPNMITEMACTIVATE)lp;
                if (ia->iItem >= 0)
                {
                    LVITEMW it;
                    ZeroMemory(&it, sizeof(it));
                    it.mask  = LVIF_PARAM;
                    it.iItem = ia->iItem;
                    if (SendMessageW(g_hList, LVM_GETITEMW, 0, (LPARAM)&it))
                        EdOpen((int)it.lParam);
                }
                return 0;
            }

            if (nh->code == LVN_KEYDOWN)
            {
                LPNMLVKEYDOWN kd = (LPNMLVKEYDOWN)lp;
                if (kd->wVKey == VK_DELETE)
                {
                    int f = FocusIndex();
                    LVITEMW it;
                    ZeroMemory(&it, sizeof(it));
                    it.mask  = LVIF_PARAM;
                    it.iItem = f;
                    if (f >= 0 && SendMessageW(g_hList, LVM_GETITEMW, 0, (LPARAM)&it))
                        EdOpen((int)it.lParam);
                }
                return 0;
            }

            if (nh->code == NM_RCLICK)
            {
                int f = FocusIndex();
                if (f < 0) return 0;
                LVITEMW it;
                ZeroMemory(&it, sizeof(it));
                it.mask  = LVIF_PARAM;
                it.iItem = f;
                if (!SendMessageW(g_hList, LVM_GETITEMW, 0, (LPARAM)&it)) return 0;
                int di = (int)it.lParam;

                HMENU m = CreatePopupMenu();
                AppendMenuW(m, MF_STRING, 1, L"编辑账号…");
                AppendMenuW(m, MF_STRING, 2, L"改卖状态…");
                AppendMenuW(m, MF_STRING, 3, L"快捷执行");
                AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
                AppendMenuW(m, MF_STRING, 4, L"复制账号密码");
                POINT pt;
                GetCursorPos(&pt);
                UINT cmd = TrackPopupMenuEx(m, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                            pt.x, pt.y, wnd, nullptr);
                DestroyMenu(m);

                Account* a = AccAt(di);
                if (cmd == 1) EdOpen(di);
                else if (cmd == 2) SellOpen(di);
                else if (cmd == 3)
                {
                    std::wstring msg;
                    AccExecRun(di, &msg);
                    SetWindowTextW(g_hInfo, msg.c_str());
                }
                else if (cmd == 4 && a)
                {
                    CopyToClipboardOwn(wnd, a->account + L"\t" + a->password + L"\r\n");
                    SetWindowTextW(g_hInfo, L"账号密码已复制");
                }
                return 0;
            }
            return 0;
        }
        return 0;
    }

    case WM_COMMAND:
    {
        int id   = LOWORD(wp);
        int code = HIWORD(wp);

        if (id == kIdSearch && code == EN_CHANGE)
        {
            RefreshList(wnd, FocusIndex());
            return 0;
        }
        if (id == kIdChkShow)
        {
            g_showPwd = SendMessageW(g_hChkShow, BM_GETCHECK, 0, 0) == BST_CHECKED;
            RefreshList(wnd, FocusIndex());
            return 0;
        }
        if (id == kIdBtnClose || id == IDCANCEL) { DestroyWindow(wnd); return 0; }

        if (id == kIdBtnAdd) { EdOpen(-1); return 0; }

        if (id == kIdBtnEdit || id == kIdBtnSell || id == kIdBtnLogin)
        {
            int f = FocusIndex();
            if (f < 0)
            {
                SetWindowTextW(g_hInfo, L"先在左边选一行");
                return 0;
            }
            LVITEMW it;
            ZeroMemory(&it, sizeof(it));
            it.mask  = LVIF_PARAM;
            it.iItem = f;
            if (!SendMessageW(g_hList, LVM_GETITEMW, 0, (LPARAM)&it)) return 0;
            int di = (int)it.lParam;

            if (id == kIdBtnEdit)  EdOpen(di);
            if (id == kIdBtnSell)  SellOpen(di);
            if (id == kIdBtnLogin)
            {
                std::wstring msg;
                if (AccExecRun(di, &msg)) SetWindowTextW(g_hInfo, msg.c_str());
                else                       MessageBoxW(wnd, msg.c_str(), kAppName, MB_ICONINFORMATION);
            }
            return 0;
        }

        if (id == kIdBtnCopy)   { AccCopyRows(); return 0; }
        if (id == kIdBtnExport) { AccExport();   return 0; }
        if (id == kIdBtnImport) { AccImportCsv(); return 0; }
        if (id == kIdBtnAll)
        {
            AccToggleAll(g_checked.empty());
            return 0;
        }
        if (id == kIdBtnJz) { ExOpen(); return 0; }
        return 0;
    }

    case WM_CLOSE:
        DestroyWindow(wnd);
        return 0;

    case WM_DESTROY:
        g_hAcc = nullptr;
        g_hList = g_hInfo = g_hHist = g_hSearch = g_hChkShow = nullptr;
        g_hBtnAdd = g_hBtnEdit = g_hBtnSell = g_hBtnLogin = nullptr;
        g_hBtnCopy = g_hBtnExport = g_hBtnImport = g_hBtnAll = nullptr;
        g_hBtnJz = g_hBtnClose = nullptr;
        if (g_accFont)  { DeleteObject(g_accFont);  g_accFont = nullptr; }
        if (g_accMono)  { DeleteObject(g_accMono);  g_accMono = nullptr; }
        if (g_accBg)    { DeleteObject(g_accBg);    g_accBg = nullptr; }
        if (g_accField) { DeleteObject(g_accField); g_accField = nullptr; }
        return 0;
    }
    return DefWindowProcW(wnd, msg, wp, lp);
}

void AccShowWindow()
{
    if (g_accWndAlive())
    {
        RefreshList(g_hAcc, FocusIndex());
        ShowWindow(g_hAcc, SW_SHOW);
        SetForegroundWindow(g_hAcc);
        return;
    }

    AccEnsureCommonControls();

    static bool registered = false;
    if (!registered)
    {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize        = sizeof(wc);
        wc.style         = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc   = AccProc;
        wc.hInstance     = g_hInst;
        wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = nullptr;
        wc.lpszClassName = kAccClass;
        if (!RegisterClassExW(&wc)) return;
        registered = true;
    }

    int s = (int)(g_s < 1.0f ? 1.0f : g_s);
    int w = (int)(1000 * s);
    int h = (int)(600 * s);

    RECT work;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int x = work.left + ((work.right - work.left) - w) / 2;
    int y = work.top + ((work.bottom - work.top) - h) / 2;
    if (x < work.left) x = work.left;
    if (y < work.top)  y = work.top;

    g_hAcc = CreateWindowExW(0, kAccClass, L"账号管理 - 阿三信息",
                             WS_OVERLAPPEDWINDOW,
                             x, y, w, h, g_hwnd, nullptr, g_hInst, nullptr);
    if (!g_hAcc) return;

    ShowWindow(g_hAcc, SW_SHOW);
    UpdateWindow(g_hAcc);
    SetForegroundWindow(g_hAcc);
}

// ------------------------------------------------------------------ 自检
// 不开窗口，只跑数据层：加账号 / 改状态 / 历史 / 存盘 / 重读 / 导出 / 导入 / 登录命令。
// 报告写 data\acc-selftest.txt，返回码 0 = 全过。
void AccSelfTest()
{
    std::wstring report;
    int fails = 0;
    auto check = [&](bool ok, const std::wstring& what) {
        report += (ok ? L"PASS  " : L"FAIL  ") + what + L"\r\n";
        if (!ok) ++fails;
    };

    // 备份现场，跑完还回去，别动用户的真数据
    std::wstring backup;
    bool hadBackup = FileReadText(AccFilePath(), &backup);

    g_accs.clear();

    // 1) 新增
    {
        Account a;
        a.id = NewAccId(); a.account = L"test001"; a.password = L"pass<&>\""; a.note = L"大号";
        a.updatedAt = NowMs();
        g_accs.push_back(a);
        Account b;
        b.id = NewAccId(); b.account = L"test002"; b.password = L"p2"; b.note = L"";
        b.updatedAt = NowMs();
        g_accs.push_back(b);
        check(g_accs.size() == 2, L"新增两个账号");
    }

    // 2) 改卖状态 + 说明
    {
        bool c1 = AccAppendHist(g_accs[0], true, L"卖给张三，8/15 结款");
        bool c2 = AccAppendHist(g_accs[0], true, L"重复设置不该再记");   // 状态没变
        bool c3 = AccAppendHist(g_accs[0], false, L"退回来了");
        check(c1, L"未卖 -> 已卖，记一条历史");
        check(!c2, L"状态没变不记历史");
        check(c3, L"已卖 -> 未卖，再记一条");
        check(g_accs[0].hist.size() == 2, L"历史共 2 条");
        check(g_accs[0].sell == false, L"当前状态回到未卖");
        check(g_accs[0].hist[0].note == L"卖给张三，8/15 结款", L"历史里存住了说明");
    }

    // 3) 存盘 + 重读
    AccSaveNow();
    g_accs.clear();
    AccLoad();
    check(g_accs.size() == 2, L"存盘后重读还是 2 个账号");
    check(g_accs.size() > 0 && g_accs[0].password == L"pass<&>\"", L"特殊字符的密码原样读回");
    check(g_accs.size() > 0 && g_accs[0].hist.size() == 2, L"历史一起读回");
    check(g_accs.size() > 0 && g_accs[0].sell == false, L"卖状态一起读回");

    // 4) 导出 CSV
    {
        std::vector<int> rows;
        rows.push_back(0);
        rows.push_back(1);
        std::wstring csv = AccCsv(rows);
        check(csv.find(L"账号,密码,卖状态,备注") == 0, L"CSV 表头");
        check(csv.find(L"\"pass<&>\"" + std::wstring(L"\"") + L"") != std::wstring::npos ||
              csv.find(L"pass<&>") != std::wstring::npos, L"CSV 含第 1 行账号密码");
        check(csv.find(L"test002") != std::wstring::npos, L"CSV 含第 2 行");
        std::wstring tsv = AccTsv(rows);
        check(tsv.find(L"test001\tpass<&>\"\tN\t大号") != std::wstring::npos, L"TSV 一行一份");
    }

    // 5) CSV 解析（含引号字段）
    {
        std::wstring text = L"账号,密码,备注\r\nx1,\"p,a\"\"b\",备注1\r\nx2,p2,\r\n";
        std::vector<std::vector<std::wstring>> rows = ParseCsv(text);
        check(rows.size() == 3, L"CSV 解析出行数 3");
        check(rows.size() > 1 && rows[1].size() == 3 && rows[1][1] == L"p,a\"b", L"CSV 引号字段解析");
    }

    // 6) 快捷执行：模板替换 / 默认模板 / 取程序路径
    {
        std::wstring tpl = L"\"D:\\soft\\xx.exe\" --user \"{account}\" --pwd \"{password}\" --m {note}";
        std::wstring cmd = AccExecCmd(tpl, L"acc01", L"p w", L"大号", L"id9");
        check(cmd == L"\"D:\\soft\\xx.exe\" --user \"acc01\" --pwd \"p w\" --m 大号",
              L"占位符替换正确");

        std::wstring zh = AccExecCmd(L"{账号}/{密码}/{备注}/{id}", L"a", L"b", L"c", L"d");
        check(zh == L"a/b/c/d", L"中文占位符也认");

        std::wstring same = AccExecCmd(L"--x {account}", L"a", L"b", L"c", L"d");
        check(same == L"--x a", L"没用到的占位符不影响");

        bool isDefault = false;
        std::wstring def = AccExecTemplate(&isDefault);
        check(g_cfg.execCmd.empty() ? (isDefault && (def.empty() || def.find(L"{account}") != std::wstring::npos))
                                    : (!isDefault && def == TrimStr(g_cfg.execCmd)),
              L"默认模板取 jzauto，配了就用配的");

        check(AccExeFromCmd(L"\"D:\\soft\\a b\\x.exe\" --y 1") == L"D:\\soft\\a b\\x.exe",
              L"命令行取程序路径（带空格）");
        check(AccExeFromCmd(L"cmd /c echo hi") == L"cmd", L"命令行取程序路径（无引号）");

        std::wstring probed = AccProbeLoginExe();
        check(!probed.empty(), L"能找到「机战账号队列.exe」：" + probed);
    }

    // 7) 还原现场
    if (hadBackup) FileWriteText(AccFilePath(), backup, false);
    else           DeleteFileW(AccFilePath().c_str());
    g_accs.clear();

    report = (fails == 0 ? L"全部通过\r\n\r\n" : (L"有失败项\r\n\r\n")) + report;
    FileWriteText(StoreDir() + L"\\acc-selftest.txt", report, true);

    if (fails > 0) ExitProcess(2);
    ExitProcess(0);
}