// FloatClock - 修改历史
// 记录策略：内容变了先挂起，到下一个整分钟才真正落一条，所以每分钟最多一条；
// 内容和上一条完全相同（拿去和文件末尾那条比，重启后也算）就什么都不写。
// 历史文件按「项目_页」分成 history\<项目id>_<页id>.jsonl，
// 一行一条 {"t":毫秒时间戳,"text":"全文"}，只追加不重写，全部保留。
#include "common.h"
#include <shellapi.h>
#include <uxtheme.h>
#include <cstdio>

#pragma comment(lib, "uxtheme.lib")

// ------------------------------------------------------------------ 挂起状态
static bool         g_histDirty      = false;   // 有改动还没记
static long long    g_histLastMinute = 0;       // 上一条属于哪一分钟
static std::wstring g_histLastText;             // 上一条的内容（去重用）
static std::wstring g_histLastKey;              // 上一条属于哪个「项目|页」

static std::wstring HistFileOf(const std::wstring& projectId, const std::wstring& pageId)
{
    return HistoryDir() + L"\\" + SafeFileName(projectId) + L"_" + SafeFileName(pageId) + L".jsonl";
}

void HistoryInit()
{
    HistoryDir();
    g_histDirty      = false;
    g_histLastKey.clear();
    g_histLastText.clear();
    g_histLastMinute = 0;
}

void HistoryTouch()
{
    g_histDirty = true;
}

// 历史文件末尾那一条（用来判断「有没有变」）。只在内存里没有基线时读一次
static bool LastEntry(const std::wstring& projectId, const std::wstring& pageId,
                      long long* t, std::wstring* text)
{
    std::wstring raw;
    if (!FileReadText(HistFileOf(projectId, pageId), &raw)) return false;

    // 从后往前找最后一条能解析出来的整行
    size_t end = raw.size();
    while (end > 0)
    {
        size_t nl    = raw.rfind(L'\n', end - 1);
        size_t start = (nl == std::wstring::npos) ? 0 : nl + 1;
        std::wstring line = raw.substr(start, end - start);
        if (!TrimStr(line).empty())
        {
            JsonValue v;
            if (JsonParse(line, &v) && v.type == JsonValue::Obj)
            {
                const JsonValue* tv = v.Get(L"t");
                const JsonValue* xv = v.Get(L"text");
                if (t)    *t    = (tv && tv->type == JsonValue::Num) ? (long long)tv->num : 0;
                if (text) *text = (xv && xv->type == JsonValue::Str) ? xv->str : std::wstring();
                return true;
            }
        }
        if (start == 0) break;
        end = start - 1;
    }
    return false;
}

static void WriteEntry(const std::wstring& projectId, const std::wstring& pageId,
                       const std::wstring& text)
{
    std::wstring line = L"{\"t\":" + FormatInt(NowMs()) +
                        L",\"text\":\"" + JsonEscape(text) + L"\"}\n";
    FileAppendText(HistFileOf(projectId, pageId), line);
}

void HistoryCapture(bool force)
{
    Project* p = ActiveProject();
    DocPage* g = ActivePage();
    if (!p || !g) return;

    std::wstring key  = p->id + L"|" + g->id;
    std::wstring text = g->text;

    // 内存里还没有这个「项目|页」的基线（刚启动、刚换数据目录）就去文件末尾捞一条，
    // 免得重启后又把同一份内容记一遍
    bool haveBaseline = (g_histLastKey == key);
    if (!haveBaseline)
    {
        long long    lastT = 0;
        std::wstring lastText;
        if (LastEntry(p->id, g->id, &lastT, &lastText))
        {
            g_histLastKey    = key;
            g_histLastText   = lastText;
            g_histLastMinute = lastT / 60000;
            haveBaseline     = true;
        }
    }

    // 和上一条一模一样：不记
    if (haveBaseline && text == g_histLastText)
    {
        g_histDirty = false;
        return;
    }
    // 一次都没改过（比如只是打开看看、换了个页），历史里没什么可加的
    if (!g_histDirty) return;
    // 空白页第一次出现，也没必要留一条空的
    if (!haveBaseline && text.empty())
    {
        g_histDirty = false;
        return;
    }
    // 同一分钟只留一条；force（切页/切项目/退出）绕过这条，但「没变化」照样不记
    if (!force && haveBaseline)
    {
        if (NowMs() / 60000 <= g_histLastMinute) return;
    }

    WriteEntry(p->id, g->id, text);
    g_histLastKey    = key;
    g_histLastText   = text;
    g_histLastMinute = NowMs() / 60000;
    g_histDirty      = false;
}

void HistoryTick()
{
    if (!g_histDirty) return;
    HistoryCapture(false);
}

void HistoryFlush()
{
    HistoryCapture(true);
}

// ------------------------------------------------------------------ 读取
void HistoryLoad(const std::wstring& projectId, const std::wstring& pageId,
                 std::vector<HistEntry>* out)
{
    if (out) out->clear();
    if (!out) return;

    std::wstring raw;
    if (!FileReadText(HistFileOf(projectId, pageId), &raw)) return;

    size_t pos = 0;
    while (pos < raw.size())
    {
        size_t nl = raw.find(L'\n', pos);
        std::wstring line = (nl == std::wstring::npos) ? raw.substr(pos) : raw.substr(pos, nl - pos);
        pos = (nl == std::wstring::npos) ? raw.size() : nl + 1;
        if (TrimStr(line).empty()) continue;

        JsonValue v;
        if (!JsonParse(line, &v) || v.type != JsonValue::Obj) continue;
        const JsonValue* t  = v.Get(L"t");
        const JsonValue* tx = v.Get(L"text");
        HistEntry e;
        if (t && t->type == JsonValue::Num) e.t = (long long)t->num;
        if (tx && tx->type == JsonValue::Str) e.text = tx->str;
        out->push_back(std::move(e));
    }
}

long long HistoryBytesTotal()
{
    long long total = 0;
    std::wstring dir = HistoryDir();
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*.jsonl").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do
    {
        total += FileSizeOf(dir + L"\\" + fd.cFileName);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return total;
}

void HistoryClearForActive()
{
    Project* p = ActiveProject();
    DocPage* g = ActivePage();
    if (!p || !g) return;

    std::wstring file = HistFileOf(p->id, g->id);
    if (!FileExists(file)) { UiSetToast(L"这一页还没有历史"); return; }

    std::wstring msg = L"清空「" + g->name + L"」的全部修改历史？\n\n仅删除历史快照，当前内容不受影响，但历史不可恢复。";
    if (MessageBoxW(g_hwnd, msg.c_str(), L"FloatClock", MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) != IDYES)
        return;

    DeleteFileW(file.c_str());
    g_histLastText.clear();
    g_histLastKey.clear();
    g_histLastMinute = 0;
    UiSetToast(L"历史已清空");
    if (g_histWndAlive()) HistoryRefresh();
}

// ------------------------------------------------------------------ 历史窗口
static const wchar_t* kHistClass = L"FloatClockHistory";

static HWND g_hHist      = nullptr;
static HWND g_hList      = nullptr;
static HWND g_hText      = nullptr;
static HWND g_hInfo      = nullptr;
static HWND g_hBtnCopy   = nullptr;
static HWND g_hBtnBack   = nullptr;
static HWND g_hBtnClear  = nullptr;
static HWND g_hBtnClose  = nullptr;

static std::vector<HistEntry> g_histList;
static int      g_histSel   = 0;
static HFONT    g_histFont  = nullptr;
static HFONT    g_histMonof = nullptr;
static HBRUSH   g_histBg    = nullptr;
static HBRUSH   g_histField = nullptr;
static std::wstring g_histTitle;

static void CopyToClipboard(HWND owner, const std::wstring& text)
{
    if (!OpenClipboard(owner)) return;
    EmptyClipboard();
    size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (h)
    {
        void* p = GlobalLock(h);
        if (p)
        {
            memcpy(p, text.c_str(), bytes);
            GlobalUnlock(h);
            SetClipboardData(CF_UNICODETEXT, h);
        }
        else
        {
            GlobalFree(h);
        }
    }
    CloseClipboard();
}

static std::wstring StampOf(long long ms)
{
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
    _snwprintf(buf, 64, L"%02d-%02d %02d:%02d:%02d",
               st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    buf[63] = L'\0';
    return buf;
}

static void HistRelayout(HWND wnd)
{
    if (!g_hList) return;
    RECT rc;
    GetClientRect(wnd, &rc);
    int s = (int)(g_s < 1.0f ? 1.0f : g_s);
    int pad    = 10 * s;
    int leftW  = 200 * s;
    int infoH  = 22 * s;
    int btnH   = 30 * s;
    int gap    = 8 * s;

    MoveWindow(g_hInfo, pad, pad, rc.right - pad * 2, infoH, TRUE);

    int top    = pad + infoH + gap;
    int bottom = rc.bottom - pad - btnH - gap;
    int w      = rc.right - pad * 2;

    MoveWindow(g_hList, pad, top, leftW, bottom - top, TRUE);
    MoveWindow(g_hText, pad + leftW + gap, top, w - leftW - gap, bottom - top, TRUE);

    int y = bottom + gap;
    int bw = 96 * s;
    int x = rc.right - pad - bw;
    MoveWindow(g_hBtnClose, x, y, bw, btnH, TRUE); x -= bw + gap;
    MoveWindow(g_hBtnBack,  x, y, bw, btnH, TRUE); x -= bw + gap;
    MoveWindow(g_hBtnClear, x, y, bw, btnH, TRUE); x -= bw + gap;
    MoveWindow(g_hBtnCopy,  x, y, bw, btnH, TRUE);
}

static void HistShowEntry(int index)
{
    if (!g_hText) return;
    std::wstring body;
    if (index >= 0 && index < (int)g_histList.size()) body = g_histList[(size_t)index].text;
    // EDIT 控件要把 \n 变成 \r\n
    std::wstring crlf;
    crlf.reserve(body.size() + 64);
    for (wchar_t c : body)
    {
        if (c == L'\n') crlf += L"\r\n";
        else crlf += c;
    }
    SetWindowTextW(g_hText, crlf.c_str());
}

void HistoryRefresh()
{
    if (!g_hList) return;

    Project* p = ActiveProject();
    DocPage* g = ActivePage();
    g_histList.clear();
    if (p && g) HistoryLoad(p->id, g->id, &g_histList);

    g_histTitle = L"修改历史 - " + (p ? p->name : std::wstring()) + L" / " + (g ? g->name : std::wstring());
    SetWindowTextW(g_hHist, g_histTitle.c_str());

    SendMessageW(g_hList, LB_RESETCONTENT, 0, 0);
    for (size_t i = 0; i < g_histList.size(); ++i)
    {
        std::wstring label = StampOf(g_histList[i].t) + L"   " +
                             FormatInt(LineCountOf(g_histList[i].text)) + L" 行";
        SendMessageW(g_hList, LB_ADDSTRING, 0, (LPARAM)label.c_str());
    }

    std::wstring info = L"共 " + FormatInt((long long)g_histList.size()) + L" 条，每分钟最多记一条；历史目录 " + HistoryDir();
    SetWindowTextW(g_hInfo, info.c_str());

    if (!g_histList.empty())
    {
        g_histSel = (int)g_histList.size() - 1;
        SendMessageW(g_hList, LB_SETCURSEL, (WPARAM)g_histSel, 0);
        HistShowEntry(g_histSel);
    }
    else
    {
        g_histSel = -1;
        SetWindowTextW(g_hText,
                       L"这一页还没有历史记录。\r\n\r\n"
                       L"只要你改过内容，从下一分钟开始就会自动留档；每分钟最多一条，全部保留。");
    }
    HistRelayout(g_hHist);
}

static LRESULT CALLBACK HistProc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_CREATE:
    {
        int s = (int)(g_s < 1.0f ? 1.0f : g_s);
        g_histFont = CreateFontW(-12 * s, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                                 OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                 DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
        g_histMonof = CreateFontW(-12 * s, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                                  OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                  FIXED_PITCH | FF_MODERN, L"Consolas");

        g_hInfo = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFTNOWORDWRAP,
                                  0, 0, 0, 0, wnd, nullptr, g_hInst, nullptr);

        g_hList = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                                  WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
                                  0, 0, 0, 0, wnd, (HMENU)1001, g_hInst, nullptr);

        g_hText = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                  WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL |
                                  ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | ES_AUTOHSCROLL,
                                  0, 0, 0, 0, wnd, (HMENU)1002, g_hInst, nullptr);

        g_hBtnCopy  = CreateWindowExW(0, L"BUTTON", L"复制此版本", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                      0, 0, 0, 0, wnd, (HMENU)1003, g_hInst, nullptr);
        g_hBtnBack  = CreateWindowExW(0, L"BUTTON", L"恢复此版本", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                      0, 0, 0, 0, wnd, (HMENU)1004, g_hInst, nullptr);
        g_hBtnClear = CreateWindowExW(0, L"BUTTON", L"清空历史", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                      0, 0, 0, 0, wnd, (HMENU)1005, g_hInst, nullptr);
        g_hBtnClose = CreateWindowExW(0, L"BUTTON", L"关闭", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                      0, 0, 0, 0, wnd, (HMENU)1006, g_hInst, nullptr);

        SendMessageW(g_hInfo, WM_SETFONT, (WPARAM)g_histFont, TRUE);
        SendMessageW(g_hList, WM_SETFONT, (WPARAM)g_histFont, TRUE);
        SendMessageW(g_hText, WM_SETFONT, (WPARAM)g_histMonof, TRUE);
        SendMessageW(g_hBtnCopy,  WM_SETFONT, (WPARAM)g_histFont, TRUE);
        SendMessageW(g_hBtnBack,  WM_SETFONT, (WPARAM)g_histFont, TRUE);
        SendMessageW(g_hBtnClear, WM_SETFONT, (WPARAM)g_histFont, TRUE);
        SendMessageW(g_hBtnClose, WM_SETFONT, (WPARAM)g_histFont, TRUE);

        g_histBg    = CreateSolidBrush(RGB(247, 247, 249));
        g_histField = CreateSolidBrush(RGB(255, 255, 255));

        // 只读 EDIT 默认不吃 Ctrl+C 之外的上下文菜单，深色滚动条交给系统主题
        SetWindowTheme(g_hText, L"Explorer", nullptr);
        HistoryRefresh();
        return 0;
    }

    case WM_SIZE:
        HistRelayout(wnd);
        return 0;

    case WM_CTLCOLORSTATIC:
        SetBkColor((HDC)wp, RGB(247, 247, 249));
        SetTextColor((HDC)wp, RGB(60, 60, 68));
        if ((HWND)lp == g_hText)
        {
            SetBkColor((HDC)wp, RGB(255, 255, 255));
            SetTextColor((HDC)wp, RGB(30, 30, 34));
            return (LRESULT)g_histField;
        }
        return (LRESULT)g_histBg;

    case WM_CTLCOLOREDIT:
        SetBkColor((HDC)wp, RGB(255, 255, 255));
        SetTextColor((HDC)wp, RGB(30, 30, 34));
        return (LRESULT)g_histField;

    case WM_CTLCOLORLISTBOX:
        SetBkColor((HDC)wp, RGB(255, 255, 255));
        SetTextColor((HDC)wp, RGB(30, 30, 34));
        return (LRESULT)g_histField;

    case WM_ERASEBKGND:
    {
        RECT rc;
        GetClientRect(wnd, &rc);
        FillRect((HDC)wp, &rc, g_histBg);
        return 1;
    }

    case WM_COMMAND:
    {
        int id   = LOWORD(wp);
        int code = HIWORD(wp);

        if (id == 1001 && code == LBN_SELCHANGE)
        {
            int sel = (int)SendMessageW(g_hList, LB_GETCURSEL, 0, 0);
            if (sel >= 0)
            {
                g_histSel = sel;
                HistShowEntry(sel);
            }
            return 0;
        }

        if (id == 1003)   // 复制
        {
            if (g_histSel >= 0 && g_histSel < (int)g_histList.size())
            {
                CopyToClipboard(wnd, g_histList[(size_t)g_histSel].text);
                UiSetStatus(L"历史版本已复制到剪贴板");
            }
            return 0;
        }

        if (id == 1004)   // 恢复
        {
            if (g_histSel >= 0 && g_histSel < (int)g_histList.size())
            {
                std::wstring when = StampOf(g_histList[(size_t)g_histSel].t);
                std::wstring msg  = L"用 " + when + L" 这一版覆盖编辑器里的内容？\n\n"
                                    L"当前内容不会被丢掉——它已经记进历史了。";
                if (MessageBoxW(wnd, msg.c_str(), L"FloatClock", MB_ICONQUESTION | MB_YESNO) == IDYES)
                {
                    DocSetText(g_histList[(size_t)g_histSel].text);
                    StoreSyncActiveText();
                    StoreSaveNow();
                    HistoryTouch();          // 恢复也是一次改动，得留档
                    HistoryCapture(true);
                    RepaintNow();
                    UiSetToast(L"已恢复到 " + when);
                }
            }
            return 0;
        }

        if (id == 1005)   // 清空
        {
            HistoryClearForActive();
            HistoryRefresh();
            return 0;
        }

        if (id == 1006 || id == IDCANCEL)
        {
            DestroyWindow(wnd);
            return 0;
        }
        return 0;
    }

    case WM_CLOSE:
        DestroyWindow(wnd);
        return 0;

    case WM_DESTROY:
        g_hHist = nullptr;
        g_hList = g_hText = g_hInfo = nullptr;
        g_hBtnCopy = g_hBtnBack = g_hBtnClear = g_hBtnClose = nullptr;
        if (g_histFont)  { DeleteObject(g_histFont);  g_histFont = nullptr; }
        if (g_histMonof) { DeleteObject(g_histMonof); g_histMonof = nullptr; }
        if (g_histBg)    { DeleteObject(g_histBg);    g_histBg = nullptr; }
        if (g_histField) { DeleteObject(g_histField); g_histField = nullptr; }
        return 0;
    }
    return DefWindowProcW(wnd, msg, wp, lp);
}

bool g_histWndAlive()
{
    return g_hHist && IsWindow(g_hHist);
}

void HistoryShowForActive()
{
    if (g_histWndAlive())
    {
        HistoryRefresh();
        ShowWindow(g_hHist, SW_SHOW);
        SetForegroundWindow(g_hHist);
        return;
    }

    static bool registered = false;
    if (!registered)
    {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize        = sizeof(wc);
        wc.style         = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc   = HistProc;
        wc.hInstance     = g_hInst;
        wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = nullptr;
        wc.lpszClassName = kHistClass;
        if (!RegisterClassExW(&wc)) return;
        registered = true;
    }

    int w = (int)(820 * g_s);
    int h = (int)(560 * g_s);
    RECT work;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int x = work.left + ((work.right - work.left) - w) / 2;
    int y = work.top + ((work.bottom - work.top) - h) / 2;

    g_hHist = CreateWindowExW(0, kHistClass, L"修改历史",
                              WS_OVERLAPPEDWINDOW,
                              x, y, w, h, nullptr, nullptr, g_hInst, nullptr);
    if (!g_hHist) return;

    ShowWindow(g_hHist, SW_SHOW);
    UpdateWindow(g_hHist);
    SetForegroundWindow(g_hHist);
}

void HistoryWindowClose()
{
    if (g_histWndAlive()) DestroyWindow(g_hHist);
}
