// 阿三信息（AsanInfo）- 外部工具：独立进程的投屏端与 SSH 终端
//
// 设计原则：这两个工具都是**独立的 exe**，本文件只做三件事——
//   1) 找到它们的可执行文件（tools 目录，允许 ini 覆盖，留开发期回退路径）
//   2) CreateProcess 拉起，工作目录设成工具自己那层
//   3) 需要传账号时，把账号/密码/主机拼成命令行参数
// 主程序不加载任何 Qt、DirectX 之类的东西，常驻内存和启动时间一点不受影响。
#include "common.h"
#include <shellapi.h>
#include <cstdio>
#include <cwchar>
#include <cwctype>

// ------------------------------------------------------------------ 小工具
static std::wstring ExeDir()
{
    wchar_t buf[MAX_PATH] = { 0 };
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    buf[MAX_PATH - 1] = L'\0';
    wchar_t* slash = wcsrchr(buf, L'\\');
    if (slash) *slash = L'\0';
    return buf;
}

static bool IsFile(const std::wstring& p)
{
    if (p.empty()) return false;
    DWORD attr = GetFileAttributesW(p.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES) return false;
    return (attr & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

static bool IsDir(const std::wstring& p)
{
    if (p.empty()) return false;
    DWORD attr = GetFileAttributesW(p.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES) return false;
    return (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

static std::wstring DirOf(const std::wstring& path)
{
    size_t slash = path.find_last_of(L"\\/");
    if (slash == std::wstring::npos) return L"";
    return path.substr(0, slash);
}

// 命令行参数加引号：Windows 的规矩是包一层双引号，内部的双引号用 \" 转义
static std::wstring QuoteArg(const std::wstring& s)
{
    std::wstring out = L"\"";
    for (wchar_t c : s)
    {
        if (c == L'"') out += L"\\\"";
        else           out += c;
    }
    out += L"\"";
    return out;
}

// ------------------------------------------------------------------ 目录
std::wstring ToolDir()
{
    std::wstring d = TrimStr(g_cfg.toolsDir);
    if (!d.empty()) return d;
    return ExeDir() + L"\\tools";
}

// ------------------------------------------------------------------ 找 exe
// 顺序：ini 指定 → 发布包布局 tools\<工具>\ → 各工具自己的 dist/bin 目录 → 开发期回退
static bool CastExe(std::wstring* out)
{
    std::wstring expl = TrimStr(g_cfg.castExe);
    if (IsFile(expl)) { *out = expl; return true; }

    std::vector<std::wstring> cands;
    std::wstring td = ToolDir();
    cands.push_back(td + L"\\asancast\\阿三投屏.exe");
    cands.push_back(td + L"\\asancast\\AsanCast.exe");
    cands.push_back(td + L"\\AsanCast\\阿三投屏.exe");
    // 从仓库里直接跑的时候，工具还没 deploy 到 dist 也能用
    cands.push_back(ExeDir() + L"\\..\\tools\\asancast\\bin\\阿三投屏.exe");
    cands.push_back(L"D:\\mywork\\sharing\\asancast\\pc\\bin\\阿三投屏.exe");
    cands.push_back(L"D:\\mywork\\sharing\\asancast\\release\\阿三投屏.exe");

    for (const std::wstring& c : cands)
        if (IsFile(c)) { *out = c; return true; }
    return false;
}

static bool ShellExe(std::wstring* out)
{
    std::wstring expl = TrimStr(g_cfg.shellExe);
    if (IsFile(expl)) { *out = expl; return true; }

    std::vector<std::wstring> cands;
    std::wstring td = ToolDir();
    cands.push_back(td + L"\\asanshell\\asanshell.exe");
    cands.push_back(td + L"\\asanShell\\asanshell.exe");
    cands.push_back(ExeDir() + L"\\..\\tools\\asanshell\\dist\\asanshell.exe");
    cands.push_back(L"D:\\mywork\\asanshell\\dist\\asanshell.exe");

    for (const std::wstring& c : cands)
        if (IsFile(c)) { *out = c; return true; }
    return false;
}

bool ToolExe(ToolKind kind, std::wstring* out)
{
    return kind == kToolCast ? CastExe(out) : ShellExe(out);
}

// ------------------------------------------------------------------ 拉起
// 独立进程：调用方马上返回，工具自己在自己的窗口里跑
static bool Launch(const std::wstring& exe, const std::wstring& args)
{
    std::wstring cmd = QuoteArg(exe);
    if (!args.empty()) cmd += L" " + args;

    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(L'\0');

    std::wstring workDir = DirOf(exe);

    STARTUPINFOW si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));

    BOOL ok = CreateProcessW(nullptr, buf.data(), nullptr, nullptr, FALSE,
                             CREATE_UNICODE_ENVIRONMENT,
                             nullptr,
                             workDir.empty() ? nullptr : workDir.c_str(), &si, &pi);
    if (!ok) return false;

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

void ToolHint()
{
    std::wstring cast, shell;
    bool hasCast  = CastExe(&cast);
    bool hasShell = ShellExe(&shell);

    std::wstring msg = L"工具目录：" + ToolDir() + L"。";
    if (!hasCast)  msg += L" 没找到阿三投屏（电脑端）；";
    if (!hasShell) msg += L" 没找到 asanshell；";
    if (!hasCast || !hasShell)
        msg += L" 把各自的 exe 放进上面的目录即可，路径也能在 asaninfo.ini 里用 CastExe / ShellExe 指定。";
    UiSetToast(msg);
}

void ToolRunCast()
{
    std::wstring exe;
    if (!CastExe(&exe)) { ToolHint(); return; }

    if (!Launch(exe, L""))
    {
        wchar_t buf[64];
        _snwprintf(buf, 64, L"投屏启动失败（%lu）", (unsigned long)GetLastError());
        buf[63] = L'\0';
        UiSetToast(buf);
        return;
    }
    UiSetToast(L"投屏已拉起。手机端在华为应用市场搜「阿三投屏」，扫码即连");
}

// ------------------------------------------------------------------ 备注里找主机
// 账号台账只有「账号 / 密码 / 备注」三个字段，主机就写在备注里，例如：
//   「10.0.0.5:22 生产机」  「root@1.2.3.4」  「阿里云 47.98.1.2」
// 认不出就返回 false，交给 asanshell 自己弹新建主机对话框（账号密码已预填）。
static bool HostFromText(const std::wstring& text, std::wstring* host, int* port)
{
    std::wstring tok;
    size_t i = 0;
    while (i <= text.size())
    {
        wchar_t c = (i < text.size()) ? text[i] : L' ';
        bool sep = (c == L' ' || c == L'\t' || c == L'\r' || c == L'\n' ||
                    c == L'，' || c == L',' || c == L'、' || c == L';' || c == L'；' ||
                    c == L'(' || c == L')' || c == L'（' || c == L'）');

        if (!sep) { tok += c; ++i; continue; }

        if (!tok.empty())
        {
            // 去掉可能的前后缀标点
            while (!tok.empty() && (tok.front() == L'@' || tok.front() == L'-' || tok.front() == L'['))
                tok.erase(tok.begin());
            while (!tok.empty() && (tok.back() == L']' || tok.back() == L'-' || tok.back() == L'.'))
                tok.pop_back();

            std::wstring h = tok;
            int p = 22;
            size_t colon = tok.find(L':');
            bool okChars = !tok.empty();
            for (wchar_t ch : tok)
            {
                bool good = (ch >= L'0' && ch <= L'9') || (ch == L'.') || (ch == L':') ||
                            (ch == L'-') || (ch >= L'a' && ch <= L'z') || (ch >= L'A' && ch <= L'Z');
                if (!good) { okChars = false; break; }
            }

            if (okChars && colon != std::wstring::npos)
            {
                h = tok.substr(0, colon);
                std::wstring ps = tok.substr(colon + 1);
                int v = 0;
                bool digits = !ps.empty();
                for (wchar_t ch : ps)
                {
                    if (ch < L'0' || ch > L'9') { digits = false; break; }
                    v = v * 10 + (int)(ch - L'0');
                }
                p = digits ? v : 22;
            }
            else if (okChars && tok.find(L'.') != std::wstring::npos)
            {
                h = tok;
            }
            else
            {
                h.clear();
            }

            if (!h.empty() && p > 0 && p < 65536)
            {
                *host = h;
                *port = p;
                return true;
            }
            tok.clear();
        }
        ++i;
    }
    return false;
}

void ToolRunShellFor(int accIndex)
{
    std::wstring exe;
    if (!ShellExe(&exe)) { ToolHint(); return; }

    std::wstring args;
    std::wstring who;

    Account* a = (accIndex >= 0) ? AccAt(accIndex) : nullptr;
    if (a && !a->account.empty())
    {
        std::wstring host;
        int port = 22;
        bool hasHost = HostFromText(a->note, &host, &port);
        if (!hasHost)
        {
            std::wstring def = TrimStr(g_cfg.sshHost);
            if (!def.empty()) { hasHost = HostFromText(def, &host, &port); }
        }

        if (hasHost)
            args += L"--connect " + QuoteArg(host) + L" " + std::to_wstring(port) + L" ";
        args += L"--user " + QuoteArg(a->account);
        if (!a->password.empty())
            args += L" --password " + QuoteArg(a->password);

        who = a->account;
        if (hasHost) who += L"@" + host;
    }

    if (!Launch(exe, args))
    {
        wchar_t buf[64];
        _snwprintf(buf, 64, L"终端启动失败（%lu）", (unsigned long)GetLastError());
        buf[63] = L'\0';
        UiSetToast(buf);
        return;
    }

    if (who.empty()) UiSetToast(L"asanshell 已拉起（没选账号，直接进终端）");
    else             UiSetToast(L"asanshell 已拉起：" + who);
}

void ToolRunShell()
{
    ToolRunShellFor(AccSelectedIndex());
}

void ToolOpenDir()
{
    std::wstring dir = ToolDir();
    if (!IsDir(dir)) CreateDirectoryW(dir.c_str(), nullptr);
    ShellExecuteW(g_hwnd, L"open", L"explorer.exe", dir.c_str(), nullptr, SW_SHOWNORMAL);
}

// ------------------------------------------------------------------ 写成本项目的快捷方式
// 芯片就挂在页签栏右边，点一下等于点工具；路径写进 projects.json，跟着项目跑
void ToolPinToProject()
{
    Project* p = ActiveProject();
    if (!p) return;

    std::wstring cast, shell;
    bool hasCast  = CastExe(&cast);
    bool hasShell = ShellExe(&shell);
    if (!hasCast && !hasShell) { ToolHint(); return; }

    int added = 0;
    auto already = [p](const std::wstring& target) {
        for (const Shortcut& s : p->shortcuts)
            if (_wcsicmp(s.target.c_str(), target.c_str()) == 0) return true;
        return false;
    };

    if (hasCast && !already(cast))
    {
        Shortcut s;
        s.name   = L"投屏";
        s.target = cast;
        s.kind   = 0;
        StoreAddShortcut(s);
        ++added;
    }
    if (hasShell && !already(shell))
    {
        Shortcut s;
        s.name   = L"终端";
        s.target = shell;
        s.kind   = 0;
        StoreAddShortcut(s);
        ++added;
    }

    UiSetToast(added > 0 ? L"已加到本项目快捷方式：投屏 / 终端"
                         : L"这两个工具已经在本项目的快捷方式里了");
}
