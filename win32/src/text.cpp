// 阿三信息（AsanInfo）- 文本模型与编辑内核
// 折行与光标定位全部自己算：字体固定等宽，字符 advance 只有「半角」「全角」两档，
// 这样测量和绘制必然一致，比依赖 DirectWrite 的 HitTest 稳定得多。
#include "common.h"
#include <cmath>
#include <cwchar>
#include <algorithm>

Metrics g_metrics;

// ------------------------------------------------------------------ 字符度量
static inline bool IsHighSurrogate(wchar_t c) { return c >= 0xD800 && c <= 0xDBFF; }
static inline bool IsWideChar(wchar_t c)
{
    // 粗略的「全角」判定：CJK、假名、谚文、全角标点
    if (c < 0x1100) return false;
    if (c <= 0x115F) return true;
    if (c < 0x2E80)  return false;
    if (c <= 0xA4CF) return true;
    if (c < 0xAC00)  return false;
    if (c <= 0xD7A3) return true;
    if (c < 0xF900)  return false;
    if (c <= 0xFAFF) return true;
    if (c < 0xFE30)  return false;
    if (c <= 0xFE6F) return true;
    if (c < 0xFF00)  return false;
    if (c <= 0xFF60) return true;
    if (c < 0xFFE0)  return false;
    if (c <= 0xFFE6) return true;
    return false;
}

static inline float CharAdv(wchar_t c)
{
    if (c == L'\t') return g_metrics.ascii * 4.0f;
    if (IsHighSurrogate(c)) return g_metrics.cjk * 2.0f;
    return IsWideChar(c) ? g_metrics.cjk : g_metrics.ascii;
}

float CharAdvPublic(wchar_t c)
{
    return CharAdv(c);
}

// 输入框可见区间：光标左边最多占六成宽（右边还有字时），剩下的留给光标后面的内容。
// 以前只画光标左边那一截，光标一往前挪后面的字就整段消失。
void TextFitWindow(const std::wstring& text, int caret, float availW, int* from, int* to)
{
    int n = (int)text.size();
    if (caret < 0) caret = 0;
    if (caret > n) caret = n;
    if (availW < 0.0f) availW = 0.0f;

    float w = 0.0f;
    int i = caret;
    float leftBudget = (caret < n) ? availW * 0.6f : availW;
    while (i > 0)
    {
        float cw = CharAdv(text[(size_t)(i - 1)]);
        if (w + cw > leftBudget) break;
        w += cw;
        --i;
    }

    int j = caret;
    while (j < n)
    {
        float cw = CharAdv(text[(size_t)j]);
        if (w + cw > availW) break;
        w += cw;
        ++j;
    }

    if (from) *from = i;
    if (to)   *to   = j;
}

void MetricsInit()
{
    if (!g_dw)
    {
        g_metrics.ascii  = kFontSize * 0.6f;
        g_metrics.cjk    = kFontSize;
        g_metrics.ascent = kLineH * 0.8f;
        return;
    }

    static const wchar_t* mono[] = { L"Cascadia Mono", L"Consolas", L"Courier New" };

    IDWriteTextFormat* fmt = nullptr;
    for (const wchar_t* name : mono)
    {
        if (SUCCEEDED(g_dw->CreateTextFormat(name, nullptr, DWRITE_FONT_WEIGHT_NORMAL,
                                             DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                             kFontSize, L"zh-CN", &fmt)) && fmt)
        {
            break;
        }
        fmt = nullptr;
    }
    if (!fmt) return;

    auto measure = [&](const wchar_t* text, UINT32 len) -> float {
        IDWriteTextLayout* layout = nullptr;
        float w = 0.0f;
        if (SUCCEEDED(g_dw->CreateTextLayout(text, len, fmt, 4000.0f, 200.0f, &layout)) && layout)
        {
            DWRITE_TEXT_METRICS m;
            ZeroMemory(&m, sizeof(m));
            if (SUCCEEDED(layout->GetMetrics(&m))) w = m.widthIncludingTrailingWhitespace;
            layout->Release();
        }
        return w;
    };

    float a = measure(L"0000000000000000", 16);
    float c = measure(L"中中中中中中中中", 8);
    if (a > 0.0f) g_metrics.ascii = a / 16.0f * 1.0f;
    if (c > 0.0f) g_metrics.cjk   = c / 8.0f;
    if (g_metrics.ascii <= 0.0f) g_metrics.ascii = kFontSize * 0.6f;
    if (g_metrics.cjk <= 0.0f)   g_metrics.cjk   = kFontSize;

    // 基线：用行高上限裁掉一点，保证文字垂直居中
    g_metrics.ascent = kLineH * 0.78f;
    fmt->Release();
}

// ------------------------------------------------------------------ 基础
static void SplitLines(const std::wstring& text, std::vector<std::wstring>& out)
{
    out.clear();
    size_t start = 0;
    for (;;)
    {
        size_t nl = text.find(L'\n', start);
        if (nl == std::wstring::npos)
        {
            std::wstring tail = text.substr(start);
            if (!tail.empty() && tail.back() == L'\r') tail.pop_back();
            out.push_back(tail);
            break;
        }
        std::wstring part = text.substr(start, nl - start);
        if (!part.empty() && part.back() == L'\r') part.pop_back();
        out.push_back(part);
        start = nl + 1;
    }
    if (out.empty()) out.push_back(L"");
}

std::wstring DocGetText()
{
    std::wstring out;
    size_t total = 0;
    for (const auto& line : g_doc.lines) total += line.size() + 1;
    out.reserve(total);
    for (size_t i = 0; i < g_doc.lines.size(); ++i)
    {
        if (i) out += L'\n';
        out += g_doc.lines[i];
    }
    return out;
}

void DocRebuildStarts()
{
    g_doc.starts.resize(g_doc.lines.size() + 1);
    int off = 0;
    for (size_t i = 0; i < g_doc.lines.size(); ++i)
    {
        g_doc.starts[i] = off;
        off += (int)g_doc.lines[i].size() + 1;
    }
    g_doc.starts[g_doc.lines.size()] = off;
    g_doc.totalLines = (int)g_doc.lines.size();
}

static void InvalidateArcs();

static void AfterEdit()
{
    DocRebuildStarts();
    g_doc.layoutW = -1.0f;
    InvalidateArcs();
    g_ui.needRepaint = true;
    // 内容变了：写回当前页，并挂上 120ms 防抖落盘（历史也在这里排上队）
    StoreMarkDirty();
}

void DocSetText(const std::wstring& text, bool keepCaret)
{
    size_t oldCaret = g_doc.caret;
    SplitLines(text, g_doc.lines);
    DocRebuildStarts();
    g_doc.undo.clear();
    g_doc.redo.clear();
    g_doc.composing.clear();
    g_doc.layoutW = -1.0f;
    g_doc.scrollY = 0;
    InvalidateArcs();
    size_t maxCaret = (size_t)g_doc.starts.back();
    if (maxCaret > 0) --maxCaret;
    g_doc.caret  = keepCaret ? (oldCaret <= maxCaret ? oldCaret : 0) : 0;
    g_doc.anchor = g_doc.caret;
    DocEnsureLayout(g_lay.textArea.right - g_lay.textArea.left);
    g_ui.needRepaint = true;
}

// ------------------------------------------------------------------ 折行
static void WrapOneLine(int lineIndex, const std::wstring& text, float avail,
                        std::vector<VLine>& out)
{
    int n = (int)text.size();
    if (n == 0 || avail <= 1.0f)
    {
        out.push_back({ lineIndex, 0, n });
        return;
    }

    int start = 0;
    float w = 0.0f;
    int lastBreak = -1;

    for (int i = 0; i < n; )
    {
        int step = (IsHighSurrogate(text[i]) && i + 1 < n) ? 2 : 1;
        float cw = CharAdv(text[i]);

        if (w + cw > avail && i > start)
        {
            int cut = (lastBreak > start) ? lastBreak : i;
            out.push_back({ lineIndex, start, cut });
            start = cut;
            w = 0.0f;
            lastBreak = -1;
            i = start;
            continue;
        }

        w += cw;
        if (text[i] == L' ' || text[i] == L'\t') lastBreak = i + 1;
        i += step;
    }
    out.push_back({ lineIndex, start, n });
}

void DocEnsureLayout(float width)
{
    if (width < 40.0f) width = 40.0f;
    if (fabsf(width - g_doc.layoutW) < 0.5f && !g_doc.vlines.empty()) return;

    PaintTextCacheClear();     // 视觉行全变了，按行缓存的 TextLayout 索引已失效
    g_doc.layoutW = width;
    g_doc.vlines.clear();
    g_doc.vtop.clear();
    g_doc.vFirst.assign(g_doc.lines.size(), 0);
    g_doc.vlines.reserve(g_doc.lines.size() + 8);
    g_doc.vtop.reserve(g_doc.lines.size() + 8);

    float y = 0.0f;
    for (int i = 0; i < (int)g_doc.lines.size(); ++i)
    {
        g_doc.vFirst[i] = (int)g_doc.vlines.size();
        size_t before = g_doc.vlines.size();
        WrapOneLine(i, g_doc.lines[i], width, g_doc.vlines);
        for (size_t k = before; k < g_doc.vlines.size(); ++k)
        {
            g_doc.vtop.push_back(y);
            y += kLineH;
        }
    }
    g_doc.contentH = y;

    float viewH = g_lay.textArea.bottom - g_lay.textArea.top;
    int maxScroll = (int)std::max(0.0f, g_doc.contentH - viewH + 8.0f);
    if (g_doc.scrollY > maxScroll) g_doc.scrollY = maxScroll;
    if (g_doc.scrollY < 0) g_doc.scrollY = 0;
}

// ------------------------------------------------------------------ 位置换算
void DocCaretLineCol(int* line, int* col)
{
    size_t pos = g_doc.caret;
    int n = (int)g_doc.lines.size();
    for (int i = 0; i < n; ++i)
    {
        int start = g_doc.starts[i];
        int end   = start + (int)g_doc.lines[i].size();
        if (pos <= (size_t)end || i == n - 1)
        {
            if (line) *line = i;
            if (col)  *col  = (int)pos - start;
            return;
        }
    }
    if (line) *line = n - 1;
    if (col)  *col  = 0;
}

size_t DocOffsetOf(int line, int col)
{
    if (line < 0) line = 0;
    if (line >= (int)g_doc.lines.size()) line = (int)g_doc.lines.size() - 1;
    int len = (int)g_doc.lines[line].size();
    if (col < 0) col = 0;
    if (col > len) col = len;
    return (size_t)(g_doc.starts[line] + col);
}

void DocSetCaret(size_t pos, bool extend)
{
    // starts 最后一项是哨兵，值等于「文本长度 + 1」；光标最多停在文本末尾，
    // 越过去就会让 substr 抛异常（编译时关了异常，等于直接退出进程）
    size_t maxPos = (size_t)g_doc.starts.back();
    if (maxPos > 0) --maxPos;
    if (pos > maxPos) pos = maxPos;
    g_doc.caret = pos;
    if (!extend) g_doc.anchor = pos;
    DocEnsureCaretVisible();
    g_ui.needRepaint = true;
}

bool DocHasSelection()
{
    return g_doc.anchor != g_doc.caret;
}

void DocSelRange(size_t* from, size_t* to)
{
    if (g_doc.anchor <= g_doc.caret)
    {
        if (from) *from = g_doc.anchor;
        if (to)   *to   = g_doc.caret;
    }
    else
    {
        if (from) *from = g_doc.caret;
        if (to)   *to   = g_doc.anchor;
    }
}

std::wstring DocSelectedText()
{
    size_t from, to;
    DocSelRange(&from, &to);
    if (from == to) return std::wstring();
    std::wstring full = DocGetText();
    if (from > full.size()) from = full.size();
    if (to > full.size()) to = full.size();
    if (from >= to) return std::wstring();
    return full.substr(from, to - from);
}

// ------------------------------------------------------------------ 撤销
static void PushUndo()
{
    UndoSnap snap;
    snap.lines  = g_doc.lines;
    snap.anchor = g_doc.anchor;
    snap.caret  = g_doc.caret;
    g_doc.undo.push_back(std::move(snap));
    if (g_doc.undo.size() > 80) g_doc.undo.erase(g_doc.undo.begin());
    g_doc.redo.clear();
}

static void ApplySnap(const UndoSnap& snap)
{
    g_doc.lines  = snap.lines;
    g_doc.anchor = snap.anchor;
    g_doc.caret  = snap.caret;
    AfterEdit();
    DocEnsureCaretVisible();
}

void DocUndo()
{
    if (g_doc.undo.empty()) return;
    UndoSnap cur;
    cur.lines  = g_doc.lines;
    cur.anchor = g_doc.anchor;
    cur.caret  = g_doc.caret;
    g_doc.redo.push_back(std::move(cur));

    UndoSnap snap = std::move(g_doc.undo.back());
    g_doc.undo.pop_back();
    ApplySnap(snap);
}

void DocRedo()
{
    if (g_doc.redo.empty()) return;
    UndoSnap cur;
    cur.lines  = g_doc.lines;
    cur.anchor = g_doc.anchor;
    cur.caret  = g_doc.caret;
    g_doc.undo.push_back(std::move(cur));

    UndoSnap snap = std::move(g_doc.redo.back());
    g_doc.redo.pop_back();
    ApplySnap(snap);
}

// ------------------------------------------------------------------ 编辑
void DocInsert(const std::wstring& text)
{
    if (text.empty()) return;
    PushUndo();

    size_t from, to;
    DocSelRange(&from, &to);
    std::wstring full = DocGetText();
    if (to > full.size()) to = full.size();
    if (from > full.size()) from = full.size();

    full = full.substr(0, from) + text + full.substr(to);
    SplitLines(full, g_doc.lines);
    g_doc.caret  = from + text.size();
    g_doc.anchor = g_doc.caret;
    AfterEdit();
    DocEnsureCaretVisible();
}

void DocInsertChar(wchar_t ch)
{
    std::wstring s(1, ch);
    DocInsert(s);
}

void DocBackspace()
{
    size_t from, to;
    DocSelRange(&from, &to);
    std::wstring full = DocGetText();
    if (from > full.size()) from = full.size();
    if (to > full.size()) to = full.size();
    if (from == to)
    {
        if (from == 0) return;
        from -= 1;
    }
    PushUndo();
    full = full.substr(0, from) + full.substr(to);
    SplitLines(full, g_doc.lines);
    g_doc.caret  = from;
    g_doc.anchor = from;
    AfterEdit();
    DocEnsureCaretVisible();
}

void DocDeleteForward()
{
    size_t from, to;
    DocSelRange(&from, &to);
    std::wstring full = DocGetText();
    if (from > full.size()) from = full.size();
    if (to > full.size()) to = full.size();
    if (from == to)
    {
        if (to >= full.size()) return;
        to += 1;
    }
    PushUndo();
    full = full.substr(0, from) + full.substr(to);
    SplitLines(full, g_doc.lines);
    g_doc.caret  = from;
    g_doc.anchor = from;
    AfterEdit();
    DocEnsureCaretVisible();
}

static void ClipboardPut(const std::wstring& text)
{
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
}

void DocCopy()
{
    std::wstring sel = DocSelectedText();
    if (sel.empty()) return;
    ClipboardPut(sel);
    UiSetToast(L"已复制 " + FormatInt((long long)sel.size()) + L" 个字符");
}

void DocCut()
{
    std::wstring sel = DocSelectedText();
    if (sel.empty()) return;
    ClipboardPut(sel);
    DocBackspace();          // 有选区时等同删除选区
    UiSetToast(L"已剪切");
}

void DocPaste()
{
    if (!OpenClipboard(g_hwnd)) return;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h)
    {
        const wchar_t* src = (const wchar_t*)GlobalLock(h);
        if (src)
        {
            std::wstring text = src;
            GlobalUnlock(h);
            // 统一换行，去掉不可见字符
            std::wstring clean;
            clean.reserve(text.size());
            for (wchar_t c : text)
            {
                if (c == L'\r') continue;
                clean.push_back(c);
            }
            CloseClipboard();
            DocInsert(clean);
            return;
        }
    }
    CloseClipboard();
}

void DocSelectAll()
{
    g_doc.anchor = 0;
    size_t end = (size_t)g_doc.starts.back();
    if (end > 0) --end;          // 哨兵是「长度 + 1」，全选终点是文本末尾
    g_doc.caret  = end;
    g_ui.needRepaint = true;
}

void DocSelectLine(int line)
{
    if (line < 0 || line >= (int)g_doc.lines.size()) return;
    g_doc.anchor = DocOffsetOf(line, 0);
    g_doc.caret  = DocOffsetOf(line, (int)g_doc.lines[line].size());
    g_ui.needRepaint = true;
}

int DocParagraphRange(int line, int* first, int* last)
{
    if (line < 0 || line >= (int)g_doc.lines.size()) return 0;
    auto isBlank = [](const std::wstring& s) { return TrimStr(s).empty(); };
    if (isBlank(g_doc.lines[line])) return 0;

    int f = line, l = line;
    while (f > 0 && !isBlank(g_doc.lines[f - 1])) --f;
    while (l + 1 < (int)g_doc.lines.size() && !isBlank(g_doc.lines[l + 1])) ++l;
    if (first) *first = f;
    if (last)  *last  = l;
    return l - f + 1;
}

void DocSelectParagraph(int line)
{
    int f = 0, l = 0;
    if (!DocParagraphRange(line, &f, &l)) return;
    g_doc.anchor = DocOffsetOf(f, 0);
    g_doc.caret  = DocOffsetOf(l, (int)g_doc.lines[l].size());
    g_ui.needRepaint = true;
}

// ------------------------------------------------------------------ 光标移动
void DocMoveCaret(int dir, bool extend, bool byWord)
{
    size_t pos = g_doc.caret;
    std::wstring full = DocGetText();

    auto isWordChar = [](wchar_t c) {
        return iswalnum((wint_t)c) || c == L'_' || c == L'-' || c == L'.' || c == L'/' || c == L':';
    };

    if (byWord)
    {
        if (dir < 0)
        {
            while (pos > 0 && !isWordChar(full[pos - 1])) --pos;
            while (pos > 0 && isWordChar(full[pos - 1]))  --pos;
        }
        else
        {
            while (pos < full.size() && !isWordChar(full[pos])) ++pos;
            while (pos < full.size() && isWordChar(full[pos]))  ++pos;
        }
    }
    else if (pos > 0 || dir > 0)
    {
        if (dir < 0) { if (pos > 0) --pos; }
        else         { if (pos < full.size()) ++pos; }
    }

    DocSetCaret(pos, extend);
}

void DocMoveLine(int delta, bool extend)
{
    int line = 0, col = 0;
    DocCaretLineCol(&line, &col);
    int target = line + delta;
    if (target < 0) target = 0;
    if (target >= (int)g_doc.lines.size()) target = (int)g_doc.lines.size() - 1;
    DocSetCaret(DocOffsetOf(target, col), extend);
}

void DocHomeEnd(bool end, bool extend)
{
    int line = 0, col = 0;
    DocCaretLineCol(&line, &col);
    int len = (int)g_doc.lines[line].size();
    DocSetCaret(DocOffsetOf(line, end ? len : 0), extend);
}

// ------------------------------------------------------------------ 滚动
// 滚动上限：内容高 + 8 的底部留白
static int DocMaxScroll()
{
    float viewH = g_lay.textArea.bottom - g_lay.textArea.top;
    return (int)std::max(0.0f, g_doc.contentH - viewH + 8.0f);
}

// 返回是否真的动了。滚到顶/底后继续滚返回 false，调用方据此跳过重绘
bool DocScrollTo(int y)
{
    int maxScroll = DocMaxScroll();
    if (y < 0) y = 0;
    if (y > maxScroll) y = maxScroll;
    if (y == g_doc.scrollY) return false;
    g_doc.scrollY = y;
    g_ui.needRepaint = true;
    return true;
}

bool DocScrollBy(int delta)
{
    return DocScrollTo(g_doc.scrollY + delta);
}

// 按 0..1 的比例定位（拖动滚动条滑块用）
void DocScrollToRatio(float ratio)
{
    if (ratio < 0.0f) ratio = 0.0f;
    if (ratio > 1.0f) ratio = 1.0f;
    DocScrollTo((int)((float)DocMaxScroll() * ratio + 0.5f));
}

// 滚动条几何（卡片坐标 DIP）。滑块高度按视口占比，最短 kScrollMinH
bool DocScrollBarRects(D2D1_RECT_F* track, D2D1_RECT_F* thumb)
{
    const D2D1_RECT_F& t = g_lay.scrollTrack;
    float viewH = t.bottom - t.top;
    int maxScroll = DocMaxScroll();
    if (viewH < 4.0f || maxScroll <= 0) return false;

    if (track) *track = t;

    float th = viewH * viewH / ((float)maxScroll + viewH);
    if (th < kScrollMinH) th = kScrollMinH;
    if (th > viewH) th = viewH;

    float ratio = (float)g_doc.scrollY / (float)maxScroll;
    if (ratio < 0.0f) ratio = 0.0f;
    if (ratio > 1.0f) ratio = 1.0f;

    if (thumb)
    {
        float top = t.top + ratio * (viewH - th);
        *thumb = D2D1::RectF(t.left, top, t.right, top + th);
    }
    return true;
}

// 光标所在视觉行的索引
static int CaretVLineIndex()
{
    int line = 0, col = 0;
    DocCaretLineCol(&line, &col);
    for (int i = (int)g_doc.vlines.size() - 1; i >= 0; --i)
    {
        const VLine& v = g_doc.vlines[i];
        if (v.line != line) continue;
        if (col >= v.start && col <= v.end) return i;
    }
    return -1;
}

void DocEnsureCaretVisible()
{
    if (g_doc.vlines.empty()) return;
    int vi = CaretVLineIndex();
    if (vi < 0) return;

    float top = g_doc.vtop[vi];
    float viewH = g_lay.textArea.bottom - g_lay.textArea.top;
    if (viewH < kLineH) return;

    if (top < g_doc.scrollY)
    {
        g_doc.scrollY = (int)top;
    }
    else if (top + kLineH > g_doc.scrollY + viewH)
    {
        g_doc.scrollY = (int)(top + kLineH - viewH);
    }
    if (g_doc.scrollY < 0) g_doc.scrollY = 0;
}

D2D1_POINT_2F DocCaretPoint()
{
    int line = 0, col = 0;
    DocCaretLineCol(&line, &col);
    int vi = CaretVLineIndex();
    if (vi < 0) return D2D1::Point2F(0.0f, 0.0f);

    const VLine& v = g_doc.vlines[vi];
    const std::wstring& text = g_doc.lines[v.line];
    float x = 0.0f;
    for (int i = v.start; i < col && i < (int)text.size(); ++i) x += CharAdv(text[i]);
    float y = g_doc.vtop[vi] - (float)g_doc.scrollY;
    return D2D1::Point2F(x, y);
}

int DocVLineAtY(float y, bool* inText)
{
    if (g_doc.vlines.empty()) return -1;
    float abs = y + (float)g_doc.scrollY;
    int idx = (int)floorf(abs / kLineH);
    if (idx < 0) idx = 0;
    if (idx >= (int)g_doc.vlines.size()) idx = (int)g_doc.vlines.size() - 1;
    if (inText) *inText = (abs >= 0.0f && abs < g_doc.contentH);
    return idx;
}

size_t DocPosAtPoint(float x, float y, int* outLine)
{
    int vi = DocVLineAtY(y, nullptr);
    if (vi < 0)
    {
        if (outLine) *outLine = 0;
        return 0;
    }
    const VLine& v = g_doc.vlines[vi];
    const std::wstring& text = g_doc.lines[v.line];
    if (outLine) *outLine = v.line;

    float acc = 0.0f;
    int col = v.start;
    while (col < v.end && col < (int)text.size())
    {
        float cw = CharAdv(text[col]);
        if (x < acc + cw * 0.5f) break;
        acc += cw;
        ++col;
    }
    return DocOffsetOf(v.line, col);
}

void DocGutterLineAt(float y, int* line)
{
    int vi = DocVLineAtY(y, nullptr);
    if (vi < 0) { if (line) *line = 0; return; }
    if (line) *line = g_doc.vlines[vi].line;
}

void DocWordAt(size_t pos, size_t* from, size_t* to)
{
    if (from) *from = pos;
    if (to)   *to   = pos;
    if (g_doc.lines.empty()) return;

    int line = 0, col = 0;
    g_doc.caret = pos;
    DocCaretLineCol(&line, &col);
    const std::wstring& text = g_doc.lines[line];
    if (text.empty()) return;

    int start = col, end = col;
    while (start > 0 && !iswspace((wint_t)text[start - 1])) --start;
    while (end < (int)text.size() && !iswspace((wint_t)text[end])) ++end;

    if (from) *from = DocOffsetOf(line, start);
    if (to)   *to   = DocOffsetOf(line, end);
}

// ------------------------------------------------------------------ 着色
static std::vector<std::vector<Token>> g_arcCache;
static std::vector<char>             g_arcReady;

static void InvalidateArcs()
{
    g_arcReady.assign(g_doc.lines.size(), 0);
    g_arcCache.assign(g_doc.lines.size(), std::vector<Token>());
}

// 手写的三个扫描器，替代 std::regex：
// 小程序用不上正则引擎（<regex> 会连带拉进异常表和 locale 表，体积翻倍），
// 而这三类模式本身很简单，手写反而更快更可控。
static inline bool IsSpaceW(wchar_t c) { return c == L' ' || c == L'\t' || c == L'\r'; }

static inline bool IsWordChar(wchar_t c)     // 对应 ECMAScript 的 \w
{
    return (c >= L'0' && c <= L'9') || (c >= L'a' && c <= L'z') ||
           (c >= L'A' && c <= L'Z') || c == L'_';
}

static inline bool IsLinkStop(wchar_t c)
{
    return IsSpaceW(c) || c == L'"' || c == L'\'' || c == L'<' || c == L'>' ||
           c == L'，' || c == L'。' || c == L'、' || c == L'）' || c == L')' ||
           c == L'】' || c == L']';
}

static inline bool IsAcctHead(wchar_t c)     // [\w.\-]
{
    return IsWordChar(c) || c == L'.' || c == L'-';
}

static inline bool IsAcctTail(wchar_t c)     // [\w.\-@#$%^&*!]
{
    return IsAcctHead(c) || c == L'@' || c == L'#' || c == L'$' || c == L'%' ||
           c == L'^' || c == L'&' || c == L'*' || c == L'!';
}

// "http://" / "https://"（不区分大小写）
static bool MatchScheme(const std::wstring& t, size_t at, size_t* skip)
{
    static const wchar_t* kHttp  = L"http://";
    static const wchar_t* kHttps = L"https://";

    auto tries = [&](const wchar_t* lit) {
        size_t k = 0;
        for (; lit[k]; ++k)
        {
            if (at + k >= t.size()) return false;
            wchar_t c = t[at + k];
            if (c >= L'A' && c <= L'Z') c = (wchar_t)(c - L'A' + L'a');
            if (c != lit[k]) return false;
        }
        *skip = k;
        return true;
    };
    return tries(kHttps) || tries(kHttp);
}

static void ScanLinks(const std::wstring& t, std::vector<Token>& out)
{
    for (size_t i = 0; i < t.size(); )
    {
        size_t skip = 0;
        if (!MatchScheme(t, i, &skip)) { ++i; continue; }

        size_t j = i + skip;
        while (j < t.size() && !IsLinkStop(t[j])) ++j;
        if (j > i + skip) out.push_back({ (int)i, (int)j, kArcLink });
        i = (j > i) ? j : i + 1;
    }
}

static void ScanPaths(const std::wstring& t, std::vector<Token>& out)
{
    for (size_t i = 0; i < t.size(); )
    {
        bool atBoundary = (i == 0) || IsSpaceW(t[i - 1]);
        if (!atBoundary) { ++i; continue; }

        bool looksPath = false;
        if (t[i] == L'/')
        {
            looksPath = true;                       // /usr/local/xxx
        }
        else if (i + 2 < t.size() && t[i + 1] == L':' && t[i + 2] == L'\\')
        {
            bool letter = (t[i] >= L'A' && t[i] <= L'Z') || (t[i] >= L'a' && t[i] <= L'z');
            looksPath = letter;                     // e:\222
        }
        if (!looksPath) { ++i; continue; }

        size_t j = i;
        while (j < t.size() && !IsSpaceW(t[j])) ++j;
        out.push_back({ (int)i, (int)j, kArcPath });
        i = (j > i) ? j : i + 1;
    }
}

static void ScanAccts(const std::wstring& t, std::vector<Token>& out)
{
    for (size_t i = 0; i < t.size(); )
    {
        if (!IsAcctHead(t[i])) { ++i; continue; }

        size_t a = i;
        while (i < t.size() && IsAcctHead(t[i])) ++i;
        if (i - a < 2 || i >= t.size() || t[i] != L'/') continue;

        size_t slash = i;
        size_t b = slash + 1;
        while (b < t.size() && IsAcctTail(t[b])) ++b;
        if (b - (slash + 1) < 2) continue;

        // 别把 URL 的尾巴也涂成账号色
        bool insideLink = false;
        for (const Token& k : out)
        {
            if (k.kind == kArcLink && (int)a >= k.from && (int)a < k.to) { insideLink = true; break; }
        }
        if (!insideLink) out.push_back({ (int)a, (int)b, kArcAcct });
        i = b;
    }
}

static void ComputeArcs(int index)
{
    std::vector<Token>& out = g_arcCache[index];
    out.clear();
    if (index < 0 || index >= (int)g_doc.lines.size()) return;

    const std::wstring& text = g_doc.lines[index];
    if (text.empty()) return;

    // 整行是一个启动参数
    std::wstring trimmed = TrimStr(text);
    if (trimmed.size() > 1 && (trimmed.rfind(L"-D", 0) == 0 || trimmed.rfind(L"--", 0) == 0))
    {
        int start = (int)(text.find(trimmed));
        out.push_back({ start, start + (int)trimmed.size(), kArcParam });
        return;   // 参数行不再叠加其它样式，避免颜色打架
    }

    ScanLinks(text, out);
    ScanPaths(text, out);
    ScanAccts(text, out);

    std::sort(out.begin(), out.end(), [](const Token& a, const Token& b) {
        return a.from < b.from || (a.from == b.from && a.to < b.to);
    });

    // 去重叠：保留先出现的
    int lastTo = -1;
    std::vector<Token> filtered;
    filtered.reserve(out.size());
    for (const Token& a : out)
    {
        if (a.from < lastTo) continue;
        filtered.push_back(a);
        lastTo = a.to;
    }
    out.swap(filtered);
}

void DocTokens(int lineIndex, std::vector<Token>& out)
{
    out.clear();
    if (lineIndex < 0 || lineIndex >= (int)g_doc.lines.size()) return;
    if ((int)g_arcReady.size() != (int)g_doc.lines.size())
    {
        InvalidateArcs();
    }
    if (!g_arcReady[lineIndex])
    {
        ComputeArcs(lineIndex);
        g_arcReady[lineIndex] = 1;
    }
    out = g_arcCache[lineIndex];
}
