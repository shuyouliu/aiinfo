// 阿三信息（AsanInfo）- 鼠标 / 键盘 / 输入法
#include "common.h"
#include <imm.h>
#include <cwctype>
#include <cstdio>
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

// 单行输入框的剪贴板键：Ctrl+C / Ctrl+X / Ctrl+V。
// 这类框没有选区，复制/剪切都按整条内容算；粘贴进来的多行文本压成一行。
// 返回 true 表示键被处理掉了，*changed 表示文本真的变了（调用方决定要不要重跑搜索）
static bool SimpleEditClipKey(SimpleEdit& edit, WPARAM vk, bool* changed)
{
    if (changed) *changed = false;
    switch (vk)
    {
    case 'C':
        if (edit.text.empty()) return true;
        ClipPutText(edit.text);
        UiSetToast(L"已复制");
        return true;
    case 'X':
        if (edit.text.empty()) return true;
        ClipPutText(edit.text);
        edit.text.clear();
        edit.caret = 0;
        if (changed) *changed = true;
        UiSetToast(L"已剪切");
        return true;
    case 'V':
    {
        std::wstring raw;
        if (!ClipGetText(&raw)) return true;
        std::wstring text = ClipFlattenText(raw);
        if (text.empty()) return true;
        SimpleEditInsert(edit, text);
        if (changed) *changed = true;
        return true;
    }
    default:
        return false;
    }
}

// ------------------------------------------------------------------ 就地改名
// 名字敲完不一定按回车，点走等于确认；不然改一半的名字会原样丢掉
void CommitNameEdits()
{
    if (g_ui.focus == kFocusPageName)
    {
        DocPage* g = ActivePage();
        if (g) StoreRenamePage(g->id, g_pageEdit.text);
        g_ui.focus = kFocusNone;
    }
    else if (g_ui.focus == kFocusQuickName)
    {
        if (g_quickEditIdx >= 0) StoreRenameShortcut(g_quickEditIdx, g_quickEdit.text);
        g_quickEditIdx = -1;
        g_ui.focus = kFocusNone;
    }
    else if (g_ui.focus == kFocusName)
    {
        StoreRenameActive(g_nameEdit.text);
        g_ui.focus = kFocusNone;
    }
}

// 这次点击是不是还落在「正在改名的那个框」里
static bool ClickStaysInEditBox(float x, float y)
{
    if (g_ui.focus == kFocusName) return InRect(g_lay.nameBox, x, y);
    if (g_ui.focus == kFocusQuickName)
    {
        int sc = -1;
        int chip = UiQuickChipAt(x, y, &sc);
        return chip >= 0 && sc == g_quickEditIdx;
    }
    if (g_ui.focus == kFocusPageName)
    {
        int tab = UiPageTabAt(x, y);
        return tab >= 0 && tab < (int)g_lay.pageIds.size() &&
               g_lay.pageIds[(size_t)tab] == g_store.activePageId;
    }
    return false;
}

// ------------------------------------------------------------------ 拖边改尺寸
// 卡片最外一圈算「能拖」，角上给一个更大的判定范围，斜着拖更顺手。
// 左栏右边线单独当一条分隔条，左右拖改左栏宽度。
int UiGrabZoneAt(float x, float y)
{
    if (g_lay.mini) return kGrabNone;

    const float W = g_lay.cardW;
    const float H = g_lay.cardH;
    if (x < 0 || y < 0 || x > W || y > H) return kGrabNone;

    // 分隔条：只算左栏那一段高度，避免和上下边的缩放抢
    const float sideW = (float)g_cfg.sideW;
    if (y >= g_lay.sidebar.top && y <= g_lay.sidebar.bottom &&
        x >= sideW - kSideGrip && x <= sideW + kSideGrip)
    {
        return kGrabSide;
    }

    int zone = kGrabNone;
    if (x <= kGripEdge)      zone |= kGrabLeft;
    if (x >= W - kGripEdge)  zone |= kGrabRight;
    if (y <= kGripEdge)      zone |= kGrabTop;
    if (y >= H - kGripEdge)  zone |= kGrabBottom;

    if (x <= kGripCorner && y <= kGripCorner)               zone |= kGrabLeft  | kGrabTop;
    if (x >= W - kGripCorner && y <= kGripCorner)           zone |= kGrabRight | kGrabTop;
    if (x <= kGripCorner && y >= H - kGripCorner)           zone |= kGrabLeft  | kGrabBottom;
    if (x >= W - kGripCorner && y >= H - kGripCorner)       zone |= kGrabRight | kGrabBottom;
    return zone;
}

// 悬停在可拖的地方就把指针换成双向箭头。拖动过程中锁成按下时的方向，
// 不然鼠标一挪进正文，指针就跳回普通箭头了
bool UiGrabCursor(float x, float y)
{
    if (g_lay.mini) return false;

    int zone = g_ui.resizing ? g_ui.grabEdge
             : (g_ui.sideDrag ? kGrabSide : UiGrabZoneAt(x, y));
    if (zone == kGrabNone) return false;
    if (zone == kGrabSide)
    {
        SetCursor(LoadCursorW(nullptr, IDC_SIZEWE));
        return true;
    }

    switch (zone & (kGrabLeft | kGrabRight | kGrabTop | kGrabBottom))
    {
    case kGrabLeft:
    case kGrabRight:
        SetCursor(LoadCursorW(nullptr, IDC_SIZEWE));
        break;
    case kGrabTop:
    case kGrabBottom:
        SetCursor(LoadCursorW(nullptr, IDC_SIZENS));
        break;
    case kGrabLeft | kGrabTop:
    case kGrabRight | kGrabBottom:
        SetCursor(LoadCursorW(nullptr, IDC_SIZENWSE));
        break;
    case kGrabRight | kGrabTop:
    case kGrabLeft | kGrabBottom:
        SetCursor(LoadCursorW(nullptr, IDC_SIZENESW));
        break;
    default:
        return false;
    }
    return true;
}

// 按下边界时记住起点：卡片原来多大、窗口原来的位置
static void StartResize(int zone)
{
    g_ui.resizing  = true;
    g_ui.grabEdge  = zone;
    g_ui.grabCardW = g_lay.cardW;
    g_ui.grabCardH = g_lay.cardH;
    GetCursorPos(&g_ui.dragMouse);
    RECT rc;
    GetWindowRect(g_hwnd, &rc);
    g_ui.dragWin = rc;
    SetCapture(g_hwnd);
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
        // 小胶囊上要分清「单击」和「拖走」：手抖几个像素不算拖
        if (g_lay.mini && !g_ui.dragMoved)
        {
            int thr = (int)(3 * g_s);
            if (dx > -thr && dx < thr && dy > -thr && dy < thr) return;
        }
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

    // 左栏项目拖动排序：挪过阈值才算真在拖；贴到列表上下边时自动滚
    if (g_ui.projDrag)
    {
        float dy = p.y - g_ui.projDragY0;
        if (!g_ui.projDragMoved && (dy > 3.0f || dy < -3.0f)) g_ui.projDragMoved = true;

        if (g_ui.projDragMoved)
        {
            const float viewH   = g_lay.list.bottom - g_lay.list.top;
            const int   total   = (int)g_store.projects.size();
            const int   maxScroll = (int)std::max(0.0f, (float)total * kRowH - viewH);

            int scroll = g_ui.listScroll;
            if (p.y < g_lay.list.top + 12.0f)         scroll -= 8;
            else if (p.y > g_lay.list.bottom - 12.0f) scroll += 8;
            if (scroll < 0) scroll = 0;
            if (scroll > maxScroll) scroll = maxScroll;
            if (scroll != g_ui.listScroll)
            {
                g_ui.listScroll = scroll;
                RepaintAsync();
            }

            // 落点按「缝位」算：缝 0 在最前，缝 n 在最后
            float rel = p.y - g_lay.list.top + (float)g_ui.listScroll;
            int gap = 0;
            if (rel > 0.0f) gap = (int)((rel + kRowH * 0.5f) / kRowH);
            if (gap > total) gap = total;
            if (gap != g_ui.projDragTo)
            {
                g_ui.projDragTo = gap;
                RepaintAsync();
            }
        }
        return;
    }

    // 拖边改尺寸：以按下时的宽高为基准算偏移，拖左边/上边时对面那条边钉住不动
    if (g_ui.resizing)
    {
        POINT cur;
        GetCursorPos(&cur);
        float dx = (float)(cur.x - g_ui.dragMouse.x) / g_s;
        float dy = (float)(cur.y - g_ui.dragMouse.y) / g_s;

        float cw = g_ui.grabCardW;
        float ch = g_ui.grabCardH;
        if (g_ui.grabEdge & kGrabLeft)   cw = g_ui.grabCardW - dx;
        if (g_ui.grabEdge & kGrabRight)  cw = g_ui.grabCardW + dx;
        if (g_ui.grabEdge & kGrabTop)    ch = g_ui.grabCardH - dy;
        if (g_ui.grabEdge & kGrabBottom) ch = g_ui.grabCardH + dy;

        if (cw < kCardWMin) cw = kCardWMin;
        if (cw > kCardWMax) cw = kCardWMax;
        if (ch < kCardHMin) ch = kCardHMin;
        if (ch > kCardHMax) ch = kCardHMax;

        const float pad2 = g_lay.pad * 2.0f;
        int nx = g_ui.dragWin.left;
        int ny = g_ui.dragWin.top;
        if (g_ui.grabEdge & kGrabLeft)
            nx = g_ui.dragWin.right - (int)((cw + pad2) * g_s + 0.5f);
        if (g_ui.grabEdge & kGrabTop)
            ny = g_ui.dragWin.bottom - (int)((ch + pad2) * g_s + 0.5f);

        LAYOUT_SetCardSize((int)(cw + 0.5f), (int)(ch + 0.5f), nx, ny);
        return;
    }

    // 拖分隔条改左栏宽
    if (g_ui.sideDrag)
    {
        LAYOUT_SetSideW((int)(p.x + 0.5f));
        return;
    }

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

    int quickSc = -1;
    int quickChip = UiQuickChipAt(p.x, p.y, &quickSc);
    bool overQuickBtn = (quickChip == -2);
    if (quickChip < 0) quickChip = -1;

    bool changed = false;
    if (g_ui.hoverBtn != btn)        { g_ui.hoverBtn = btn; changed = true; }
    if (g_ui.hoverProj != proj)      { g_ui.hoverProj = proj; changed = true; }
    if (g_ui.hoverGutter != gutter)  { g_ui.hoverGutter = gutter; changed = true; }
    if (g_ui.hoverScroll != overScroll) { g_ui.hoverScroll = overScroll; changed = true; }
    if (g_ui.hoverPage != pageTab)   { g_ui.hoverPage = pageTab; changed = true; }
    if (g_ui.hoverQuick != quickChip) { g_ui.hoverQuick = quickChip; changed = true; }
    if (g_ui.hoverQuickBtn != overQuickBtn) { g_ui.hoverQuickBtn = overQuickBtn; changed = true; }

    // 账号页的行悬停、按钮悬停自己管，交给它去改
    if (AccViewOn()) AccViewMove(p.x, p.y);

    if (changed) RepaintNow();
}

void OnLButtonDown(WPARAM wParam, LPARAM lParam)
{
    SetFocus(g_hwnd);
    LayoutCompute();

    D2D1_POINT_2F p = ToCard((float)GET_X_LPARAM(lParam), (float)GET_Y_LPARAM(lParam));
    bool shift = (wParam & MK_SHIFT) != 0;

    // 还在改名时点别处 = 确认改名（点在同一个框里就继续改）
    if ((g_ui.focus == kFocusName || g_ui.focus == kFocusPageName ||
         g_ui.focus == kFocusQuickName) &&
        !ClickStaysInEditBox(p.x, p.y))
    {
        CommitNameEdits();
    }

    // 折叠态整块胶囊：按住能拖，松手没挪动就是单击 → 展开
    if (g_lay.mini)
    {
        StartWindowDrag();
        g_ui.miniClick = true;
        return;
    }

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
        case kBtnAccTab:      AccViewSet(!AccViewOn()); break;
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

    // 搜索框
    if (InRect(g_lay.search, p.x, p.y))
    {
        g_ui.focus = kFocusSearch;
        g_search.edit.active = true;
        std::vector<float> xs = UiMeasure(g_fmt.ui12, g_search.edit.text);
        g_search.edit.caret = UiCaretFromX(xs, p.x - g_lay.searchInput.left, 0);
        RepaintNow();
        return;
    }

    // 项目名
    if (InRect(g_lay.nameBox, p.x, p.y))
    {
        if (g_ui.focus != kFocusName)
        {
            Project* proj = ActiveProject();
            g_nameEdit.text   = proj ? proj->name : L"";
            g_nameEdit.active = true;
            // 上一次编辑留下的窗口作废，按整串重新起算
            g_nameEdit.viewFrom = 0;
            g_nameEdit.viewTo   = (int)g_nameEdit.text.size();
        }
        // 命中测试只在「当前画出来的那一截」里做：超出右端的点击夹到窗口末尾，
        // 光标不会因为基准漂移而蹿到整串末尾
        float availW = (g_lay.nameBox.right - g_lay.nameBox.left) - 2.0f;
        int n = (int)g_nameEdit.text.size();
        int from = g_nameEdit.viewFrom, to = g_nameEdit.viewTo;
        if (to <= from) { from = 0; to = n; }
        if (from < 0) from = 0;
        if (to > n) to = n;
        std::wstring shown = g_nameEdit.text.substr((size_t)from, (size_t)(to - from));
        std::vector<float> xsShow = UiMeasure(g_fmt.ui13b, shown);
        float xr = p.x - g_lay.nameBox.left;
        g_nameEdit.caret = from + UiCaretFromX(xsShow, xr, 0);
        // 点在文字右侧的空白处：直接到末尾，免得被窗口卡住、后面的字怎么也点不到
        if (xr > xsShow.back() + 0.5f) g_nameEdit.caret = n;
        // 按点击位置重新锚定窗口：光标就停在鼠标落点上，不会为了「留上下文」被挪走
        if (xr >= 0.0f && xr <= availW)
        {
            std::vector<float> xsAll = UiMeasure(g_fmt.ui13b, g_nameEdit.text);
            int caret = g_nameEdit.caret;
            if (caret < 0) caret = 0;
            if (caret > n) caret = n;
            int f = UiCaretFromX(xsAll, xsAll[(size_t)caret] - xr, 0);
            int t = f;
            while (t < n && xsAll[(size_t)t + 1] - xsAll[(size_t)f] <= availW) ++t;
            g_nameEdit.viewFrom = f;
            g_nameEdit.viewTo   = t;
        }
        g_ui.focus = kFocusName;
        RepaintNow();
        return;
    }

    // 快捷方式芯片 / 右侧「快捷」按钮
    {
        int scIndex = -1;
        int chip = UiQuickChipAt(p.x, p.y, &scIndex);
        if (chip == -2)
        {
            ShowQuickMenu();
            return;
        }
        if (chip >= 0)
        {
            // 正在改这个名字时点它自己：保持编辑，不要顺手把程序跑起来
            if (g_ui.focus == kFocusQuickName && scIndex == g_quickEditIdx)
            {
                RepaintNow();
                return;
            }
            Project* pr = ActiveProject();
            if (pr && scIndex >= 0 && scIndex < (int)pr->shortcuts.size())
                ShortcutRun(pr->shortcuts[(size_t)scIndex]);
            RepaintNow();
            return;
        }
    }

    // 页签
    int tab = UiPageTabAt(p.x, p.y);
    if (tab == -2)
    {
        StoreAddPage();
        return;
    }
    if (tab == -3)
    {
        AccViewSet(!AccViewOn());
        return;
    }
    if (tab >= 0 && tab < (int)g_lay.pageIds.size())
    {
        g_ui.focus = kFocusEditor;
        AccViewSet(false);
        StoreSelectPage(g_lay.pageIds[(size_t)tab]);
        return;
    }

    // 账号页：底部按钮、列表行、搜索框都在它自己的命中函数里
    if (AccViewOn() && AccViewClick(p.x, p.y, false)) return;

    // 可拖的边界和分隔条：排在列表/正文之前，拖边时不会顺手选中一行文字
    int grab = UiGrabZoneAt(p.x, p.y);
    if (grab == kGrabSide)
    {
        g_ui.sideDrag = true;
        SetCapture(g_hwnd);
        RepaintNow();
        return;
    }
    // 滑块本身比右边缘更值得点；滚动条的空白槽让给缩放，不然正文高度上拖不到右边
    if (grab != kGrabNone && ScrollHit(p.x, p.y, nullptr) != 1)
    {
        StartResize(grab);
        return;
    }

    // 项目行：先选中，同时备着拖动排序（松手前没挪动就当普通点击）
    int index = -1;
    if (UiProjectRowAt(p.x, p.y, &index) >= 0)
    {
        StoreSelect(g_store.projects[index].id);
        // 账号是跟着项目走的：换了项目就把本项目的账号重新捞一遍
        if (AccViewOn()) AccViewRefresh();
        else             g_ui.focus = kFocusEditor;

        g_ui.projDrag      = true;
        g_ui.projDragMoved = false;
        g_ui.projDragFrom  = index;
        g_ui.projDragTo    = index;
        g_ui.projDragY0    = p.y;
        SetCapture(g_hwnd);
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
    // 账号行拖动排序：松手才落盘
    if (AccViewOn()) AccViewDrop();

    // 左栏项目拖动排序：落在哪个缝就插到哪儿；没挪动则什么都不做
    if (g_ui.projDrag)
    {
        bool moved = g_ui.projDragMoved;
        int  from  = g_ui.projDragFrom;
        int  gap   = g_ui.projDragTo;

        g_ui.projDrag      = false;
        g_ui.projDragMoved = false;
        g_ui.projDragFrom  = -1;
        g_ui.projDragTo    = -1;
        ReleaseCapture();

        if (moved) StoreMoveProject(from, gap);
        RepaintNow();
    }
    if (g_ui.resizing || g_ui.sideDrag)
    {
        g_ui.resizing = false;
        g_ui.sideDrag = false;
        ReleaseCapture();
        SaveConfigNow();     // 松手才落盘，拖动过程中别每帧写 ini
        RepaintNow();
    }
    if (g_ui.dragging)
    {
        bool collapsedClick = g_ui.miniClick && !g_ui.dragMoved;
        g_ui.dragging  = false;
        g_ui.miniClick = false;
        ReleaseCapture();
        if (collapsedClick)
        {
            ToggleCollapsed(false);   // 小胶囊上单击 = 展开
        }
        else
        {
            RECT rc;
            GetWindowRect(g_hwnd, &rc);
            if (g_lay.mini)   // 折叠态和展开态各记各的位置
            {
                g_cfg.miniX = rc.left;
                g_cfg.miniY = rc.top;
            }
            else
            {
                g_cfg.x = rc.left;
                g_cfg.y = rc.top;
            }
            SaveConfigNow();
        }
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

    // 双击别处前先把正在改的名字收下
    if (g_ui.focus == kFocusName || g_ui.focus == kFocusPageName) CommitNameEdits();

    // 账号行双击 → 打开编辑
    if (AccViewOn() && AccViewClick(p.x, p.y, true)) return;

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

// 搜索框右键：复制粘贴在这儿最常用，给个菜单比让人记快捷键省事
static void ShowSearchMenu()
{
    HMENU menu = CreatePopupMenu();
    if (!menu) return;

    std::wstring raw;
    bool hasClip = ClipGetText(&raw) && !ClipFlattenText(raw).empty();
    bool hasText = !g_search.edit.text.empty();

    AppendMenuW(menu, MF_STRING | (hasClip ? 0 : MF_GRAYED), 1, L"粘贴");
    AppendMenuW(menu, MF_STRING | (hasText ? 0 : MF_GRAYED), 2, L"复制");
    AppendMenuW(menu, MF_STRING | (hasText ? 0 : MF_GRAYED), 3, L"剪切");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (hasText ? 0 : MF_GRAYED), 4, L"清空");

    // 右键也算点进搜索框
    g_ui.focus = kFocusSearch;
    g_search.edit.active = true;
    if (g_search.edit.caret > (int)g_search.edit.text.size())
        g_search.edit.caret = (int)g_search.edit.text.size();

    POINT pt;
    GetCursorPos(&pt);
    SetForegroundWindow(g_hwnd);
    UINT cmd = TrackPopupMenuEx(menu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RIGHTBUTTON | TPM_RETURNCMD,
                                pt.x, pt.y, g_hwnd, nullptr);
    DestroyMenu(menu);
    PostMessageW(g_hwnd, WM_NULL, 0, 0);

    switch (cmd)
    {
    case 1:
    {
        std::wstring clip;
        if (ClipGetText(&clip))
        {
            std::wstring text = ClipFlattenText(clip);
            if (!text.empty())
            {
                SimpleEditInsert(g_search.edit, text);
                UiSearchRun();
            }
        }
        break;
    }
    case 2:
        if (hasText) { ClipPutText(g_search.edit.text); UiSetToast(L"已复制"); }
        break;
    case 3:
        if (hasText)
        {
            ClipPutText(g_search.edit.text);
            g_search.edit.text.clear();
            g_search.edit.caret = 0;
            UiSearchRun();
            UiSetToast(L"已剪切");
        }
        break;
    case 4:
        g_search.edit.text.clear();
        g_search.edit.caret = 0;
        UiSearchRun();
        break;
    default:
        break;
    }
    RepaintNow();
}

void OnRButtonUp(WPARAM, LPARAM lParam)
{
    LayoutCompute();
    D2D1_POINT_2F p = ToCard((float)GET_X_LPARAM(lParam), (float)GET_Y_LPARAM(lParam));

    // 右键菜单也算「离开改名框」，先把名字收下
    if (g_ui.focus == kFocusName || g_ui.focus == kFocusPageName) CommitNameEdits();

    // 账号页：行右键（编辑/改卖/执行/删除/导出/导入）
    if (AccViewOn() && AccViewRClick(p.x, p.y)) return;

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

        // 搜索框右键：粘贴 / 复制 / 剪切 / 清空
        if (InRect(g_lay.search, p.x, p.y))
        {
            ShowSearchMenu();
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
        // 账号页的滚轮只滚账号列表
        if (AccViewOn() && AccViewWheel(p.x, p.y, delta)) return;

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
    bool ctrl  = ((GetKeyState(VK_CONTROL) & 0x8000) != 0) || g_ui.ctrlDown;
    bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;

// 测试钩子：设 ASANINFO_KEYLOG=<文件> 时把每个按键与焦点状态追加进去，便于自动化定位
    {
        wchar_t path[MAX_PATH] = {0};
        DWORD n = GetEnvironmentVariableW(L"ASANINFO_KEYLOG", path, MAX_PATH);
        if (n > 0)
        {
            wchar_t line[160];
            wsprintfW(line, L"vk=%u focus=%d ctrl=%d acc=%d len=%d\r\n",
                (unsigned)wParam, (int)g_ui.focus, ctrl ? 1 : 0, AccViewOn() ? 1 : 0,
                (int)g_search.edit.text.size());
            FILE* f = _wfopen(path, L"a, ccs=UTF-8");
            if (f) { fputws(line, f); fclose(f); }
        }
    }

    // 全局：Ctrl+F 聚焦搜索
    if (ctrl && (wParam == 'F' || wParam == 'f'))
    {
        if (g_ui.focus == kFocusName || g_ui.focus == kFocusPageName) CommitNameEdits();
        g_ui.focus = kFocusSearch;
        g_search.edit.active = true;
        g_search.edit.caret  = (int)g_search.edit.text.size();
        RepaintNow();
        return 0;
    }

    // 全局 F10 没注册成功时（关掉了或被人占了），窗口里按 F10 也能截
    if (wParam == VK_F10 && !ShotHotkeyActive())
    {
        ShotTake();
        return 0;
    }

    // 账号页：搜索框 / 上下选行 / 回车编辑 / Delete 删掉 / 空格勾选
    if (AccViewOn())
    {
        bool ctrlKey = ctrl;
        if (AccViewKey(wParam, ctrlKey)) return 0;
        // 账号页上没有正文可编辑，剩下的键吞掉，别让隐藏的文档偷偷改
        return 0;
    }

    if (g_ui.focus == kFocusSearch)
    {
        if (ctrl)
        {
            bool changed = false;
            if (SimpleEditClipKey(g_search.edit, wParam, &changed))
            {
                if (changed) UiSearchRun();
                RepaintNow();
                return 0;
            }
        }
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
        if (ctrl && SimpleEditClipKey(g_nameEdit, wParam, nullptr))
        {
            RepaintNow();
            return 0;
        }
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
        if (ctrl && SimpleEditClipKey(g_pageEdit, wParam, nullptr))
        {
            RepaintNow();
            return 0;
        }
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

    if (g_ui.focus == kFocusQuickName)
    {
        if (ctrl && SimpleEditClipKey(g_quickEdit, wParam, nullptr))
        {
            RepaintNow();
            return 0;
        }
        switch (wParam)
        {
        case VK_RETURN:
        {
            if (g_quickEditIdx >= 0) StoreRenameShortcut(g_quickEditIdx, g_quickEdit.text);
            g_quickEditIdx = -1;
            g_ui.focus = kFocusEditor;
            RepaintNow();
            return 0;
        }
        case VK_ESCAPE:
        {
            g_quickEditIdx = -1;
            g_ui.focus = kFocusEditor;
            RepaintNow();
            return 0;
        }
        case VK_BACK:
            SimpleEditBack(g_quickEdit);
            RepaintNow();
            return 0;
        case VK_DELETE:
            SimpleEditDelete(g_quickEdit);
            RepaintNow();
            return 0;
        case VK_LEFT:  MoveSimpleCaret(g_quickEdit, -1); RepaintNow(); return 0;
        case VK_RIGHT: MoveSimpleCaret(g_quickEdit, 1);  RepaintNow(); return 0;
        case VK_HOME:  g_quickEdit.caret = 0; RepaintNow(); return 0;
        case VK_END:   g_quickEdit.caret = (int)g_quickEdit.text.size(); RepaintNow(); return 0;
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
    // Ctrl 按着的时候不该有字符进来：真键盘不会发，个别输入法/注入会多发一条，
    // 不挡住的话 Ctrl+V 后面会跟一个 v 字
    if (g_ui.ctrlDown) return;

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
    if (g_ui.focus == kFocusQuickName)
    {
        if (ch == L'\n') return;
        SimpleEditInsert(g_quickEdit, std::wstring(1, ch));
        RepaintNow();
        return;
    }
    if (g_ui.focus == kFocusAccSearch)
    {
        if (ch == L'\n' || ch == L'\r') return;
        AccViewChar(ch);
        return;
    }
    if (AccViewOn()) return;    // 账号页不打字进正文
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
            else if (g_ui.focus == kFocusAccSearch) AccViewText(result);
            else if (g_ui.focus == kFocusName)   SimpleEditInsert(g_nameEdit, result);
            else if (g_ui.focus == kFocusPageName) SimpleEditInsert(g_pageEdit, result);
            else if (g_ui.focus == kFocusQuickName) SimpleEditInsert(g_quickEdit, result);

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
