// 阿三信息（AsanInfo）- 编辑区绘制
// 文本按「视觉行」切片，一行一个 TextLayout；着色与高亮由 token / 命中区间换算成 x 偏移
#include "common.h"
#include <algorithm>
#include <cmath>
#include <cwchar>

// 行内某列对应的 x 偏移（相对文本左边界）
static float ColToX(const std::wstring& text, int from, int to)
{
    float x = 0.0f;
    int n = (int)text.size();
    if (from < 0) from = 0;
    if (to > n) to = n;
    for (int i = from; i < to; ++i) x += CharAdvPublic(text[i]);
    return x;
}

static void PaintSelectionRange(ID2D1RenderTarget* rt, size_t from, size_t to, ID2D1Brush* brush)
{
    if (from >= to) return;

    const float ox = g_lay.pad, oy = g_lay.pad;
    const float baseY = oy + g_lay.textArea.top - (float)g_doc.scrollY;

    int firstLine = 0, lastLine = 0;
    for (int i = 0; i < (int)g_doc.lines.size(); ++i)
    {
        int ls = g_doc.starts[i];
        int le = ls + (int)g_doc.lines[i].size();
        if ((size_t)le >= from && (size_t)ls <= to)
        {
            firstLine = i;
            break;
        }
    }
    for (int i = (int)g_doc.lines.size() - 1; i >= 0; --i)
    {
        int ls = g_doc.starts[i];
        int le = ls + (int)g_doc.lines[i].size();
        if ((size_t)le >= from && (size_t)ls <= to)
        {
            lastLine = i;
            break;
        }
    }

    for (int li = firstLine; li <= lastLine; ++li)
    {
        if (li < 0 || li >= (int)g_doc.vFirst.size()) continue;
        int ls = g_doc.starts[li];
        int le = ls + (int)g_doc.lines[li].size();
        int a  = (int)std::max((size_t)ls, from) - ls;
        int b  = (int)std::min((size_t)le, to) - ls;

        int vf = g_doc.vFirst[li];
        int vEnd = (li + 1 < (int)g_doc.vFirst.size()) ? g_doc.vFirst[li + 1] : (int)g_doc.vlines.size();

        for (int vi = vf; vi < vEnd; ++vi)
        {
            const VLine& v = g_doc.vlines[vi];
            int s = std::max(a, v.start);
            int e = std::min(b, v.end);
            if (s > e) continue;
            if (s == e && !(v.start == v.end && a <= v.start && b >= v.end)) continue;

            // 空行被选中时也要有一条细高亮
            float x0 = ColToX(g_doc.lines[li], v.start, s);
            float x1 = ColToX(g_doc.lines[li], v.start, e);
            if (x1 - x0 < 2.0f && s == e)
            {
                if (a != e && b != s) continue;
                x1 = x0 + 4.0f;
            }

            float y = baseY + g_doc.vtop[vi];
            D2D1_RECT_F r = D2D1::RectF(ox + g_lay.textArea.left + x0, y + 1.0f,
                                        ox + g_lay.textArea.left + x1, y + kLineH - 1.0f);
            rt->FillRectangle(&r, brush);
        }
    }
}

static void PaintSearchHits(ID2D1RenderTarget* rt)
{
    for (size_t i = 0; i < g_search.matches.size(); ++i)
    {
        size_t from = g_search.matches[i].first;
        size_t to   = g_search.matches[i].second;
        if (from >= to) continue;
        PaintSelectionRange(rt, from, to, (i == (size_t)g_search.index) ? g_br.hitCur : g_br.hitBg);
    }
}

static void PaintActiveLine(ID2D1RenderTarget* rt)
{
    int line = 0, col = 0;
    DocCaretLineCol(&line, &col);
    if (line < 0 || line >= (int)g_doc.vFirst.size()) return;

    const float ox = g_lay.pad, oy = g_lay.pad;
    const float baseY = oy + g_lay.textArea.top - (float)g_doc.scrollY;
    int vf = g_doc.vFirst[line];
    int vEnd = (line + 1 < (int)g_doc.vFirst.size()) ? g_doc.vFirst[line + 1] : (int)g_doc.vlines.size();

    for (int vi = vf; vi < vEnd; ++vi)
    {
        float y = baseY + g_doc.vtop[vi];
        D2D1_RECT_F r = D2D1::RectF(ox + g_lay.editor.left, y,
                                    ox + g_lay.editor.right - 1.0f, y + kLineH);
        rt->FillRectangle(&r, g_br.hover);
    }
}

static void PaintGutter(ID2D1RenderTarget* rt, int firstVi, int lastVi)
{
    const float ox = g_lay.pad, oy = g_lay.pad;
    const float baseY = oy + g_lay.textArea.top - (float)g_doc.scrollY;

    int activeLine = 0, activeCol = 0;
    DocCaretLineCol(&activeLine, &activeCol);

    for (int vi = firstVi; vi <= lastVi && vi < (int)g_doc.vlines.size(); ++vi)
    {
        const VLine& v = g_doc.vlines[vi];
        // 只在逻辑行首显示行号
        int vf = g_doc.vFirst[v.line];
        if (vi != vf) continue;

        float y = baseY + g_doc.vtop[vi];
        D2D1_RECT_F row = D2D1::RectF(ox + g_lay.gutter.left, y,
                                      ox + g_lay.gutter.right, y + kLineH);

        bool hovered = (g_ui.hoverGutter == v.line);
        if (hovered)
        {
            rt->FillRectangle(&row, g_br.active);
        }

        ID2D1Brush* brush = g_br.faint;
        if (hovered)          brush = g_br.caret;
        else if (v.line == activeLine) brush = g_br.dim;

        std::wstring num = FormatInt((long long)v.line + 1);
        DrawTextBox(rt, D2D1::RectF(row.left, row.top, row.right - 8, row.bottom),
                    num, g_fmt.mono10, brush, DWRITE_TEXT_ALIGNMENT_TRAILING, false);
    }
}

// 每条视觉行的 TextLayout 缓存。
// DirectWrite 成型一次不便宜，而滚动只是改变 y 偏移，行内容并没变 ——
// 把 layout 留住，滚动时每帧就只剩 DrawTextLayout。
// 里面的 drawing effect 存的是画刷指针，所以画刷必须是持久的（main.cpp 里已保证）。
static std::vector<IDWriteTextLayout*> g_lineLayout;
static std::vector<std::wstring>        g_lineText;
static float                            g_lineWrapW = -1.0f;

void PaintTextCacheClear()
{
    for (IDWriteTextLayout* p : g_lineLayout)
    {
        if (p) p->Release();
    }
    g_lineLayout.clear();
    g_lineText.clear();
    g_lineWrapW = -1.0f;
}

static void PaintTextLines(ID2D1RenderTarget* rt, int firstVi, int lastVi)
{
    const float ox = g_lay.pad, oy = g_lay.pad;
    const float baseY = oy + g_lay.textArea.top - (float)g_doc.scrollY;
    const float width = g_lay.textArea.right - g_lay.textArea.left;

    // 折行宽度变了，所有 layout 都得重来
    if (fabsf(width - g_lineWrapW) > 0.5f)
    {
        PaintTextCacheClear();
        g_lineWrapW = width;
    }

    size_t want = g_doc.vlines.size();
    if (g_lineLayout.size() != want)
    {
        for (size_t i = want; i < g_lineLayout.size(); ++i)
        {
            if (g_lineLayout[i]) g_lineLayout[i]->Release();
        }
        g_lineLayout.resize(want, nullptr);
        g_lineText.resize(want);
    }

    std::vector<Token> tokens;

    for (int vi = firstVi; vi <= lastVi && vi < (int)g_doc.vlines.size(); ++vi)
    {
        const VLine& v = g_doc.vlines[vi];
        const std::wstring& text = g_doc.lines[v.line];
        if (v.start >= v.end) continue;
        if (v.end > (int)text.size()) continue;

        std::wstring raw = text.substr(v.start, v.end - v.start);
        if (raw.empty()) continue;

        // Tab 展开成 4 个半角空格再成型：DirectWrite 的 Tab 走绝对制表位（12px 字号下是 48px 一格），
        // 跟 CharAdv 的「4 x 半角」估算对不上，带缩进的行光标和点击位置会整体漂移。
        std::wstring slice;
        std::vector<int> dispOf(raw.size() + 1);   // 原列 -> 显示列
        slice.reserve(raw.size() + 8);
        for (size_t i = 0; i < raw.size(); ++i)
        {
            dispOf[i] = (int)slice.size();
            if (raw[i] == L'\t') slice.append(4, L' ');
            else                 slice.push_back(raw[i]);
        }
        dispOf[raw.size()] = (int)slice.size();
        if (slice.empty()) continue;

        IDWriteTextLayout* layout = g_lineLayout[vi];
        if (!layout || g_lineText[vi] != slice)
        {
            if (layout) { layout->Release(); layout = nullptr; }

            if (FAILED(g_dw->CreateTextLayout(slice.c_str(), (UINT32)slice.size(), g_fmt.mono12,
                                              width + 40.0f, kLineH, &layout)) || !layout)
            {
                g_lineLayout[vi] = nullptr;
                g_lineText[vi].clear();
                continue;
            }
            layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            layout->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

            // 着色：把逻辑行的 token 裁剪到本视觉行，只在成型时设一次
            DocTokens(v.line, tokens);
            for (const Token& a : tokens)
            {
                int from = std::max(a.from, v.start);
                int to   = std::min(a.to, v.end);
                if (from >= to) continue;
                int df = dispOf[(size_t)(from - v.start)];
                int dt = dispOf[(size_t)(to   - v.start)];
                if (dt <= df) continue;
                UINT32 len = (UINT32)(dt - df);
                DWRITE_TEXT_RANGE range = { (UINT32)df, len };
                ID2D1Brush* brush = (a.kind >= 1 && a.kind <= 4) ? g_br.arc[a.kind] : g_br.fg;
                layout->SetDrawingEffect(brush, range);
            }

            g_lineLayout[vi] = layout;
            g_lineText[vi]   = slice;
        }

        float y = baseY + g_doc.vtop[vi];
        rt->DrawTextLayout(D2D1::Point2F(ox + g_lay.textArea.left, y), layout, g_br.fg);
    }
}

static void PaintCaret(ID2D1RenderTarget* rt)
{
    if (g_ui.focus != kFocusEditor) return;

    D2D1_POINT_2F p = DocCaretPoint();
    const float ox = g_lay.pad, oy = g_lay.pad;
    float x = ox + g_lay.textArea.left + p.x;
    float y = oy + g_lay.textArea.top + p.y;

    D2D1_RECT_F caret = D2D1::RectF(x, y + 2.0f, x + 1.6f, y + kLineH - 2.0f);
    rt->FillRectangle(&caret, g_br.caret);

    // IME 组合串：直接画在光标处，带下划线
    if (!g_doc.composing.empty())
    {
        IDWriteTextLayout* layout = nullptr;
        if (SUCCEEDED(g_dw->CreateTextLayout(g_doc.composing.c_str(), (UINT32)g_doc.composing.size(),
                                             g_fmt.mono12, 600.0f, kLineH, &layout)) && layout)
        {
            layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            layout->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            rt->DrawTextLayout(D2D1::Point2F(x, y), layout, g_br.caret);

            float w = 0.0f;
            for (wchar_t c : g_doc.composing) w += CharAdvPublic(c);
            D2D1_RECT_F ul = D2D1::RectF(x, y + kLineH - 4.0f, x + w, y + kLineH - 3.0f);
            rt->FillRectangle(&ul, g_br.caret);
            layout->Release();
        }
    }
}

// 细滚动条：常驻 kScrollW，悬停或拖动时向两侧各扩一点。
// 加宽只改绘制矩形，不改 textArea —— 否则会触发重新折行。
void PaintScrollbar(ID2D1RenderTarget* rt)
{
    D2D1_RECT_F track, thumb;
    if (!DocScrollBarRects(&track, &thumb)) return;

    const float ox = g_lay.pad, oy = g_lay.pad;
    const bool  active = g_ui.hoverScroll || g_ui.scrollDrag;
    const float grow   = active ? (kScrollWide - kScrollW) * 0.5f : 0.0f;

    D2D1_RECT_F r = D2D1::RectF(ox + thumb.left - grow, oy + thumb.top,
                                ox + thumb.right + grow, oy + thumb.bottom);

    ID2D1SolidColorBrush* brush = active ? g_br.dim : g_br.faint;
    brush->SetColor(active ? ColFgDim() : ColFgFaint());
    FillRoundRect(rt, r, (r.right - r.left) * 0.5f, brush);
}

void PaintEditor(ID2D1RenderTarget* rt)
{
    const float ox = g_lay.pad, oy = g_lay.pad;
    // 文字层只裁到正文区（行号槽 + 文本区）。editor 顶上的项目名/行数那一行
    // 不属于内容，滚动时半行文字会溢上去，必须靠这里挡住。
    const D2D1_RECT_F clip = D2D1::RectF(ox + g_lay.gutter.left, oy + g_lay.textArea.top,
                                         ox + g_lay.textArea.right, oy + g_lay.textArea.bottom);

    DocEnsureLayout(g_lay.textArea.right - g_lay.textArea.left);

    rt->PushAxisAlignedClip(clip, D2D1_ANTIALIAS_MODE_ALIASED);

    float viewTop = (float)g_doc.scrollY;
    float viewH   = g_lay.textArea.bottom - g_lay.textArea.top;
    int firstVi = (int)(viewTop / kLineH);
    int lastVi  = (int)((viewTop + viewH) / kLineH) + 1;
    if (firstVi < 0) firstVi = 0;
    if (lastVi >= (int)g_doc.vlines.size()) lastVi = (int)g_doc.vlines.size() - 1;

    if (!g_doc.vlines.empty())
    {
        PaintActiveLine(rt);
        PaintSearchHits(rt);

        size_t from, to;
        DocSelRange(&from, &to);
        if (from != to) PaintSelectionRange(rt, from, to, g_br.selBg);

        PaintTextLines(rt, firstVi, lastVi);
        PaintGutter(rt, firstVi, lastVi);
        PaintCaret(rt);
    }

    rt->PopAxisAlignedClip();

    // 滚动条自己在 editor 内，不受正文裁剪影响
    PaintScrollbar(rt);
}
