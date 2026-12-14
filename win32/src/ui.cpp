// 阿三信息（AsanInfo）- 交互层：命中测试、搜索、提示条
#include "common.h"
#include <algorithm>
#include <cwctype>

// ------------------------------------------------------------------ 提示
void UiSetToast(const std::wstring& text)
{
    g_ui.toast      = text;
    g_ui.toastUntil = GetTickCount() + 1400;
    if (g_hwnd) SetTimer(g_hwnd, 1, 200, nullptr);
    RepaintNow();
}

void UiSetStatus(const std::wstring& text)
{
    g_ui.status      = text;
    g_ui.statusUntil = GetTickCount() + 1600;
    if (g_hwnd) SetTimer(g_hwnd, 1, 200, nullptr);
    RepaintNow();
}

// ------------------------------------------------------------------ 命中测试
int UiProjectRowAt(float x, float y, int* index)
{
    if (index) *index = -1;
    if (g_lay.mini) return -1;
    if (x < g_lay.list.left || x > g_lay.list.right) return -1;
    if (y < g_lay.list.top || y > g_lay.list.bottom) return -1;

    float rel = y - g_lay.list.top + (float)g_ui.listScroll;
    int i = (int)(rel / kRowH);
    if (i < 0 || i >= (int)g_store.projects.size()) return -1;
    if (index) *index = i;
    return i;
}

int UiButtonAt(float x, float y)
{
    auto in = [&](const D2D1_RECT_F& r) {
        return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
    };

    if (g_lay.mini)
    {
        return in(g_lay.miniBtn) ? kBtnExpand : kBtnNone;
    }

    if (in(g_lay.btnMenu))     return kBtnMenu;
    if (in(g_lay.btnCollapse)) return kBtnCollapse;
    if (in(g_lay.btnScope))    return kBtnScope;
    if (in(g_lay.btnNew))      return kBtnNewProject;
    if (in(g_lay.btnCopyAll))  return kBtnCopyAll;
    if (in(g_lay.btnExportOne)) return kBtnExportOne;
    if (in(g_lay.btnExportAll)) return kBtnExportAll;
    if (in(g_lay.btnAddPage))  return kBtnAddPage;
    if (in(g_lay.accTab))      return kBtnAccTab;
    return kBtnNone;
}

// 命中页签返回索引，命中末尾「+」返回 -2，命中左边常驻「账号」返回 -3，都不中 -1
int UiPageTabAt(float x, float y)
{
    if (g_lay.mini) return -1;
    if (y < g_lay.pageBar.top || y > g_lay.pageBar.bottom) return -1;
    if (x < g_lay.pageBar.left || x > g_lay.pageBar.right) return -1;

    if (x >= g_lay.accTab.left && x <= g_lay.accTab.right &&
        y >= g_lay.accTab.top  && y <= g_lay.accTab.bottom) return -3;

    if (x >= g_lay.btnAddPage.left && x <= g_lay.btnAddPage.right) return -2;

    for (size_t i = 0; i < g_lay.pageTabs.size(); ++i)
    {
        const D2D1_RECT_F& r = g_lay.pageTabs[i];
        if (x >= r.left && x <= r.right) return (int)i;
    }
    return -1;
}

// 快捷方式芯片：命中返回芯片序号（写 *outShortcut 为 shortcuts 下标），「快捷」返回 -2
int UiQuickChipAt(float x, float y, int* outShortcut)
{
    if (outShortcut) *outShortcut = -1;
    if (g_lay.mini) return -1;
    if (y < g_lay.btnQuick.top - 2 || y > g_lay.btnQuick.bottom + 2) return -1;

    if (x >= g_lay.btnQuick.left && x <= g_lay.btnQuick.right) return -2;

    for (size_t i = 0; i < g_lay.quickChips.size(); ++i)
    {
        const D2D1_RECT_F& r = g_lay.quickChips[i];
        if (x >= r.left && x <= r.right)
        {
            if (outShortcut) *outShortcut = g_lay.quickIdx[i];
            return (int)i;
        }
    }
    return -1;
}

// ------------------------------------------------------------------ 搜索
static std::wstring ToLower(const std::wstring& s)
{
    std::wstring out = s;
    for (wchar_t& c : out) c = (wchar_t)towlower((wint_t)c);
    return out;
}

static void ScanHits(const std::wstring& body, const std::wstring& needle,
                     std::vector<std::pair<size_t, size_t>>* out)
{
    if (needle.empty() || body.empty()) return;
    std::wstring hay = ToLower(body);
    std::wstring low = ToLower(needle);

    size_t pos = 0;
    while (pos + low.size() <= hay.size())
    {
        size_t hit = hay.find(low, pos);
        if (hit == std::wstring::npos) break;
        out->push_back({ hit, hit + low.size() });
        pos = hit + low.size();
    }
}

int MatchCountOf(const std::wstring& body, const std::wstring& needle)
{
    std::vector<std::pair<size_t, size_t>> tmp;
    ScanHits(body, needle, &tmp);
    return (int)tmp.size();
}

void UiSearchRun()
{
    std::wstring query = g_search.edit.text;
    g_search.matches.clear();
    g_search.index = -1;
    g_search.query = query;

    if (!TrimStr(query).empty())
    {
        // 搜索范围只算当前页
        std::wstring body = DocGetText();
        if (!body.empty()) ScanHits(body, query, &g_search.matches);
    }

    g_ui.needRepaint = true;
    RepaintNow();
}

void UiGotoMatch(int index)
{
    if (g_search.matches.empty()) return;
    int count = (int)g_search.matches.size();
    int real = ((index % count) + count) % count;
    g_search.index = real;

    size_t from = g_search.matches[real].first;
    size_t to   = g_search.matches[real].second;
    g_doc.anchor = from;
    g_doc.caret  = to;
    DocEnsureCaretVisible();
    g_ui.needRepaint = true;
    RepaintNow();
}

void UiSearchStep(int dir)
{
    if (g_search.matches.empty()) return;
    int next = (g_search.index < 0) ? 0 : g_search.index + dir;
    UiGotoMatch(next);
}

void UiSearchClear()
{
    g_search.edit.text.clear();
    g_search.edit.caret = 0;
    g_search.matches.clear();
    g_search.index = -1;
    g_search.query.clear();
    g_ui.needRepaint = true;
    RepaintNow();
}
