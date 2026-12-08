// FloatClock - 布局计算与绘制（侧栏 / 标题栏 / 搜索栏 / 状态栏 / 折叠条）
#include "common.h"
#include <cmath>
#include <cstdio>
#include <cwchar>

Layout g_lay;
Brushes g_br;
FmtSet  g_fmt;

// ------------------------------------------------------------------ 颜色
D2D1_COLOR_F ColBg()
{
    float a = g_cfg.opacity / 100.0f;
    return (g_cfg.theme == 1) ? Rgba(249, 250, 252, a) : Rgba(16, 20, 26, a);
}
D2D1_COLOR_F ColFg()
{
    return (g_cfg.theme == 1) ? Rgba(22, 25, 31) : Rgba(234, 241, 250);
}
D2D1_COLOR_F ColFgDim()
{
    return (g_cfg.theme == 1) ? Rgba(22, 25, 31, 0.62f) : Rgba(234, 241, 250, 0.58f);
}
D2D1_COLOR_F ColFgFaint()
{
    return (g_cfg.theme == 1) ? Rgba(22, 25, 31, 0.40f) : Rgba(234, 241, 250, 0.36f);
}
D2D1_COLOR_F ColLine()
{
    return (g_cfg.theme == 1) ? Rgba(0, 0, 0, 0.08f) : Rgba(255, 255, 255, 0.08f);
}
D2D1_COLOR_F ColHover()
{
    return (g_cfg.theme == 1) ? Rgba(0, 0, 0, 0.045f) : Rgba(255, 255, 255, 0.06f);
}
D2D1_COLOR_F ColActive()
{
    return (g_cfg.theme == 1) ? Rgba(37, 99, 235, 0.12f) : Rgba(96, 165, 250, 0.16f);
}
D2D1_COLOR_F ColAccent()
{
    return (g_cfg.theme == 1) ? Rgba(37, 99, 235) : Rgba(96, 165, 250);
}
D2D1_COLOR_F ColField()
{
    return (g_cfg.theme == 1) ? Rgba(0, 0, 0, 0.04f) : Rgba(255, 255, 255, 0.05f);
}
D2D1_COLOR_F ColArc(int kind)
{
    bool light = (g_cfg.theme == 1);
    switch (kind)
    {
    case kArcLink:  return light ? Rgba(0x1f, 0x6f, 0xd0) : Rgba(0x6a, 0xa9, 0xf0);
    case kArcAcct:  return light ? Rgba(0x0f, 0x8a, 0x52) : Rgba(0x4f, 0xc9, 0x8a);
    case kArcPath:  return light ? Rgba(0x6f, 0x42, 0xc1) : Rgba(0xb7, 0x9b, 0xf5);
    case kArcParam: return light ? Rgba(0xa2, 0x62, 0x0a) : Rgba(0xe3, 0xa8, 0x52);
    default:        return ColFg();
    }
}

// ------------------------------------------------------------------ 字体
static IDWriteTextFormat* MakeFmt(const wchar_t* const* families, int count,
                                 float size, DWRITE_FONT_WEIGHT weight)
{
    if (!g_dw) return nullptr;
    for (int i = 0; i < count; ++i)
    {
        IDWriteTextFormat* fmt = nullptr;
        if (SUCCEEDED(g_dw->CreateTextFormat(families[i], nullptr, weight,
                                             DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                             size, L"zh-CN", &fmt)) && fmt)
        {
            return fmt;
        }
    }
    return nullptr;
}

static void ReleaseFmt(IDWriteTextFormat** fmt)
{
    if (*fmt) { (*fmt)->Release(); *fmt = nullptr; }
}

void PaintRebuildFonts()
{
    ReleaseFmt(&g_fmt.brand);
    ReleaseFmt(&g_fmt.ui10);
    ReleaseFmt(&g_fmt.ui12);
    ReleaseFmt(&g_fmt.ui12b);
    ReleaseFmt(&g_fmt.ui13b);
    ReleaseFmt(&g_fmt.mono12);
    ReleaseFmt(&g_fmt.mono10);

    static const wchar_t* ui[]   = { L"Microsoft YaHei UI", L"Microsoft YaHei", L"Segoe UI" };
    static const wchar_t* mono[] = { L"Cascadia Mono", L"Consolas", L"Courier New" };

    g_fmt.brand = MakeFmt(ui,   3, 10.0f, DWRITE_FONT_WEIGHT_BOLD);
    g_fmt.ui10  = MakeFmt(ui,   3, 10.0f, DWRITE_FONT_WEIGHT_NORMAL);
    g_fmt.ui12  = MakeFmt(ui,   3, 12.0f, DWRITE_FONT_WEIGHT_NORMAL);
    g_fmt.ui12b = MakeFmt(ui,   3, 12.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    g_fmt.ui13b = MakeFmt(ui,   3, 13.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    g_fmt.mono12 = MakeFmt(mono, 3, kFontSize, DWRITE_FONT_WEIGHT_NORMAL);
    g_fmt.mono10 = MakeFmt(mono, 3, kGutterSize, DWRITE_FONT_WEIGHT_NORMAL);

    MetricsInit();
}

// 页签宽度估算：按字符宽度累加即可，不需要精确排版
static float TextWidthApprox(const std::wstring& s)
{
    float w = 0.0f;
    for (wchar_t c : s) w += CharAdvPublic(c);
    return w;
}

// 项目总行数（所有页相加）
static int ProjectLines(const Project& p)
{
    int n = 0;
    for (const DocPage& g : p.pages) n += LineCountOf(g.text);
    return n;
}

// 结束加省略号，塞进 maxW
static std::wstring FitLabel(const std::wstring& name, float maxW)
{
    if (TextWidthApprox(name) <= maxW) return name;
    std::wstring out;
    float w = 0.0f;
    const float ell = CharAdvPublic(L'.') * 3.0f;
    for (wchar_t c : name)
    {
        float cw = CharAdvPublic(c);
        if (w + cw + ell > maxW) break;
        out.push_back(c);
        w += cw;
    }
    out += L"...";
    return out;
}

// 页签几何：先按名字长度给理想宽度，放不下就等比压缩，再放不下就允许横向滚动
static void LayoutPageTabs(Layout& L)
{
    L.pageTabs.clear();
    L.pageLabels.clear();
    L.pageIds.clear();
    L.pageScrollMax = 0.0f;

    Project* p = ActiveProject();
    if (!p || p->pages.empty()) return;

    L.btnAddPage = D2D1::RectF(L.pageBar.right - 26, L.pageBar.top + 3,
                               L.pageBar.right - 8, L.pageBar.bottom - 3);

    const float left  = L.pageBar.left + 10;
    const float avail = L.btnAddPage.left - 6 - left;
    const float gap   = 3.0f;

    std::vector<float> ideal;
    float total = 0.0f;
    for (const DocPage& g : p->pages)
    {
        float tw = TextWidthApprox(g.name) + 20.0f;
        if (tw < kPageTabMin) tw = kPageTabMin;
        if (tw > kPageTabMax) tw = kPageTabMax;
        ideal.push_back(tw);
        total += tw + gap;
    }
    if (!ideal.empty()) total -= gap;

    bool scroll = false;
    float scale = 1.0f;
    if (total > avail)
    {
        scale = avail / total;
        // 压到 40 以下就没法看了，改成横向滚动
        if (kPageTabMin * scale < 40.0f) { scroll = true; scale = 1.0f; }
    }

    if (!scroll)
    {
        L.pageScrollMax = 0.0f;
        g_ui.pageScroll = 0.0f;
    }
    else
    {
        L.pageScrollMax = total - avail;
        if (g_ui.pageScroll > L.pageScrollMax) g_ui.pageScroll = L.pageScrollMax;
        if (g_ui.pageScroll < 0.0f) g_ui.pageScroll = 0.0f;
    }

    float x = left - g_ui.pageScroll;
    for (size_t i = 0; i < p->pages.size(); ++i)
    {
        float tw = ideal[i] * scale;
        D2D1_RECT_F r = D2D1::RectF(x, L.pageBar.top + 2, x + tw, L.pageBar.bottom - 2);
        L.pageTabs.push_back(r);
        L.pageLabels.push_back(FitLabel(p->pages[i].name, tw - 16.0f));
        L.pageIds.push_back(p->pages[i].id);
        x += tw + gap;
    }
}

// ------------------------------------------------------------------ 布局
static void LayoutExpand(Layout& L)
{
    // 宽高、左栏宽都可以拖，全部来自配置（默认 540x660 / 134）
    const float cardW = (float)g_cfg.cardW;
    const float cardH = (float)g_cfg.cardH;
    const float sideW = (float)g_cfg.sideW;

    L.card = D2D1::RectF(0, 0, cardW, cardH);

    L.title = D2D1::RectF(0, 0, cardW, kTitleH);
    const float btn = 26.0f;
    L.btnCollapse = D2D1::RectF(cardW - 8 - btn, (kTitleH - btn) * 0.5f, cardW - 8, (kTitleH + btn) * 0.5f);
    L.btnMenu     = D2D1::RectF(cardW - 8 - btn * 2 - 2, (kTitleH - btn) * 0.5f,
                                cardW - 8 - btn - 2, (kTitleH + btn) * 0.5f);

    const float searchTop = kTitleH + kSearchPad;
    L.search = D2D1::RectF(12, searchTop, cardW - 12, searchTop + kSearchH);
    L.searchIcon = D2D1::RectF(L.search.left + 9, L.search.top, L.search.left + 22, L.search.bottom);

    const float scopeW = 52.0f;
    L.btnScope = D2D1::RectF(L.search.right - 6 - scopeW, L.search.top + 5,
                             L.search.right - 6, L.search.bottom - 5);
    L.searchCount = D2D1::RectF(L.btnScope.left - 62, L.search.top, L.btnScope.left - 6, L.search.bottom);
    L.searchInput = D2D1::RectF(L.searchIcon.right + 4, L.search.top, L.searchCount.left - 2, L.search.bottom);

    const float bodyTop = L.search.bottom + 8;
    const float bodyBottom = cardH - kStatusH;

    L.sidebar = D2D1::RectF(0, bodyTop, sideW, bodyBottom);
    L.sidebarHead = D2D1::RectF(0, bodyTop, sideW, bodyTop + kListHeadH);
    L.btnNew = D2D1::RectF(sideW - 28, bodyTop + 2, sideW - 10, bodyTop + 20);
    L.list = D2D1::RectF(0, bodyTop + kListHeadH, sideW, bodyBottom);

    L.contentHead = D2D1::RectF(sideW, bodyTop, cardW, bodyTop + kHeadH);
    L.lineCount = D2D1::RectF(cardW - 72, bodyTop, cardW - 12, bodyTop + kHeadH);
    L.nameBox = D2D1::RectF(sideW + 14, bodyTop, L.lineCount.left - 8, bodyTop + kHeadH);

    // 页签栏夹在项目名和正文之间
    L.pageBar = D2D1::RectF(sideW, bodyTop + kHeadH, cardW, bodyTop + kHeadH + kPageBarH);
    LayoutPageTabs(L);

    L.editor = D2D1::RectF(sideW + 1, L.pageBar.bottom + 5, cardW, bodyBottom);
    L.gutter = D2D1::RectF(L.editor.left, L.editor.top, L.editor.left + kGutterW, L.editor.bottom);

    // 右侧留一条细滚动条，文字区宽度让出槽宽 + 间距
    const float trackRight = cardW - 4.0f;
    L.scrollTrack = D2D1::RectF(trackRight - kScrollW, L.editor.top + 3.0f,
                                trackRight, L.editor.bottom - 3.0f);
    L.textArea = D2D1::RectF(L.gutter.right + kEditorPadL, L.editor.top + kEditorPadT,
                             L.scrollTrack.left - kScrollGap, L.editor.bottom);

    L.status = D2D1::RectF(0, cardH - kStatusH, cardW, cardH);
    L.statusText = D2D1::RectF(12, L.status.top, cardW - 200, L.status.bottom);

    const float linkW = 56.0f;
    const float gap = 4.0f;
    L.btnExportAll  = D2D1::RectF(cardW - 12 - linkW, L.status.top + 5, cardW - 12, L.status.bottom - 5);
    L.btnExportOne  = D2D1::RectF(L.btnExportAll.left - gap - linkW, L.status.top + 5,
                                  L.btnExportAll.left - gap, L.status.bottom - 5);
    L.btnCopyAll    = D2D1::RectF(L.btnExportOne.left - gap - linkW, L.status.top + 5,
                                  L.btnExportOne.left - gap, L.status.bottom - 5);
    L.statusText.right = L.btnCopyAll.left - 8;
}

static void LayoutMini(Layout& L)
{
    L.card = D2D1::RectF(0, 0, kMiniW, kMiniH);
    L.scrollTrack = D2D1::RectF(0, 0, 0, 0);
    L.miniDot   = D2D1::RectF(14, kMiniH * 0.5f - 3, 20, kMiniH * 0.5f + 3);
    L.miniBtn   = D2D1::RectF(kMiniW - 34, kMiniH * 0.5f - 13, kMiniW - 8, kMiniH * 0.5f + 13);
    L.miniTime  = D2D1::RectF(L.miniBtn.left - 52, 0, L.miniBtn.left - 6, kMiniH);
    L.miniCount = D2D1::RectF(L.miniTime.left - 34, 0, L.miniTime.left - 6, kMiniH);
    L.miniName  = D2D1::RectF(L.miniDot.right + 8, 0, L.miniCount.left - 4, kMiniH);
}

void LayoutCompute()
{
    g_s = g_dpi / 96.0f;
    Layout& L = g_lay;
    L.mini   = g_cfg.collapsed;
    L.pad    = L.mini ? kPadMini : kPadExpand;
    L.cardW  = L.mini ? kMiniW : (float)g_cfg.cardW;
    L.cardH  = L.mini ? kMiniH : (float)g_cfg.cardH;
    L.winW   = (L.cardW + L.pad * 2.0f) * g_s;
    L.winH   = (L.cardH + L.pad * 2.0f) * g_s;

    if (L.mini) LayoutMini(L);
    else        LayoutExpand(L);
}

// 客户区坐标（物理像素）→ 卡片坐标（DIP）
D2D1_POINT_2F ToCard(float px, float py)
{
    float x = px / g_s - g_lay.pad;
    float y = py / g_s - g_lay.pad;
    return D2D1::Point2F(x, y);
}

// ------------------------------------------------------------------ 绘制辅助
static D2D1_RECT_F Shift(const D2D1_RECT_F& r, float dx, float dy)
{
    return D2D1::RectF(r.left + dx, r.top + dy, r.right + dx, r.bottom + dy);
}

void DrawTextBox(ID2D1RenderTarget* rt, const D2D1_RECT_F& box, const std::wstring& text,
                 IDWriteTextFormat* fmt, ID2D1Brush* brush,
                 DWRITE_TEXT_ALIGNMENT align, bool clipToBox)
{
    if (!rt || !fmt || text.empty()) return;
    float w = box.right - box.left;
    float h = box.bottom - box.top;
    if (w <= 1.0f || h <= 1.0f) return;

    IDWriteTextLayout* layout = nullptr;
    if (FAILED(g_dw->CreateTextLayout(text.c_str(), (UINT32)text.size(), fmt, w, h, &layout)) || !layout)
    {
        return;
    }
    layout->SetTextAlignment(align);
    layout->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);

    if (clipToBox) rt->PushAxisAlignedClip(box, D2D1_ANTIALIAS_MODE_ALIASED);
    rt->DrawTextLayout(D2D1::Point2F(box.left, box.top), layout, brush);
    if (clipToBox) rt->PopAxisAlignedClip();
    layout->Release();
}

void FillRoundRect(ID2D1RenderTarget* rt, const D2D1_RECT_F& r, float radius, ID2D1Brush* brush)
{
    D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(r, radius, radius);
    rt->FillRoundedRectangle(&rr, brush);
}

// ------------------------------------------------------------------ 背景层（缓存）
// 只画「不随输入和滚动变化」的像素：阴影、卡片底、边框、各条分隔线、搜索框底。
// 这里最贵的是 5 层近似高斯阴影（每层都是整张卡片大小的大圆角矩形），
// 但它只在主题/透明度/尺寸/DPI 变化时才需要重画，缓存成位图后每帧只需一次拷贝。
void PaintBackdrop(ID2D1RenderTarget* rt)
{
    const D2D1_RECT_F card = Shift(g_lay.card, g_lay.pad, g_lay.pad);
    const float radius = g_lay.mini ? kRadiusMini : kRadius;

    if (!g_lay.mini)
    {
        // 柔和阴影：多层近似高斯。拖边改尺寸时每一帧都要重画背景层，
        // 那会儿把层数降到 2 层，松手后自然回到 5 层
        g_br.shadow->SetColor(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.048f));
        const int layers = g_ui.resizing ? 2 : 5;
        for (int i = layers; i >= 1; --i)
        {
            float e  = (float)i * 4.2f;
            float oy = (float)i * 1.9f;
            D2D1_ROUNDED_RECT sr = D2D1::RoundedRect(
                D2D1::RectF(card.left - e, card.top - e + oy,
                            card.right + e, card.bottom + e + oy),
                radius + e, radius + e);
            rt->FillRoundedRectangle(&sr, g_br.shadow);
        }
    }

    g_br.bg->SetColor(ColBg());
    FillRoundRect(rt, card, radius, g_br.bg);

    g_br.line->SetColor(ColLine());
    D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(card, radius, radius);
    rt->DrawRoundedRectangle(&rr, g_br.line, 1.0f);

    if (g_lay.mini) return;

    const float ox = g_lay.pad, oy = g_lay.pad;

    // 标题栏下边线
    D2D1_RECT_F titleSep = Shift(D2D1::RectF(0, kTitleH - 1, g_lay.cardW, kTitleH), ox, oy);
    rt->FillRectangle(&titleSep, g_br.line);

    // 搜索框底
    g_br.field->SetColor(ColField());
    FillRoundRect(rt, Shift(g_lay.search, ox, oy), 8.0f, g_br.field);

    // 侧栏右边线（分隔条，左右能拖）
    D2D1_RECT_F sideSep = Shift(
        D2D1::RectF((float)g_cfg.sideW - 1, g_lay.sidebar.top, (float)g_cfg.sideW,
                    g_lay.sidebar.bottom), ox, oy);
    rt->FillRectangle(&sideSep, g_br.line);

    // 编辑器顶部细线
    D2D1_RECT_F editorTop = Shift(
        D2D1::RectF(g_lay.editor.left, g_lay.editor.top - 4, g_lay.cardW, g_lay.editor.top - 3), ox, oy);
    rt->FillRectangle(&editorTop, g_br.line);

    // 行号槽右边线
    D2D1_RECT_F gutterSep = D2D1::RectF(
        ox + g_lay.gutter.right - 1, oy + g_lay.gutter.top,
        ox + g_lay.gutter.right, oy + g_lay.gutter.bottom);
    rt->FillRectangle(&gutterSep, g_br.line);

    // 状态栏上边线
    D2D1_RECT_F statusSep = Shift(
        D2D1::RectF(0, g_lay.status.top, g_lay.cardW, g_lay.status.top + 1), ox, oy);
    rt->FillRectangle(&statusSep, g_br.line);

    // 右下角：三条递短的斜纹，一个「这里能拖大小」的把手
    g_br.faint->SetColor(ColFgFaint());
    for (int i = 0; i < 3; ++i)
    {
        float len = 9.0f - (float)i * 2.6f;
        float y   = g_lay.cardH - 7.0f - (float)i * 3.4f;
        D2D1_RECT_F tick = Shift(
            D2D1::RectF(g_lay.cardW - 5.0f - len, y - 1.0f, g_lay.cardW - 5.0f, y), ox, oy);
        rt->FillRectangle(&tick, g_br.faint);
    }
}

static void PaintTitleBar(ID2D1RenderTarget* rt, const std::wstring& clock)
{
    const float ox = g_lay.pad, oy = g_lay.pad;

    g_br.faint->SetColor(ColFgFaint());
    DrawTextBox(rt, Shift(D2D1::RectF(14, 0, 120, kTitleH), ox, oy), L"FLOATCLOCK",
                g_fmt.brand, g_br.faint, DWRITE_TEXT_ALIGNMENT_LEADING, true);

    g_br.dim->SetColor(ColFgDim());
    DrawTextBox(rt, Shift(D2D1::RectF(g_lay.cardW - 220, 0, g_lay.cardW - 70, kTitleH), ox, oy),
                clock, g_fmt.mono12, g_br.dim, DWRITE_TEXT_ALIGNMENT_TRAILING, false);

    // ☰ / — 两个按钮
    auto drawBtn = [&](const D2D1_RECT_F& box, int id, const wchar_t* glyph) {
        if (g_ui.hoverBtn == id)
        {
            g_br.hover->SetColor(ColHover());
            FillRoundRect(rt, Shift(box, ox, oy), 6.0f, g_br.hover);
        }
        g_br.dim->SetColor(ColFgDim());
        DrawTextBox(rt, Shift(box, ox, oy), glyph, g_fmt.ui12, g_br.dim,
                    DWRITE_TEXT_ALIGNMENT_CENTER, false);
    };
    drawBtn(g_lay.btnMenu, kBtnMenu, L"\u2630");
    drawBtn(g_lay.btnCollapse, kBtnCollapse, L"\u2014");
}

static void PaintSearchBar(ID2D1RenderTarget* rt)
{
    const float ox = g_lay.pad, oy = g_lay.pad;
    const D2D1_RECT_F box = Shift(g_lay.search, ox, oy);

    if (g_ui.focus == kFocusSearch)
    {
        g_br.accent->SetColor(ColAccent());
        D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(box, 8.0f, 8.0f);
        rt->DrawRoundedRectangle(&rr, g_br.accent, 1.0f);
    }

    g_br.faint->SetColor(ColFgFaint());
    DrawTextBox(rt, Shift(g_lay.searchIcon, ox, oy), L"\u2315", g_fmt.ui12, g_br.faint,
                DWRITE_TEXT_ALIGNMENT_CENTER, false);

    const std::wstring& text = g_search.edit.text;
    ID2D1SolidColorBrush* textBrush = g_br.fg;
    textBrush->SetColor(ColFg());

    if (text.empty())
    {
        g_br.faint->SetColor(ColFgFaint());
        DrawTextBox(rt, Shift(g_lay.searchInput, ox, oy), L"查找…（回车下一个）", g_fmt.ui12,
                    g_br.faint, DWRITE_TEXT_ALIGNMENT_LEADING, true);
    }
    else
    {
        DrawTextBox(rt, Shift(g_lay.searchInput, ox, oy), text, g_fmt.ui12, textBrush,
                    DWRITE_TEXT_ALIGNMENT_LEADING, true);
    }

    // 输入光标
    if (g_ui.focus == kFocusSearch)
    {
        int caret = g_search.edit.caret;
        float x = g_lay.searchInput.left;
        for (int i = 0; i < caret && i < (int)text.size(); ++i) x += CharAdvPublic(text[i]);
        D2D1_RECT_F cur = Shift(D2D1::RectF(x, g_lay.search.top + 8, x + 1.5f, g_lay.search.bottom - 8), ox, oy);
        g_br.accent->SetColor(ColAccent());
        rt->FillRectangle(&cur, g_br.accent);
    }

    // 命中计数
    if (!g_search.matches.empty() || (g_ui.focus == kFocusSearch && !text.empty()))
    {
        std::wstring label;
        if (g_search.matches.empty())
        {
            label = L"无";
        }
        else if (g_search.index >= 0)
        {
            label = FormatInt(g_search.index + 1) + L"/" + FormatInt((long long)g_search.matches.size());
        }
        else
        {
            label = FormatInt((long long)g_search.matches.size()) + L" 处";
        }
        g_br.faint->SetColor(ColFgFaint());
        DrawTextBox(rt, Shift(g_lay.searchCount, ox, oy), label, g_fmt.ui10, g_br.faint,
                    DWRITE_TEXT_ALIGNMENT_TRAILING, true);
    }

    // 范围按钮
    const D2D1_RECT_F scope = Shift(g_lay.btnScope, ox, oy);
    if (g_search.scopeAll)
    {
        g_br.active->SetColor(ColActive());
        FillRoundRect(rt, scope, 5.0f, g_br.active);
        g_br.accent->SetColor(ColAccent());
        DrawTextBox(rt, scope, L"全部", g_fmt.ui10, g_br.accent, DWRITE_TEXT_ALIGNMENT_CENTER, false);
    }
    else
    {
        g_br.hover->SetColor(ColHover());
        FillRoundRect(rt, scope, 5.0f, g_br.hover);
        g_br.dim->SetColor(ColFgDim());
        DrawTextBox(rt, scope, L"本项目", g_fmt.ui10, g_br.dim, DWRITE_TEXT_ALIGNMENT_CENTER, false);
    }
}

static void PaintSidebar(ID2D1RenderTarget* rt)
{
    const float ox = g_lay.pad, oy = g_lay.pad;

    g_br.faint->SetColor(ColFgFaint());
    DrawTextBox(rt, Shift(D2D1::RectF(14, g_lay.sidebarHead.top, 80, g_lay.sidebarHead.bottom), ox, oy),
                L"项目", g_fmt.ui10, g_br.faint, DWRITE_TEXT_ALIGNMENT_LEADING, false);

    // ＋ 新建
    if (g_ui.hoverBtn == kBtnNewProject)
    {
        g_br.hover->SetColor(ColHover());
        FillRoundRect(rt, Shift(g_lay.btnNew, ox, oy), 5.0f, g_br.hover);
    }
    g_br.dim->SetColor(ColFgDim());
    DrawTextBox(rt, Shift(g_lay.btnNew, ox, oy), L"+", g_fmt.ui12, g_br.dim,
                DWRITE_TEXT_ALIGNMENT_CENTER, false);

    // 项目列表
    rt->PushAxisAlignedClip(Shift(g_lay.list, ox, oy), D2D1_ANTIALIAS_MODE_ALIASED);

    const bool showHits = g_search.scopeAll && !TrimStr(g_search.edit.text).empty();
    const int total = (int)g_store.projects.size();
    const int viewRows = (int)((g_lay.list.bottom - g_lay.list.top) / kRowH) + 1;

    int startIndex = g_ui.listScroll / (int)kRowH;
    if (startIndex < 0) startIndex = 0;

    for (int i = startIndex; i < total && i < startIndex + viewRows; ++i)
    {
        const Project& p = g_store.projects[i];
        float top = g_lay.list.top + (float)i * kRowH - (float)g_ui.listScroll;
        D2D1_RECT_F row = Shift(D2D1::RectF(6, top, g_lay.sidebar.right - 6, top + kRowH - 2), ox, oy);

        bool active = (p.id == g_store.activeId);
        if (active)
        {
            g_br.active->SetColor(ColActive());
            FillRoundRect(rt, row, 6.0f, g_br.active);
        }
        else if (g_ui.hoverProj == i)
        {
            g_br.hover->SetColor(ColHover());
            FillRoundRect(rt, row, 6.0f, g_br.hover);
        }

        // 圆点
        D2D1_ELLIPSE dot = D2D1::Ellipse(D2D1::Point2F(row.left + 10, (row.top + row.bottom) * 0.5f), 2.5f, 2.5f);
        if (active)
        {
            g_br.accent->SetColor(ColAccent());
            rt->FillEllipse(&dot, g_br.accent);
        }
        else
        {
            g_br.dim->SetColor(ColFgDim());
            rt->FillEllipse(&dot, g_br.dim);
        }

        // 名称
        ID2D1SolidColorBrush* nameBrush = active ? g_br.fg : g_br.dim;
        nameBrush->SetColor(active ? ColFg() : ColFgDim());
        DrawTextBox(rt, D2D1::RectF(row.left + 20, row.top, row.right - 30, row.bottom),
                    p.name, g_fmt.ui12, nameBrush, DWRITE_TEXT_ALIGNMENT_LEADING, true);

        // 行数 / 命中数
        std::wstring countText;
        if (showHits)
        {
            int hits = 0;
            std::wstring needle = TrimStr(g_search.edit.text);
            if (!needle.empty())
            {
                // 一个项目有多个页，命中数按所有页累计
                for (const DocPage& page : p.pages)
                {
                    size_t pos = 0;
                    while ((pos = page.text.find(needle, pos)) != std::wstring::npos)
                    {
                        ++hits;
                        pos += needle.size();
                    }
                }
            }
            countText = FormatInt(hits);
            // 命中为 0 时换用 faint 画刷，不要改 accent 的颜色：
            // Direct2D 要到 EndDraw 才真正光栅化，改色会污染同一批里已发出的绘制
            ID2D1SolidColorBrush* countBrush = g_br.faint;
            if (hits)
            {
                g_br.accent->SetColor(ColAccent());
                countBrush = g_br.accent;
            }
            DrawTextBox(rt, D2D1::RectF(row.right - 28, row.top, row.right - 6, row.bottom),
                        countText, g_fmt.ui10, countBrush,
                        DWRITE_TEXT_ALIGNMENT_TRAILING, false);
        }
        else
        {
            countText = FormatInt(ProjectLines(p));
            g_br.faint->SetColor(ColFgFaint());
            DrawTextBox(rt, D2D1::RectF(row.right - 28, row.top, row.right - 6, row.bottom),
                        countText, g_fmt.ui10, g_br.faint, DWRITE_TEXT_ALIGNMENT_TRAILING, false);
        }
    }

    rt->PopAxisAlignedClip();

    // 拖分隔条时把它点亮，顺手提示「宽度正在跟着鼠标走」
    if (g_ui.sideDrag)
    {
        g_br.accent->SetColor(ColAccent());
        D2D1_RECT_F bar = Shift(
            D2D1::RectF((float)g_cfg.sideW - 1.0f, g_lay.sidebar.top, (float)g_cfg.sideW,
                        g_lay.sidebar.bottom), ox, oy);
        rt->FillRectangle(&bar, g_br.accent);
    }
}

static int TailFitIndex(const std::wstring& text, int caret, float availW);

static void PaintContentHead(ID2D1RenderTarget* rt)
{
    const float ox = g_lay.pad, oy = g_lay.pad;
    Project* p = ActiveProject();
    bool editing = (g_ui.focus == kFocusName);
    std::wstring name = editing ? g_nameEdit.text : (p ? p->name : L"");

    ID2D1SolidColorBrush* brush = g_br.fg;
    brush->SetColor(ColFg());

    if (editing)
    {
        // 改名时画的是正在敲的字（只取光标左边塞得下的那一截），不是存档里的旧名字
        float availW = (g_lay.nameBox.right - g_lay.nameBox.left) - 2.0f;
        int caret = g_nameEdit.caret;
        int from  = TailFitIndex(name, caret, availW);
        std::wstring show = name.substr((size_t)from, (size_t)(caret - from));
        if (!show.empty())
        {
            DrawTextBox(rt, Shift(g_lay.nameBox, ox, oy), show, g_fmt.ui13b, brush,
                        DWRITE_TEXT_ALIGNMENT_LEADING, false);
        }

        float x = g_lay.nameBox.left + TextWidthApprox(show) + 0.5f;
        D2D1_RECT_F cur = Shift(D2D1::RectF(x, g_lay.nameBox.top + 5, x + 1.5f, g_lay.nameBox.bottom - 5), ox, oy);
        g_br.accent->SetColor(ColAccent());
        rt->FillRectangle(&cur, g_br.accent);

        D2D1_RECT_F ul = Shift(D2D1::RectF(g_lay.nameBox.left, g_lay.nameBox.bottom - 2,
                                           g_lay.nameBox.right, g_lay.nameBox.bottom - 1), ox, oy);
        rt->FillRectangle(&ul, g_br.accent);
    }
    else
    {
        DrawTextBox(rt, Shift(g_lay.nameBox, ox, oy), name, g_fmt.ui13b, brush,
                    DWRITE_TEXT_ALIGNMENT_LEADING, true);
    }

    std::wstring lines = FormatInt((long long)g_doc.lines.size()) + L" 行";
    g_br.faint->SetColor(ColFgFaint());
    DrawTextBox(rt, Shift(g_lay.lineCount, ox, oy), lines, g_fmt.ui10, g_br.faint,
                DWRITE_TEXT_ALIGNMENT_TRAILING, false);
}

// 页签名编辑时只显示光标左边能塞下的那一截（像个输入框）
static int TailFitIndex(const std::wstring& text, int caret, float availW)
{
    if (caret > (int)text.size()) caret = (int)text.size();
    float w = 0.0f;
    int i = caret;
    while (i > 0)
    {
        float cw = CharAdvPublic(text[(size_t)(i - 1)]);
        if (w + cw > availW) break;
        w += cw;
        --i;
    }
    return i;
}

static void PaintPageBar(ID2D1RenderTarget* rt)
{
    const float ox = g_lay.pad, oy = g_lay.pad;
    Project* p = ActiveProject();
    if (!p || g_lay.pageTabs.empty()) return;

    rt->PushAxisAlignedClip(Shift(g_lay.pageBar, ox, oy), D2D1_ANTIALIAS_MODE_ALIASED);

    for (size_t i = 0; i < g_lay.pageTabs.size(); ++i)
    {
        bool active = (g_lay.pageIds[i] == g_store.activePageId);
        bool hover  = (g_ui.hoverPage == (int)i) && !active;
        D2D1_RECT_F r = Shift(g_lay.pageTabs[i], ox, oy);

        if (active)
        {
            g_br.hover->SetColor(ColHover());
            FillRoundRect(rt, r, 6.0f, g_br.hover);
            g_br.accent->SetColor(ColAccent());
            D2D1_RECT_F bar = D2D1::RectF(r.left + 8, r.bottom - 2.0f, r.right - 8, r.bottom);
            rt->FillRectangle(&bar, g_br.accent);
        }
        else if (hover)
        {
            g_br.field->SetColor(ColField());
            FillRoundRect(rt, r, 6.0f, g_br.field);
        }

        ID2D1SolidColorBrush* brush = active ? g_br.fg : g_br.dim;
        brush->SetColor(active ? ColFg() : ColFgDim());

        if (active && g_ui.focus == kFocusPageName)
        {
            float availW = (r.right - r.left) - 12.0f;
            int caret = g_pageEdit.caret;
            int from  = TailFitIndex(g_pageEdit.text, caret, availW);
            std::wstring show = g_pageEdit.text.substr((size_t)from, (size_t)(caret - from));

            float x = r.left + 6.0f;
            if (!show.empty())
            {
                DrawTextBox(rt, D2D1::RectF(x, r.top, x + availW, r.bottom), show,
                            g_fmt.ui12, brush, DWRITE_TEXT_ALIGNMENT_LEADING, false);
            }
            g_br.accent->SetColor(ColAccent());
            float cx = x + TextWidthApprox(show) + 0.5f;
            D2D1_RECT_F cur = D2D1::RectF(cx, r.top + 5, cx + 1.5f, r.bottom - 5);
            rt->FillRectangle(&cur, g_br.accent);
        }
        else
        {
            DrawTextBox(rt, r, g_lay.pageLabels[i], g_fmt.ui12, brush,
                        DWRITE_TEXT_ALIGNMENT_CENTER, false);
        }
    }

    rt->PopAxisAlignedClip();

    // 末尾的「+」（固定在右侧，不跟着页签滚）
    D2D1_RECT_F add = Shift(g_lay.btnAddPage, ox, oy);
    if (g_ui.hoverBtn == kBtnAddPage)
    {
        g_br.hover->SetColor(ColHover());
        FillRoundRect(rt, add, 6.0f, g_br.hover);
    }
    g_br.dim->SetColor(ColFgDim());
    DrawTextBox(rt, add, L"+", g_fmt.ui12, g_br.dim, DWRITE_TEXT_ALIGNMENT_CENTER, false);
}

static void PaintStatusBar(ID2D1RenderTarget* rt)
{
    const float ox = g_lay.pad, oy = g_lay.pad;

    std::wstring status = g_ui.status;
    if (status.empty())
    {
        status = FormatInt((long long)g_doc.lines.size()) + L" 行 · 已保存";
    }
    g_br.faint->SetColor(ColFgFaint());
    DrawTextBox(rt, Shift(g_lay.statusText, ox, oy), status, g_fmt.ui10, g_br.faint,
                DWRITE_TEXT_ALIGNMENT_LEADING, true);

    auto drawLink = [&](const D2D1_RECT_F& box, int id, const wchar_t* label) {
        if (g_ui.hoverBtn == id)
        {
            g_br.hover->SetColor(ColHover());
            FillRoundRect(rt, Shift(box, ox, oy), 5.0f, g_br.hover);
            g_br.fg->SetColor(ColFg());
            DrawTextBox(rt, Shift(box, ox, oy), label, g_fmt.ui10, g_br.fg, DWRITE_TEXT_ALIGNMENT_CENTER, false);
        }
        else
        {
            g_br.dim->SetColor(ColFgDim());
            DrawTextBox(rt, Shift(box, ox, oy), label, g_fmt.ui10, g_br.dim, DWRITE_TEXT_ALIGNMENT_CENTER, false);
        }
    };
    drawLink(g_lay.btnCopyAll, kBtnCopyAll, L"复制全部");
    drawLink(g_lay.btnExportOne, kBtnExportOne, L"导出当前");
    drawLink(g_lay.btnExportAll, kBtnExportAll, L"导出全部");
}

static void PaintMini(ID2D1RenderTarget* rt, const std::wstring& clock)
{
    const float ox = g_lay.pad, oy = g_lay.pad;

    D2D1_ELLIPSE dot = D2D1::Ellipse(
        D2D1::Point2F(ox + (g_lay.miniDot.left + g_lay.miniDot.right) * 0.5f,
                      oy + (g_lay.miniDot.top + g_lay.miniDot.bottom) * 0.5f), 3.0f, 3.0f);
    g_br.accent->SetColor(ColAccent());
    rt->FillEllipse(&dot, g_br.accent);

    g_br.fg->SetColor(ColFg());
    DrawTextBox(rt, Shift(g_lay.miniName, ox, oy), ActiveNameOr(L"未选择项目"),
                g_fmt.ui12, g_br.fg, DWRITE_TEXT_ALIGNMENT_LEADING, true);

    g_br.faint->SetColor(ColFgFaint());
    DrawTextBox(rt, Shift(g_lay.miniCount, ox, oy), FormatInt((long long)g_doc.lines.size()),
                g_fmt.ui10, g_br.faint, DWRITE_TEXT_ALIGNMENT_TRAILING, false);

    std::wstring shortClock = clock.size() >= 5 ? clock.substr(0, 5) : clock;
    g_br.dim->SetColor(ColFgDim());
    DrawTextBox(rt, Shift(g_lay.miniTime, ox, oy), shortClock, g_fmt.mono12, g_br.dim,
                DWRITE_TEXT_ALIGNMENT_TRAILING, false);

    if (g_ui.hoverBtn == kBtnExpand)
    {
        g_br.hover->SetColor(ColHover());
        FillRoundRect(rt, Shift(g_lay.miniBtn, ox, oy), 6.0f, g_br.hover);
    }
    g_br.dim->SetColor(ColFgDim());
    DrawTextBox(rt, Shift(g_lay.miniBtn, ox, oy), L"\u203A", g_fmt.ui12, g_br.dim,
                DWRITE_TEXT_ALIGNMENT_CENTER, false);
}

static void PaintToast(ID2D1RenderTarget* rt)
{
    if (g_ui.toast.empty() || GetTickCount() > g_ui.toastUntil) return;

    float w = 0.0f;
    for (wchar_t c : g_ui.toast) w += CharAdvPublic(c);
    w += 28.0f;
    if (w > g_lay.cardW - 40) w = g_lay.cardW - 40;

    float cx = g_lay.cardW * 0.5f;
    float bottom = g_lay.cardH - (g_lay.mini ? 8.0f : kStatusH + 12.0f);
    D2D1_RECT_F box = Shift(D2D1::RectF(cx - w * 0.5f, bottom - 28, cx + w * 0.5f, bottom),
                            g_lay.pad, g_lay.pad);

    if (g_cfg.theme == 1) g_br.toast->SetColor(Rgba(22, 25, 31, 0.92f));
    else                  g_br.toast->SetColor(Rgba(240, 245, 252, 0.94f));
    FillRoundRect(rt, box, 8.0f, g_br.toast);

    if (g_cfg.theme == 1) g_br.toastTx->SetColor(Rgba(250, 250, 252));
    else                  g_br.toastTx->SetColor(Rgba(16, 20, 26));
    DrawTextBox(rt, box, g_ui.toast, g_fmt.ui10, g_br.toastTx, DWRITE_TEXT_ALIGNMENT_CENTER, true);
}

// ------------------------------------------------------------------ 主绘制
// 全量绘制：背景层 + 前景层，两者之间没有依赖
void PaintCore(ID2D1RenderTarget* rt, const std::wstring& clock)
{
    PaintBackdrop(rt);
    PaintForeground(rt, clock);
}

// 前景层：文字、选区、光标、搜索高亮、滚动条、提示条 —— 每次滚动/输入都要重画
void PaintForeground(ID2D1RenderTarget* rt, const std::wstring& clock)
{
    if (g_lay.mini)
    {
        PaintMini(rt, clock);
    }
    else
    {
        PaintTitleBar(rt, clock);
        PaintSearchBar(rt);
        PaintSidebar(rt);
        PaintContentHead(rt);
        PaintPageBar(rt);
        PaintEditor(rt);
        PaintStatusBar(rt);
    }

    PaintToast(rt);
}
