// FloatClock - 鼠标 / 键盘 / 输入法
#include "common.h"
#include <imm.h>
#include <cwctype>
#include <algorithm>

extern void StartWindowDrag();

static bool InRect(const D2D1_RECT_F& r, float x, float y)
{
    return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
}

// 滚动条命中：0 不在 / 1 滑块上 / 2 滑块上方 / 3 滑块下方
static int ScrollHit(float x, float y, D2D1_RECT_F* outThumb)
{
    if (g_lay.mini) return 0;
    D2D1_RECT_F track, thumb;
    if (!DocScrollBarRects(&track, &thumb)) return 0;
    if (outThumb) *outThumb = thumb;

    // 槽只有 6px，左右各放宽 2px 便于点中
    if (x < track.left - 2.0f || x > track.right + 2.0f) return 0;
    if (y < track.top || y > track.bottom) return 0;
    if (y >= thumb.top && y <= thumb.bottom) return 1;
    return (y < thumb.top) ? 2 : 3;
}

static void CopyLineToClipboard(int line)
{
    if (line < 0 || line >= (int)g_doc.lines.size()) return;
    const std::wstring& text = g_doc.lines[line];
    if (text.empty()) return;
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
        else
        {
            GlobalFree(mem);
        }
    }
    CloseClipboard();
    UiSetToast(L"已复制第 " + FormatInt((long long)line + 1) + L" 行");
}

// 屏幕坐标下的编辑光标位置，供输入法定位候选窗
static POINT CaretScreenPos()
{
    POINT p = { 0, 0 };
    if (g_ui.focus == kFocusEditor && !g_lay.mini)
    {
        D2D1_POINT_2F cp = DocCaretPoint();
        p.x = (LONG)((g_lay.pad + g_lay.textArea.left + cp.x) * g_s);
        p.y = (LONG)((g_lay.pad + g_lay.textArea.top + cp.y + kLineH) * g_s);
    }
    else if (g_ui.focus == kFocusSearch)
    {
        p.x = (LONG)((g_lay.pad + g_lay.searchInput.left) * g_s);
        p.y = (LONG)((g_lay.pad + g_lay.search.bottom) * g_s);
    }
    else if (g_ui.focus == kFocusName)
    {
        p.x = (LONG)((g_lay.pad + g_lay.nameBox.left) * g_s);
        p.y = (LONG)((g_lay.pad + g_lay.nameBox.bottom) * g_s);
    }
    RECT wr;
    GetWindowRect(g_hwnd, &wr);
    p.x += wr.left;
    p.y += wr.top;
    return p;
}

void UpdateImeWindow()
{
    HIMC imc = ImmGetContext(g_hwnd);
    if (!imc) return;

    POINT p = CaretScreenPos();
    POINT client = p;
    ScreenToClient(g_hwnd, &client);

    COMPOSITIONFORM cf;
    ZeroMemory(&cf, sizeof(cf));
    cf.dwStyle       = CFS_POINT;
    cf.ptCurrentPos  = client;
    ImmSetCompositionWindow(imc, &cf);

    CANDIDATEFORM cand;
    ZeroMemory(&cand, sizeof(cand));
    cand.dwIndex       = 0;
    cand.dwStyle       = CFS_CANDIDATEPOS;
    cand.ptCurrentPos  = client;
    ImmSetCandidateWindow(imc, &cand);

    ImmReleaseContext(g_hwnd, imc);
}

// ------------------------------------------------------------------ 简单输入框
static void SimpleEditInsert(SimpleEdit& edit, const std::wstring& text)
{
    if (text.empty()) return;
    if (edit.caret < 0) edit.caret = 0;
    if (edit.caret > (int)edit.text.size()) edit.caret = (int)edit.text.size();
    edit.text.insert((size_t)edit.caret, text);
    edit.caret += (int)text.size();
}

static void SimpleEditBack(SimpleEdit& edit)
{
    if (edit.caret > 0 && !edit.text.empty())
    {
        edit.text.erase((size_t)(edit.caret - 1), 1);
        --edit.caret;
    }
}

static void SimpleEditDelete(SimpleEdit& edit)
{
    if (edit.caret >= 0 && edit.caret < (int)edit.text.size())
    {
        edit.text.erase((size_t)edit.caret, 1);
    }
}

// ------------------------------------------------------------------ 鼠标
void OnMouseMove(WPARAM wParam, LPARAM lParam)
{
    // 窗口拖动
    if (g_ui.dragging)
    {
        POINT p;
        GetCursorPos(&p);
        int dx = p.x - g_ui.dragMouse.x;
        int dy = p.y - g_ui.dragMouse.y;
        if (dx != 0 || dy != 0)
        {
            g_ui.dragMoved = true;
            SetWindowPos(g_hwnd, nullptr, g_ui.dragWin.left + dx, g_ui.dragWin.top + dy,
                         0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
        return;
    }

    D2D1_POINT_2F p = ToCard((float)GET_X_LPARAM(lParam), (float)GET_Y_LPARAM(lParam));
    LayoutCompute();

    // 拖动滚动条
    if (g_ui.scrollDrag)
    {
        D2D1_RECT_F track, thumb;
        if (!DocScrollBarRects(&track, &thumb))
        {
            g_ui.scrollDrag = false;
            ReleaseCapture();
            return;
        }
        float viewH  = track.bottom - track.top;
        float th     = thumb.bottom - thumb.top;
        float want   = p.y - g_ui.scrollGrabY;
        float maxTop = track.bottom - th;
        if (want < track.top) want = track.top;
        if (want > maxTop)    want = maxTop;
        DocScrollToRatio((viewH > th) ? (want - track.top) / (viewH - th) : 0.0f);
        RepaintAsync();         // 拖动时鼠标消息密集，必须合并
        return;
    }

    // 拖选
    if (g_ui.selectByDrag && g_ui.focus == kFocusEditor)
    {
        float y = p.y - g_lay.textArea.top;
        size_t pos = DocPosAtPoint(p.x - g_lay.textArea.left, y, nullptr);
        g_doc.caret = pos;
        DocEnsureCaretVisible();
        RepaintNow();
        return;
    }

    int btn = UiButtonAt(p.x, p.y);
    int proj = -1;
    if (!g_lay.mini) UiProjectRowAt(p.x, p.y, &proj);

    int gutter = -1;
    if (!g_lay.mini && p.x >= g_lay.gutter.left && p.x < g_lay.gutter.right &&
        p.y >= g_lay.textArea.top && p.y <= g_lay.textArea.bottom)
    {
        DocGutterLineAt(p.y - g_lay.textArea.top, &gutter);
    }

    bool overScroll = ScrollHit(p.x, p.y, nullptr) != 0;

    int pageTab = UiPageTabAt(p.x, p.y);
    if (pageTab < 0) pageTab = -1;

    bool changed = false;
    if (g_ui.hoverBtn != btn)        { g_ui.hoverBtn = btn; changed = true; }
    if (g_ui.hoverProj != proj)      { g_ui.hoverProj = proj; changed = true; }
    if (g_ui.hoverGutter != gutter)  { g_ui.hoverGutter = gutter; changed = true; }
    if (g_ui.hoverScroll != overScroll) { g_ui.hoverScroll = overScroll; changed = true; }
    if (g_ui.hoverPage != pageTab)   { g_ui.hoverPage = pageTab; changed = true; }
    if (changed) RepaintNow();
}

void OnLButtonDown(WPARAM wParam, LPARAM lParam)
{
    SetFocus(g_hwnd);
    LayoutCompute();

    D2D1_POINT_2F p = ToCard((float)GET_X_LPARAM(lParam), (float)GET_Y_LPARAM(lParam));
    bool shift = (wParam & MK_SHIFT) != 0;

    int btn = UiButtonAt(p.x, p.y);
    if (btn != kBtnNone)
    {
        switch (btn)
        {
        case kBtnMenu:        ShowWindowMenu(); break;
        case kBtnCollapse:    ToggleCollapsed(true); break;
        case kBtnExpand:      ToggleCollapsed(false); break;
        case kBtnScope:
            g_search.scopeAll = !g_search.scopeAll;
            UiSearchRun();
            UiSetToast(g_search.scopeAll ? L"范围：全部项目，左栏显示命中数" : L"范围：当前项目");
            break;
        case kBtnNewProject:  StoreAddProject(); break;
        case kBtnAddPage:     StoreAddPage(); break;
        case kBtnCopyAll:
        {
            std::wstring body = DocGetText();
            if (TrimStr(body).empty())
            {
                UiSetToast(L"当前页还是空的");
                break;
            }
            if (!OpenClipboard(g_hwnd)) break;
            EmptyClipboard();
            size_t bytes = (body.size() + 1) * sizeof(wchar_t);
            HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
            if (mem)
            {
                void* dst = GlobalLock(mem);
                if (dst)
                {
                    memcpy(dst, body.c_str(), bytes);
                    GlobalUnlock(mem);
                    SetClipboardData(CF_UNICODETEXT, mem);
                }
            }
            CloseClipboard();
            UiSetToast(L"已复制当前页全文");
            break;
        }
        case kBtnExportOne:   DoExport(false); break;
        case kBtnExportAll:   DoExport(true); break;
        default: break;
        }
        RepaintNow();
        return;
    }

    if (g_lay.mini)
    {
        StartWindowDrag();
        return;
    }

    // 搜索框
    if (InRect(g_lay.search, p.x, p.y))
    {
        g_ui.focus = kFocusSearch;
        g_search.edit.active = true;
        float x = p.x - g_lay.searchInput.left;
        int caret = 0;
        float acc = 0.0f;
        while (caret < (int)g_search.edit.text.size())
        {
            float cw = CharAdvPublic(g_search.edit.text[caret]);
            if (acc + cw * 0.5f > x) break;
            acc += cw;
            ++caret;
        }
        g_search.edit.caret = caret;
        RepaintNow();
        return;
    }

    // 项目名
    if (InRect(g_lay.nameBox, p.x, p.y))
    {
        g_ui.focus = kFocusName;
        Project* proj = ActiveProject();
        g_nameEdit.text  = proj ? proj->name : L"";
        g_nameEdit.caret = (int)g_nameEdit.text.size();
        g_nameEdit.active = true;
        RepaintNow();
        return;
    }

    // 页签
    int tab = UiPageTabAt(p.x, p.y);
    if (tab == -2)
    {
        StoreAddPage();
        return;
    }
    if (tab >= 0 && tab < (int)g_lay.pageIds.size())
    {
        g_ui.focus = kFocusEditor;
        StoreSelectPage(g_lay.pageIds[(size_t)tab]);
        return;
    }

    // 项目行
    int index = -1;
    if (UiProjectRowAt(p.x, p.y, &index) >= 0)
    {
        StoreSelect(g_store.projects[index].id);
        g_ui.focus = kFocusEditor;
        RepaintNow();
        return;
    }

    // 行号槽：点一下就复制整行
    if (p.x >= g_lay.gutter.left && p.x < g_lay.gutter.right &&
        p.y >= g_lay.textArea.top && p.y <= g_lay.textArea.bottom)
    {
        int line = 0;
        DocGutterLineAt(p.y - g_lay.textArea.top, &line);
        CopyLineToClipboard(line);
        return;
    }

    // 滚动条：滑块上按下进入拖动，槽上点击翻页
    D2D1_RECT_F thumb;
    int hitScroll = ScrollHit(p.x, p.y, &thumb);
    if (hitScroll == 1)
    {
        g_ui.scrollDrag  = true;
        g_ui.scrollGrabY = p.y - thumb.top;
        SetCapture(g_hwnd);
        RepaintNow();
        return;
    }
    if (hitScroll == 2 || hitScroll == 3)
    {
        float viewH = g_lay.textArea.bottom - g_lay.textArea.top;
        DocScrollBy((hitScroll == 2 ? -1 : 1) * (int)(viewH * 0.9f));
        RepaintNow();
        return;
    }

    // 编辑器
    if (InRect(g_lay.editor, p.x, p.y) || InRect(g_lay.textArea, p.x, p.y))
    {
        g_ui.focus = kFocusEditor;
        size_t pos = DocPosAtPoint(p.x - g_lay.textArea.left, p.y - g_lay.textArea.top, nullptr);
        DocSetCaret(pos, shift);
        g_ui.selectByDrag = true;
        SetCapture(g_hwnd);
        RepaintNow();
        return;
    }

    // 标题栏空白处：拖动
    if (InRect(g_lay.title, p.x, p.y))
    {
        StartWindowDrag();
        return;
    }
}

void OnLButtonUp(WPARAM, LPARAM)
{
    if (g_ui.dragging)
    {
        g_ui.dragging = false;
        ReleaseCapture();
        RECT rc;
        GetWindowRect(g_hwnd, &rc);
        g_cfg.x = rc.left;
        g_cfg.y = rc.top;
        SaveConfigNow();
    }
    if (g_ui.selectByDrag)
    {
        g_ui.selectByDrag = false;
        ReleaseCapture();
    }
    if (g_ui.scrollDrag)
    {
        g_ui.scrollDrag = false;
        ReleaseCapture();
        RepaintNow();
    }
}

void OnLButtonDblClk(WPARAM wParam, LPARAM lParam)
{
    LayoutCompute();
    D2D1_POINT_2F p = ToCard((float)GET_X_LPARAM(lParam), (float)GET_Y_LPARAM(lParam));
    if (g_lay.mini) { StartWindowDrag(); return; }

    // 双击页签 → 就地改名
    int tab = UiPageTabAt(p.x, p.y);
    if (tab >= 0 && tab < (int)g_lay.pageIds.size())
    {
        Project* proj = ActiveProject();
        DocPage* g = FindPage(proj, g_lay.pageIds[(size_t)tab]);
        if (g)
        {
            if (g->id != g_store.activePageId) StoreSelectPage(g->id);
            g_pageEdit.text   = g->name;
            g_pageEdit.caret  = (int)g_pageEdit.text.size();
            g_pageEdit.active = true;
            g_ui.focus        = kFocusPageName;
            RepaintNow();
        }
        return;
    }

    if (!InRect(g_lay.editor, p.x, p.y) && !InRect(g_lay.textArea, p.x, p.y)) return;

    g_ui.focus = kFocusEditor;
    int line = 0;
    size_t pos = DocPosAtPoint(p.x - g_lay.textArea.left, p.y - g_lay.textArea.top, &line);

    size_t from = pos, to = pos;
    DocWordAt(pos, &from, &to);
    if (from == to) return;

    std::wstring full = DocGetText();
    std::wstring frag = (to <= full.size()) ? full.substr(from, to - from) : L"";

    // 账号 a/b 整对选中；链接和普通词保持单词选择
    if (frag.find(L"://") == std::wstring::npos && frag.find(L'/') != std::wstring::npos)
    {
        g_doc.anchor = from;
        g_doc.caret  = to;
    }
    else
    {
        // 退回「单词」粒度
        size_t a = pos, b = pos;
        auto wordChar = [](wchar_t c) { return iswalnum((wint_t)c) || c == L'_' || c == L'-' || c == L'.'; };
        while (a > 0 && a - 1 < full.size() && wordChar(full[a - 1])) --a;
        while (b < full.size() && wordChar(full[b])) ++b;
        g_doc.anchor = a;
        g_doc.caret  = b;
    }
    RepaintNow();
}

void OnRButtonUp(WPARAM, LPARAM lParam)
{
    LayoutCompute();
    D2D1_POINT_2F p = ToCard((float)GET_X_LPARAM(lParam), (float)GET_Y_LPARAM(lParam));

    if (!g_lay.mini)
    {
        // 页签右键：新建 / 重命名 / 删除 / 左右移
        int tab = UiPageTabAt(p.x, p.y);
        if (tab >= 0 && tab < (int)g_lay.pageIds.size())
        {
            ShowPageMenu(tab);
            return;
        }

        // 项目行右键：重命名 / 删除 / 复制
        int index = -1;
        if (UiProjectRowAt(p.x, p.y, &index) >= 0)
        {
            ShowProjectMenu(index);
            return;
        }

        if (InRect(g_lay.editor, p.x, p.y) || InRect(g_lay.textArea, p.x, p.y))
        {
            ShowEditorMenu(p.x, p.y);
            return;
        }
    }
    ShowWindowMenu();
}

void OnMouseWheel(WPARAM wParam, LPARAM lParam)
{
    LayoutCompute();
    POINT screen = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
    ScreenToClient(g_hwnd, &screen);
    D2D1_POINT_2F p = ToCard((float)screen.x, (float)screen.y);

    int delta = GET_WHEEL_DELTA_WPARAM(wParam);
    int steps = delta / WHEEL_DELTA;

    if (!g_lay.mini)
    {
        if (InRect(g_lay.editor, p.x, p.y) || InRect(g_lay.textArea, p.x, p.y))
        {
            // 连续滚轮消息合并，只画最后一帧；滚到顶/底时不再空转重绘
            if (DocScrollBy(-(int)((float)steps * kLineH * 3.0f))) RepaintAsync();
            return;
        }
        if (InRect(g_lay.list, p.x, p.y))
        {
            float viewRows = (g_lay.list.bottom - g_lay.list.top) / kRowH;
            int maxScroll = (int)std::max(0.0f, (float)g_store.projects.size() * kRowH - viewRows * kRowH);
            g_ui.listScroll -= steps * (int)kRowH * 2;
            if (g_ui.listScroll < 0) g_ui.listScroll = 0;
            if (g_ui.listScroll > maxScroll) g_ui.listScroll = maxScroll;
            RepaintAsync();
            return;
        }
        if (InRect(g_lay.pageBar, p.x, p.y) && g_lay.pageScrollMax > 0.0f)
        {
            // 页签放不下时，滚轮横向滚
            g_ui.pageScroll -= (float)steps * 44.0f;
            if (g_ui.pageScroll < 0.0f) g_ui.pageScroll = 0.0f;
            if (g_ui.pageScroll > g_lay.pageScrollMax) g_ui.pageScroll = g_lay.pageScrollMax;
            RepaintAsync();
            return;
        }
        if (InRect(g_lay.title, p.x, p.y))
        {
            g_cfg.opacity += steps * 5;
            if (g_cfg.opacity < 25)  g_cfg.opacity = 25;
            if (g_cfg.opacity > 100) g_cfg.opacity = 100;
            SaveConfigNow();
            RepaintNow();
        }
    }
}

// ------------------------------------------------------------------ 键盘
static void MoveSimpleCaret(SimpleEdit& edit, int delta)
{
    edit.caret += delta;
    if (edit.caret < 0) edit.caret = 0;
    if (edit.caret > (int)edit.text.size()) edit.caret = (int)edit.text.size();
}

LRESULT OnKeyDown(WPARAM wParam, LPARAM)
{
    bool ctrl  = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;

    // 全局：Ctrl+F 聚焦搜索
    if (ctrl && (wParam == 'F' || wParam == 'f'))
    {
        g_ui.focus = kFocusSearch;
        g_search.edit.active = true;
        g_search.edit.caret  = (int)g_search.edit.text.size();
        RepaintNow();
        return 0;
    }

    if (g_ui.focus == kFocusSearch)
    {
        switch (wParam)
        {
        case VK_RETURN:
            UiSearchStep(shift ? -1 : 1);
            return 0;
        case VK_ESCAPE:
            UiSearchClear();
            g_ui.focus = kFocusEditor;
            RepaintNow();
            return 0;
        case VK_BACK:
            SimpleEditBack(g_search.edit);
            UiSearchRun();
            return 0;
        case VK_DELETE:
            SimpleEditDelete(g_search.edit);
            UiSearchRun();
            return 0;
        case VK_LEFT:   MoveSimpleCaret(g_search.edit, -1); RepaintNow(); return 0;
        case VK_RIGHT:  MoveSimpleCaret(g_search.edit, 1);  RepaintNow(); return 0;
        case VK_HOME:   g_search.edit.caret = 0; RepaintNow(); return 0;
        case VK_END:    g_search.edit.caret = (int)g_search.edit.text.size(); RepaintNow(); return 0;
        default: break;
        }
        return 0;
    }

    if (g_ui.focus == kFocusName)
    {
        switch (wParam)
        {
        case VK_RETURN:
            StoreRenameActive(g_nameEdit.text);
            g_ui.focus = kFocusEditor;
            RepaintNow();
            return 0;
        case VK_ESCAPE:
        {
            Project* p = ActiveProject();
            g_nameEdit.text  = p ? p->name : L"";
            g_nameEdit.caret = (int)g_nameEdit.text.size();
            g_ui.focus = kFocusEditor;
            RepaintNow();
            return 0;
        }
        case VK_BACK:
            SimpleEditBack(g_nameEdit);
            RepaintNow();
            return 0;
        case VK_DELETE:
            SimpleEditDelete(g_nameEdit);
            RepaintNow();
            return 0;
        case VK_LEFT:  MoveSimpleCaret(g_nameEdit, -1); RepaintNow(); return 0;
        case VK_RIGHT: MoveSimpleCaret(g_nameEdit, 1);  RepaintNow(); return 0;
        case VK_HOME:  g_nameEdit.caret = 0; RepaintNow(); return 0;
        case VK_END:   g_nameEdit.caret = (int)g_nameEdit.text.size(); RepaintNow(); return 0;
        default: break;
        }
        return 0;
    }

    if (g_ui.focus == kFocusPageName)
    {
        switch (wParam)
        {
        case VK_RETURN:
        {
            DocPage* g = ActivePage();
            StoreRenamePage(g ? g->id : std::wstring(), g_pageEdit.text);
            g_ui.focus = kFocusEditor;
            RepaintNow();
            return 0;
        }
        case VK_ESCAPE:
        {
            DocPage* g = ActivePage();
            g_pageEdit.text  = g ? g->name : L"";
            g_pageEdit.caret = (int)g_pageEdit.text.size();
            g_ui.focus = kFocusEditor;
            RepaintNow();
            return 0;
        }
        case VK_BACK:
            SimpleEditBack(g_pageEdit);
            RepaintNow();
            return 0;
        case VK_DELETE:
            SimpleEditDelete(g_pageEdit);
            RepaintNow();
            return 0;
        case VK_LEFT:  MoveSimpleCaret(g_pageEdit, -1); RepaintNow(); return 0;
        case VK_RIGHT: MoveSimpleCaret(g_pageEdit, 1);  RepaintNow(); return 0;
        case VK_HOME:  g_pageEdit.caret = 0; RepaintNow(); return 0;
        case VK_END:   g_pageEdit.caret = (int)g_pageEdit.text.size(); RepaintNow(); return 0;
        default: break;
        }
        return 0;
    }

    // 编辑区
    if (ctrl)
    {
        switch (wParam)
        {
        case 'A': DocSelectAll(); RepaintNow(); return 0;
        case 'C': DocCopy(); return 0;
        case 'X': DocCut(); RepaintNow(); return 0;
        case 'V': DocPaste(); RepaintNow(); return 0;
        case 'Z': DocUndo(); RepaintNow(); return 0;
        case 'Y': DocRedo(); RepaintNow(); return 0;
        default: break;
        }
    }

    switch (wParam)
    {
    case VK_LEFT:   DocMoveCaret(-1, shift, ctrl); RepaintNow(); return 0;
    case VK_RIGHT:  DocMoveCaret(1, shift, ctrl);  RepaintNow(); return 0;
    case VK_UP:     DocMoveLine(-1, shift); RepaintNow(); return 0;
    case VK_DOWN:   DocMoveLine(1, shift);  RepaintNow(); return 0;
    case VK_HOME:   DocHomeEnd(false, shift); RepaintNow(); return 0;
    case VK_END:    DocHomeEnd(true, shift);  RepaintNow(); return 0;
    case VK_PRIOR:  DocScrollBy(-(int)((g_lay.textArea.bottom - g_lay.textArea.top) * 0.9f)); RepaintNow(); return 0;
    case VK_NEXT:   DocScrollBy((int)((g_lay.textArea.bottom - g_lay.textArea.top) * 0.9f));  RepaintNow(); return 0;
    case VK_BACK:   DocBackspace(); RepaintNow(); return 0;
    case VK_DELETE: DocDeleteForward(); RepaintNow(); return 0;
    case VK_RETURN: DocInsert(L"\n"); RepaintNow(); return 0;
    case VK_TAB:    DocInsert(L"  "); RepaintNow(); return 0;
    case VK_ESCAPE: SetFocus(nullptr); g_ui.focus = kFocusNone; RepaintNow(); return 0;
    default: break;
    }
    return 1;
}

void OnChar(WPARAM wParam)
{
    wchar_t ch = (wchar_t)wParam;
    if (ch < 0x20 && ch != L'\n') return;

    if (g_ui.focus == kFocusSearch)
    {
        if (ch == L'\n') return;
        SimpleEditInsert(g_search.edit, std::wstring(1, ch));
        UiSearchRun();
        return;
    }
    if (g_ui.focus == kFocusName)
    {
        if (ch == L'\n') return;
        SimpleEditInsert(g_nameEdit, std::wstring(1, ch));
        RepaintNow();
        return;
    }
    if (g_ui.focus == kFocusPageName)
    {
        if (ch == L'\n') return;
        SimpleEditInsert(g_pageEdit, std::wstring(1, ch));
        RepaintNow();
        return;
    }
    if (g_ui.focus == kFocusEditor)
    {
        if (ch == L'\r') ch = L'\n';
        if (ch == L'\n' || ch == L'\t') return;   // 交给 OnKeyDown 统一处理
        DocInsertChar(ch);
        RepaintNow();
    }
}

// ------------------------------------------------------------------ 输入法
void OnImeStartComposition()
{
    UpdateImeWindow();
    g_doc.composing.clear();
    RepaintNow();
}

void OnImeComposition(LPARAM lParam)
{
    HIMC imc = ImmGetContext(g_hwnd);
    if (!imc) return;

    if (lParam & GCS_RESULTSTR)
    {
        LONG bytes = ImmGetCompositionStringW(imc, GCS_RESULTSTR, nullptr, 0);
        if (bytes > 0)
        {
            std::wstring result((size_t)bytes / sizeof(wchar_t), L'\0');
            ImmGetCompositionStringW(imc, GCS_RESULTSTR, &result[0], bytes);
            g_doc.composing.clear();

            if (g_ui.focus == kFocusEditor)      DocInsert(result);
            else if (g_ui.focus == kFocusSearch) { SimpleEditInsert(g_search.edit, result); UiSearchRun(); }
            else if (g_ui.focus == kFocusName)   SimpleEditInsert(g_nameEdit, result);
            else if (g_ui.focus == kFocusPageName) SimpleEditInsert(g_pageEdit, result);

            RepaintNow();
        }
    }
    else if (lParam & GCS_COMPSTR)
    {
        LONG bytes = ImmGetCompositionStringW(imc, GCS_COMPSTR, nullptr, 0);
        if (bytes > 0)
        {
            std::wstring comp((size_t)bytes / sizeof(wchar_t), L'\0');
            ImmGetCompositionStringW(imc, GCS_COMPSTR, &comp[0], bytes);
            g_doc.composing = comp;
        }
        else
        {
            g_doc.composing.clear();
        }
        UpdateImeWindow();
        RepaintNow();
    }

    ImmReleaseContext(g_hwnd, imc);
}

void OnImeEndComposition()
{
    g_doc.composing.clear();
    RepaintNow();
}
