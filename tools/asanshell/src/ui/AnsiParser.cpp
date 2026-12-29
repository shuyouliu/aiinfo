#include "ui/AnsiParser.h"

#include <QByteArray>
#include <QString>
#include <QUrl>

#include <algorithm>

namespace {

inline quint32 rgb(int r, int g, int b)
{
    return 0xFF000000u | (static_cast<quint32>(r & 0xFF) << 16)
           | (static_cast<quint32>(g & 0xFF) << 8) | static_cast<quint32>(b & 0xFF);
}

const quint32 kAnsi16[16] = {
    rgb(0x00, 0x00, 0x00), rgb(0xcd, 0x00, 0x00), rgb(0x00, 0xcd, 0x00), rgb(0xcd, 0xcd, 0x00),
    rgb(0x00, 0x00, 0xee), rgb(0xcd, 0x00, 0xcd), rgb(0x00, 0xcd, 0xcd), rgb(0xe5, 0xe5, 0xe5),
    rgb(0x7f, 0x7f, 0x7f), rgb(0xff, 0x00, 0x00), rgb(0x00, 0xff, 0x00), rgb(0xff, 0xff, 0x00),
    rgb(0x5c, 0x5c, 0xff), rgb(0xff, 0x00, 0xff), rgb(0x00, 0xff, 0xff), rgb(0xff, 0xff, 0xff),
};

// 简化版 wcwidth：返回显示宽度 2 / 1 / 0
int charWidth(char32_t cp)
{
    if (cp == 0)
        return 0;
    if (cp < 32)
        return 0;
    if (cp < 0x7F)
        return 1;

    // 组合附加符号
    if ((cp >= 0x0300 && cp <= 0x036F) || (cp >= 0x1AB0 && cp <= 0x1AFF)
        || (cp >= 0x1DC0 && cp <= 0x1DFF) || (cp >= 0x20D0 && cp <= 0x20FF)
        || (cp >= 0xFE20 && cp <= 0xFE2F) || cp == 0x200B || cp == 0x200C || cp == 0x200D
        || (cp >= 0xFE00 && cp <= 0xFE0F))
        return 0;

    // 宽字符（东亚）
    if ((cp >= 0x1100 && cp <= 0x115F) || (cp >= 0x2E80 && cp <= 0x303E)
        || (cp >= 0x3041 && cp <= 0x33FF) || (cp >= 0x3400 && cp <= 0x4DBF)
        || (cp >= 0x4E00 && cp <= 0x9FFF) || (cp >= 0xA000 && cp <= 0xA4CF)
        || (cp >= 0xA960 && cp <= 0xA97F) || (cp >= 0xAC00 && cp <= 0xD7A3)
        || (cp >= 0xF900 && cp <= 0xFAFF) || (cp >= 0xFE10 && cp <= 0xFE19)
        || (cp >= 0xFE30 && cp <= 0xFE6F) || (cp >= 0xFF00 && cp <= 0xFF60)
        || (cp >= 0xFFE0 && cp <= 0xFFE6) || (cp >= 0x1F300 && cp <= 0x1F64F)
        || (cp >= 0x1F900 && cp <= 0x1F9FF) || (cp >= 0x20000 && cp <= 0x3FFFD))
        return 2;

    return 1;
}

} // namespace

namespace TermColor {

quint32 ansi16(int index)
{
    if (index < 0 || index > 15)
        return kFgDefault;
    return kAnsi16[index];
}

quint32 ansi256(int index)
{
    if (index < 0)
        return kFgDefault;
    if (index < 16)
        return ansi16(index);
    if (index < 232) {
        const int v = index - 16;
        static const int steps[6] = {0, 95, 135, 175, 215, 255};
        return rgb(steps[v / 36], steps[(v / 6) % 6], steps[v % 6]);
    }
    if (index < 256) {
        const int g = 8 + (index - 232) * 10;
        return rgb(g, g, g);
    }
    return kFgDefault;
}

} // namespace TermColor

// ============================ TerminalBuffer ============================

TerminalBuffer::TerminalBuffer(int cols, int rows, int scrollback)
    : m_cols(std::max(2, cols)), m_rows(std::max(1, rows)), m_scrollback(std::max(0, scrollback))
{
    reset();
}

void TerminalBuffer::reset(bool clearScrollback)
{
    if (clearScrollback || m_lines.isEmpty()) {
        m_lines.clear();
    }
    for (int i = 0; i < m_rows; ++i)
        pushLine();
    m_top = m_lines.size() - m_rows;
    m_scrollTop = 0;
    m_scrollBottom = m_rows - 1;
    m_cx = 0;
    m_cy = 0;
    m_inAlt = false;
    m_viewOffset = 0;
    m_saved = CursorState{};
    m_curFg = TermColor::kFgDefault;
    m_curBg = TermColor::kBgDefault;
    m_curFlags = 0;
    ++m_revision;
}

void TerminalBuffer::pushLine()
{
    QVector<Cell> line(m_cols);
    for (auto &c : line) {
        c.ch = U' ';
        c.fg = TermColor::kFgDefault;
        c.bg = TermColor::kBgDefault;
        c.width = 1;
    }
    m_lines.append(std::move(line));
}

void TerminalBuffer::clearLine(int absLine)
{
    if (absLine < 0 || absLine >= m_lines.size())
        return;
    auto &line = m_lines[absLine];
    for (auto &c : line) {
        c.ch = U' ';
        c.fg = TermColor::kFgDefault;
        c.bg = TermColor::kBgDefault;
        c.flags = 0;
        c.width = 1;
    }
}

// 擦除用的空白格：必须带上默认前/背景哨兵值。
// 早期版本用 Cell{} 填充，其 bg=0（不透明黑），渲染层会把整段擦除区域画成黑条。
Cell TerminalBuffer::blankCell() const
{
    Cell c;
    c.ch = U' ';
    c.fg = TermColor::kFgDefault;
    c.bg = (m_curBg == TermColor::kBgDefault) ? TermColor::kBgDefault : m_curBg;
    c.flags = 0;
    c.width = 1;
    return c;
}

QVector<Cell> TerminalBuffer::blankLineCache() const
{
    QVector<Cell> line(m_cols);
    for (auto &c : line) {
        c.ch = U' ';
        c.fg = TermColor::kFgDefault;
        c.bg = TermColor::kBgDefault;
        c.flags = 0;
        c.width = 1;
    }
    return line;
}

void TerminalBuffer::trimScrollback()
{
    const int maxLines = m_scrollback + m_rows;
    while (m_lines.size() > maxLines && m_top > 0) {
        m_lines.removeFirst();
        --m_top;
    }
}

const Cell &TerminalBuffer::at(int absLine, int col) const
{
    static const Cell empty{};
    if (absLine < 0 || absLine >= m_lines.size())
        return empty;
    const auto &line = m_lines[absLine];
    if (col < 0 || col >= line.size())
        return empty;
    return line[col];
}

Cell &TerminalBuffer::atMutable(int absLine, int col)
{
    static Cell scratch{};
    ensureLine(absLine);
    if (absLine < 0 || absLine >= m_lines.size())
        return scratch;
    auto &line = m_lines[absLine];
    if (col < 0 || col >= line.size())
        return scratch;
    return line[col];
}

const Cell &TerminalBuffer::screenAt(int row, int col) const
{
    return at(m_top + row, col);
}

void TerminalBuffer::ensureLine(int absLine)
{
    while (absLine >= m_lines.size())
        pushLine();
}

void TerminalBuffer::clampCursor()
{
    if (m_cx < 0)
        m_cx = 0;
    if (m_cx > m_cols)
        m_cx = m_cols;
    if (m_cy < 0)
        m_cy = 0;
    if (m_cy >= m_rows)
        m_cy = m_rows - 1;
}

void TerminalBuffer::resize(int cols, int rows)
{
    cols = std::max(2, cols);
    rows = std::max(1, rows);
    if (cols == m_cols && rows == m_rows)
        return;

    const int oldCols = m_cols;
    const int oldRows = m_rows;

    for (auto &line : m_lines) {
        if (cols > oldCols) {
            line.resize(cols);
            for (int i = oldCols; i < cols; ++i) {
                line[i].ch = U' ';
                line[i].fg = TermColor::kFgDefault;
                line[i].bg = TermColor::kBgDefault;
                line[i].width = 1;
            }
        } else {
            line.resize(cols);
            if (!line.isEmpty()) {
                auto &last = line.last();
                if (last.width == 2 || last.width == 0) {
                    last.ch = U' ';
                    last.width = 1;
                }
            }
        }
    }

    m_cols = cols;
    m_rows = rows;
    m_scrollTop = 0;
    m_scrollBottom = rows - 1;

    if (oldRows != rows) {
        // 保证可见区正好 rows 行，多退少补
        if (m_top + m_rows > m_lines.size()) {
            while (m_top + m_rows > m_lines.size())
                pushLine();
        }
    }

    if (m_cy >= m_rows)
        m_cy = m_rows - 1;
    if (m_cx > m_cols)
        m_cx = m_cols;

    m_viewOffset = 0;
    ++m_revision;
}

void TerminalBuffer::putChar(char32_t ch, int width)
{
    if (m_cx >= m_cols) {
        if (m_autoWrap) {
            m_cx = 0;
            lineFeed();
        } else {
            m_cx = m_cols - 1;
        }
    }
    if (width <= 0)
        return;
    if (width == 2 && m_cx == m_cols - 1) {
        // 宽字符放不下，先换行
        if (m_autoWrap) {
            m_cx = 0;
            lineFeed();
        } else {
            width = 1;
        }
    }

    const int absLine = m_top + m_cy;

    // 清理被覆盖位置上原有的宽字符配对，避免残影
    const Cell blank = blankCell();
    auto clearPair = [&](int col) {
        if (col < 0 || col >= m_cols)
            return;
        Cell &c = atMutable(absLine, col);
        if (c.width == 2) {
            atMutable(absLine, col) = blank;
            if (col + 1 < m_cols)
                atMutable(absLine, col + 1) = blank;
        } else if (c.width == 0) {
            atMutable(absLine, col) = blank;
            if (col - 1 >= 0) {
                Cell &prev = atMutable(absLine, col - 1);
                if (prev.width == 2)
                    atMutable(absLine, col - 1) = blank;
            }
        } else {
            atMutable(absLine, col) = blank;
        }
    };

    clearPair(m_cx);
    if (width == 2)
        clearPair(m_cx + 1);

    Cell &cell = atMutable(absLine, m_cx);
    cell.ch = ch;
    cell.fg = m_curFg;
    cell.bg = m_curBg;
    cell.flags = m_curFlags;
    cell.width = static_cast<quint8>(width);

    if (width == 2 && m_cx + 1 < m_cols) {
        Cell &second = atMutable(absLine, m_cx + 1);
        second.ch = 0;
        second.fg = m_curFg;
        second.bg = m_curBg;
        second.flags = m_curFlags;
        second.width = 0;
    }

    m_cx += width;
    ++m_revision;
}

void TerminalBuffer::lineFeed()
{
    if (m_cy < m_scrollBottom) {
        ++m_cy;
    } else if (m_scrollTop == 0 && m_scrollBottom == m_rows - 1
               && m_top + m_rows < m_lines.size()) {
        // 全屏滚动且缓冲区下方还有行：直接复用，保留回滚历史
        ++m_top;
    } else {
        scrollRegionUp(1);
    }
    if (m_viewOffset != 0)
        m_viewOffset = 0;     // 有新输出自动回到底部
    ++m_revision;
}

void TerminalBuffer::carriageReturn()
{
    m_cx = 0;
}

void TerminalBuffer::backspace()
{
    if (m_cx > 0)
        --m_cx;
}

void TerminalBuffer::tab(int n)
{
    for (int i = 0; i < n; ++i) {
        int next = ((m_cx / m_tabStop) + 1) * m_tabStop;
        if (next >= m_cols)
            next = m_cols - 1;
        m_cx = next;
    }
}

void TerminalBuffer::eraseInLine(int mode)
{
    const int line = m_top + m_cy;
    const Cell blank = blankCell();
    if (mode == 0) {
        for (int c = m_cx; c < m_cols; ++c)
            atMutable(line, c) = blank;
    } else if (mode == 1) {
        for (int c = 0; c <= m_cx && c < m_cols; ++c)
            atMutable(line, c) = blank;
    } else {
        clearLine(line);
    }
    ++m_revision;
}

void TerminalBuffer::eraseInDisplay(int mode)
{
    if (mode == 0) {
        eraseInLine(0);
        for (int y = m_cy + 1; y < m_rows; ++y)
            clearLine(m_top + y);
    } else if (mode == 1) {
        eraseInLine(1);
        for (int y = 0; y < m_cy; ++y)
            clearLine(m_top + y);
    } else if (mode == 2) {
        for (int y = 0; y < m_rows; ++y)
            clearLine(m_top + y);
    }
    ++m_revision;
}

void TerminalBuffer::eraseChars(int n)
{
    const int line = m_top + m_cy;
    const Cell blank = blankCell();
    for (int i = 0; i < n && m_cx + i < m_cols; ++i)
        atMutable(line, m_cx + i) = blank;
    ++m_revision;
}

void TerminalBuffer::insertChars(int n)
{
    const int line = m_top + m_cy;
    for (int c = m_cols - 1; c >= m_cx + n; --c)
        atMutable(line, c) = atMutable(line, c - n);
    const Cell blank = blankCell();
    for (int i = 0; i < n && m_cx + i < m_cols; ++i)
        atMutable(line, m_cx + i) = blank;
    ++m_revision;
}

void TerminalBuffer::deleteChars(int n)
{
    const int line = m_top + m_cy;
    const Cell blank = blankCell();
    for (int c = m_cx; c < m_cols; ++c) {
        if (c + n < m_cols)
            atMutable(line, c) = atMutable(line, c + n);
        else
            atMutable(line, c) = blank;
    }
    ++m_revision;
}

void TerminalBuffer::insertLines(int n)
{
    const int top = std::max(m_cy, m_scrollTop);
    const int bottom = m_scrollBottom;
    n = std::max(1, std::min(n, bottom - top + 1));
    for (int y = bottom; y >= top + n; --y)
        m_lines[m_top + y] = m_lines[m_top + y - n];
    for (int y = top; y < top + n && y <= bottom; ++y)
        clearLine(m_top + y);
    ++m_revision;
}

void TerminalBuffer::deleteLines(int n)
{
    const int top = std::max(m_cy, m_scrollTop);
    const int bottom = m_scrollBottom;
    n = std::max(1, std::min(n, bottom - top + 1));
    for (int y = top; y <= bottom; ++y) {
        if (y + n <= bottom)
            m_lines[m_top + y] = m_lines[m_top + y + n];
        else
            clearLine(m_top + y);
    }
    ++m_revision;
}

void TerminalBuffer::scrollRegionUp(int n)
{
    const int top = m_scrollTop;
    const int bottom = m_scrollBottom;
    if (bottom <= top) {
        clearLine(m_top + top);
        return;
    }
    n = std::max(1, std::min(n, bottom - top + 1));
    for (int y = top; y <= bottom; ++y) {
        const int src = y + n;
        if (src <= bottom)
            m_lines[m_top + y] = m_lines[m_top + src];
        else
            m_lines[m_top + y] = blankLineCache();
    }
    ++m_revision;
}

void TerminalBuffer::scrollRegionDown(int n)
{
    const int top = m_scrollTop;
    const int bottom = m_scrollBottom;
    if (bottom <= top) {
        clearLine(m_top + top);
        return;
    }
    n = std::max(1, std::min(n, bottom - top + 1));
    for (int y = bottom; y >= top; --y) {
        const int src = y - n;
        if (src >= top)
            m_lines[m_top + y] = m_lines[m_top + src];
        else
            m_lines[m_top + y] = blankLineCache();
    }
    ++m_revision;
}

void TerminalBuffer::scrollUp(int n)
{
    scrollRegionUp(n);
}

void TerminalBuffer::scrollDown(int n)
{
    scrollRegionDown(n);
}

void TerminalBuffer::setScrollRegion(int top, int bottom)
{
    // 参数为 1 基；0 表示缺省。非法或过小则复位为全屏。
    int t = (top <= 0) ? 1 : top;
    int b = (bottom <= 0) ? m_rows : bottom;
    t = std::clamp(t, 1, m_rows);
    b = std::clamp(b, 1, m_rows);
    if (t >= b) {
        m_scrollTop = 0;
        m_scrollBottom = m_rows - 1;
    } else {
        m_scrollTop = t - 1;
        m_scrollBottom = b - 1;
    }
    // DECSTBM 会把光标移到滚动区左上角
    m_cx = 0;
    m_cy = m_scrollTop;
    ++m_revision;
}

void TerminalBuffer::setCursor(int row, int col)
{
    m_cy = std::clamp(row - 1, 0, m_rows - 1);
    m_cx = std::clamp(col - 1, 0, m_cols);
    ++m_revision;
}

void TerminalBuffer::moveCursor(int dRow, int dCol)
{
    m_cy = std::clamp(m_cy + dRow, 0, m_rows - 1);
    m_cx = std::clamp(m_cx + dCol, 0, m_cols);
    ++m_revision;
}

void TerminalBuffer::saveCursor()
{
    m_saved.x = m_cx;
    m_saved.y = m_cy;
    m_saved.fg = 0;
    m_saved.bg = 0;
    m_saved.flags = 0;
}

void TerminalBuffer::restoreCursor()
{
    m_cx = std::clamp(m_saved.x, 0, m_cols);
    m_cy = std::clamp(m_saved.y, 0, m_rows - 1);
    ++m_revision;
}

void TerminalBuffer::enterAltScreen()
{
    if (m_inAlt)
        return;
    m_mainLines = m_lines;
    m_mainTop = m_top;

    // 1049 语义：进入前保存光标，退出后恢复
    m_saved.x = m_cx;
    m_saved.y = m_cy;
    m_saved.fg = m_curFg;
    m_saved.bg = m_curBg;
    m_saved.flags = m_curFlags;

    m_lines.clear();
    for (int i = 0; i < m_rows; ++i)
        pushLine();
    m_top = 0;
    m_scrollTop = 0;
    m_scrollBottom = m_rows - 1;
    m_cx = 0;
    m_cy = 0;
    m_inAlt = true;
    m_viewOffset = 0;
    ++m_revision;
}

void TerminalBuffer::leaveAltScreen()
{
    if (!m_inAlt)
        return;
    m_lines = m_mainLines;
    m_mainLines.clear();
    m_top = m_mainTop;
    if (m_top + m_rows > m_lines.size())
        m_top = std::max(0, static_cast<int>(m_lines.size()) - m_rows);
    // 回到进入备用屏时的光标位置，否则退出 vim 后提示符会跑到屏幕顶部
    m_cx = std::clamp(m_saved.x, 0, m_cols);
    m_cy = std::clamp(m_saved.y, 0, m_rows - 1);
    m_scrollTop = 0;
    m_scrollBottom = m_rows - 1;
    m_inAlt = false;
    m_viewOffset = 0;
    ++m_revision;
}

void TerminalBuffer::setAttributes(quint32 fg, quint32 bg, quint8 flags)
{
    m_curFg = fg;
    m_curBg = bg;
    m_curFlags = flags;
}

void TerminalBuffer::scrollViewBy(int lines)
{
    const int maxOffset = std::max(0, m_top);
    m_viewOffset = std::clamp(m_viewOffset + lines, 0, maxOffset);
    ++m_revision;
}

void TerminalBuffer::scrollToBottom()
{
    m_viewOffset = 0;
    ++m_revision;
}

void TerminalBuffer::scrollToTop()
{
    m_viewOffset = std::max(0, m_top);
    ++m_revision;
}

void TerminalBuffer::setScrollOffset(int linesFromBottom)
{
    m_viewOffset = std::clamp(linesFromBottom, 0, std::max(0, m_top));
    ++m_revision;
}

QString TerminalBuffer::lineText(int absLine) const
{
    if (absLine < 0 || absLine >= m_lines.size())
        return {};
    const auto &line = m_lines[absLine];
    QString out;
    out.reserve(line.size());
    for (const auto &c : line) {
        if (c.width == 0)
            continue;
        if (c.ch == 0)
            out.append(QChar(' '));
        else
            out.append(QString::fromUcs4(&c.ch, 1));
    }
    while (out.endsWith(' '))
        out.chop(1);
    return out;
}

QByteArray TerminalBuffer::takeResponse()
{
    QByteArray out = m_response;
    m_response.clear();
    return out;
}

void TerminalBuffer::queueResponse(const QByteArray &b)
{
    m_response.append(b);
}

// ============================ AnsiParser ============================

AnsiParser::AnsiParser(TerminalBuffer *buffer)
    : m_buf(buffer)
{
}

void AnsiParser::reset()
{
    m_state = State::Ground;
    m_params.clear();
    m_paramStr.clear();
    m_privatePrefix = 0;
    m_intermediate = 0;
    m_fg = TermColor::kFgDefault;
    m_bg = TermColor::kBgDefault;
    m_flags = 0;
    m_cp = 0;
    m_need = 0;
    m_seen = 0;
}

void AnsiParser::utf8Byte(unsigned char b)
{
    if (m_need == 0) {
        if ((b & 0x80) == 0) {
            handleChar(b);
            return;
        } else if ((b & 0xE0) == 0xC0) {
            m_cp = b & 0x1F;
            m_need = 1;
        } else if ((b & 0xF0) == 0xE0) {
            m_cp = b & 0x0F;
            m_need = 2;
        } else if ((b & 0xF8) == 0xF0) {
            m_cp = b & 0x07;
            m_need = 3;
        } else {
            handleChar(0xFFFD);
            return;
        }
        m_seen = 0;
        return;
    }

    if ((b & 0xC0) != 0x80) {
        // 非法续字节，丢弃并重新解释
        m_cp = 0;
        m_need = 0;
        m_seen = 0;
        utf8Byte(b);
        return;
    }

    m_cp = (m_cp << 6) | (b & 0x3F);
    if (++m_seen == m_need) {
        char32_t cp = m_cp;
        m_cp = 0;
        m_need = 0;
        m_seen = 0;
        handleChar(cp);
    }
}

void AnsiParser::handleChar(char32_t ch)
{
    const int w = charWidth(ch);
    if (w == 0)
        return;      // 组合字符暂不叠加（简化处理）
    m_buf->putChar(ch, w);
}

void AnsiParser::handleControl(char ch)
{
    switch (static_cast<unsigned char>(ch)) {
    case 0x07: break;                    // BEL
    case 0x08: m_buf->backspace(); break;
    case 0x09: m_buf->tab(); break;
    case 0x0A:
    case 0x0B:
    case 0x0C: m_buf->lineFeed(); break;
    case 0x0D: m_buf->carriageReturn(); break;
    case 0x1B: m_state = State::Escape; m_params.clear(); m_paramStr.clear();
               m_privatePrefix = 0; m_intermediate = 0; break;
    default: break;
    }
}

void AnsiParser::feed(const QByteArray &bytes)
{
    for (int i = 0; i < bytes.size(); ++i) {
        const unsigned char b = static_cast<unsigned char>(bytes.at(i));

        if (m_state == State::Ground) {
            if (b < 0x20 || b == 0x7F) {
                handleControl(static_cast<char>(b));
                continue;
            }
            if (b < 0x80) {
                handleChar(b);
                continue;
            }
            utf8Byte(b);
            continue;
        }

        if (m_state == State::Osc) {
            m_oscBuf.append(static_cast<char>(b));
            if (b == 0x07) {                       // BEL 结束
                m_oscBuf.chop(1);
                m_state = State::Ground;
                handleOsc(m_oscBuf);
            } else if (m_oscBuf.size() >= 2 && m_oscBuf.endsWith("\x1b\\")) {
                m_oscBuf.chop(2);
                m_state = State::Ground;
                handleOsc(m_oscBuf);
            } else if (m_oscBuf.size() > 4096) {
                m_oscBuf.clear();
                m_state = State::Ground;
            }
            continue;
        }

        if (m_state == State::Escape) {
            m_state = State::Ground;
            switch (b) {
            case '[': m_state = State::Csi; m_params.clear(); m_paramStr.clear();
                      m_privatePrefix = 0; m_intermediate = 0; break;
            case ']': m_state = State::Osc; m_oscBuf.clear(); break;
            case 'P': m_state = State::DcsIgnore; break;
            case '(': case ')': case '*': case '+': case '-': case '.':
                m_state = State::Charset; break;
            case '7': m_buf->saveCursor(); break;
            case '8': m_buf->restoreCursor(); break;
            case 'D': m_buf->lineFeed(); break;
            case 'M': m_buf->scrollDown(1); break;
            case 'E': m_buf->carriageReturn(); m_buf->lineFeed(); break;
            case 'c': m_buf->reset(true); reset(); m_buf->setAttributes(m_fg, m_bg, m_flags); break;
            case '=': case '>': break;
            default: break;
            }
            continue;
        }

        if (m_state == State::Charset) {
            m_state = State::Ground;
            continue;
        }

        if (m_state == State::DcsIgnore) {
            if (b == 0x1B) {
                m_state = State::Escape;
            } else if (b == 0x07) {
                m_state = State::Ground;
            }
            continue;
        }

        // State::Csi
        if (b >= 0x20 && b <= 0x3F) {
            if (b >= '0' && b <= '9') {
                m_paramStr.append(static_cast<char>(b));
            } else if (b == ';') {
                m_params.append(m_paramStr.isEmpty() ? 0 : m_paramStr.toInt());
                m_paramStr.clear();
            } else if (b == '?' || b == '>' || b == '!' || b == '=') {
                m_privatePrefix = static_cast<char>(b);
            } else if (b == ':') {
                // 子参数，忽略
            } else {
                m_intermediate = static_cast<char>(b);
            }
            continue;
        }

        if (b >= 0x40 && b <= 0x7E) {
            m_params.append(m_paramStr.isEmpty() ? 0 : m_paramStr.toInt());
            m_paramStr.clear();
            m_state = State::Ground;
            executeCsi(static_cast<char>(b));
            continue;
        }

        // 其他字节，序列中断
        m_state = State::Ground;
    }
}

// OSC 7 是 shell / 终端约定报告当前工作目录的标准序列：
//   ESC ] 7 ; file://<host>/<绝对路径> BEL
// 有的 shell 会带百分号转义，这里只取路径部分。
void AnsiParser::handleOsc(const QByteArray &payload)
{
    if (!payload.startsWith("7;"))
        return;
    const QString body = QString::fromUtf8(payload.mid(2));
    const int scheme = body.indexOf(QStringLiteral("file://"));
    if (scheme < 0)
        return;
    const int slash = body.indexOf(QLatin1Char('/'), scheme + 7);
    if (slash < 0)
        return;
    QString path = body.mid(slash);
    path = QUrl::fromPercentEncoding(path.toUtf8());
    if (path.isEmpty() || !path.startsWith(QLatin1Char('/')))
        return;
    while (path.size() > 1 && path.endsWith(QLatin1Char('/')))
        path.chop(1);
    m_oscCwd = path;
}

QString AnsiParser::takeOscCwd()
{
    const QString s = m_oscCwd;
    m_oscCwd.clear();
    return s;
}

void AnsiParser::applySgr(const QVector<int> &params)
{
    if (params.isEmpty() || (params.size() == 1 && params.at(0) == 0)) {
        m_fg = TermColor::kFgDefault;
        m_bg = TermColor::kBgDefault;
        m_flags = 0;
        return;
    }

    for (int i = 0; i < params.size(); ++i) {
        const int p = params.at(i);
        switch (p) {
        case 0: m_fg = TermColor::kFgDefault; m_bg = TermColor::kBgDefault; m_flags = 0; break;
        case 1: m_flags |= CellFlag::Bold; break;
        case 2: m_flags |= CellFlag::Dim; break;
        case 3: m_flags |= CellFlag::Italic; break;
        case 4: m_flags |= CellFlag::Underline; break;
        case 7: m_flags |= CellFlag::Reverse; break;
        case 21:
        case 22: m_flags &= static_cast<quint8>(~CellFlag::Bold); m_flags &= static_cast<quint8>(~CellFlag::Dim); break;
        case 23: m_flags &= static_cast<quint8>(~CellFlag::Italic); break;
        case 24: m_flags &= static_cast<quint8>(~CellFlag::Underline); break;
        case 27: m_flags &= static_cast<quint8>(~CellFlag::Reverse); break;
        case 39: m_fg = TermColor::kFgDefault; break;
        case 49: m_bg = TermColor::kBgDefault; break;
        case 38:
        case 48: {
            const bool isFg = (p == 38);
            if (i + 2 < params.size() && params.at(i + 1) == 5) {
                const int idx = params.at(i + 2);
                const quint32 c = TermColor::ansi256(idx);
                (isFg ? m_fg : m_bg) = c;
                i += 2;
            } else if (i + 4 < params.size() && params.at(i + 1) == 2) {
                const quint32 c = rgb(params.at(i + 2), params.at(i + 3), params.at(i + 4));
                (isFg ? m_fg : m_bg) = c;
                i += 4;
            }
            break;
        }
        default:
            if (p >= 30 && p <= 37)
                m_fg = TermColor::ansi16(p - 30);
            else if (p >= 90 && p <= 97)
                m_fg = TermColor::ansi16(p - 90 + 8);
            else if (p >= 40 && p <= 47)
                m_bg = TermColor::ansi16(p - 40);
            else if (p >= 100 && p <= 107)
                m_bg = TermColor::ansi16(p - 100 + 8);
            break;
        }
    }
}

void AnsiParser::executeCsi(char final)
{
    auto P = [this](int i, int def) {
        if (i >= m_params.size())
            return def;
        const int v = m_params.at(i);
        return v == 0 ? def : v;
    };

    switch (final) {
    case 'A': m_buf->moveCursor(-P(0, 1), 0); break;
    case 'B': m_buf->moveCursor(P(0, 1), 0); break;
    case 'C': m_buf->moveCursor(0, P(0, 1)); break;
    case 'D': m_buf->moveCursor(0, -P(0, 1)); break;
    case 'E': m_buf->moveCursor(P(0, 1), 0); m_buf->carriageReturn(); break;
    case 'F': m_buf->moveCursor(-P(0, 1), 0); m_buf->carriageReturn(); break;
    case 'G': m_buf->setCursor(m_buf->cursorY() + 1, P(0, 1)); break;
    case 'd': m_buf->setCursor(P(0, 1), m_buf->cursorX() + 1); break;
    case 'H':
    case 'f': m_buf->setCursor(P(0, 1), P(1, 1)); break;
    case 'J': m_buf->eraseInDisplay(m_params.isEmpty() ? 0 : m_params.at(0)); break;
    case 'K': m_buf->eraseInLine(m_params.isEmpty() ? 0 : m_params.at(0)); break;
    case 'L': m_buf->insertLines(P(0, 1)); break;
    case 'M': m_buf->deleteLines(P(0, 1)); break;
    case 'P': m_buf->deleteChars(P(0, 1)); break;
    case '@': m_buf->insertChars(P(0, 1)); break;
    case 'X': m_buf->eraseChars(P(0, 1)); break;
    case 'S': m_buf->scrollUp(P(0, 1)); break;
    case 'T': m_buf->scrollDown(P(0, 1)); break;
    case 'Z': {
        int n = P(0, 1);
        while (n-- > 0 && m_buf->cursorX() > 0)
            m_buf->moveCursor(0, -1);
        break;
    }
    case 'r': {
        // DECSTBM：设置滚动区。vim / less 全靠它，缺了会导致整屏滚动错乱
        const int top = m_params.value(0, 0);
        const int bottom = m_params.value(1, 0);
        m_buf->setScrollRegion(top, bottom);
        break;
    }
    case 'm': applySgr(m_params); m_buf->setAttributes(m_fg, m_bg, m_flags); break;
    case 's': m_buf->saveCursor(); break;
    case 'u': m_buf->restoreCursor(); break;
    case 'h':
    case 'l': {
        const bool on = (final == 'h');
        if (m_privatePrefix == '?') {
            for (int v : m_params) {
                switch (v) {
                case 1: m_buf->setAppCursor(on); break;     // DECCKM
                case 7: m_buf->setAutoWrap(on); break;
                case 25: m_buf->setCursorVisible(on); break;
                case 1000:
                case 1002:
                case 1003:
                    m_buf->setMouseMode(on ? v : 0);
                    break;
                case 1005:
                case 1006:
                case 1015:
                    m_buf->setMouseEncoding(on ? v : 0);
                    break;
                case 47:
                case 1047:
                case 1049:
                    if (on)
                        m_buf->enterAltScreen();
                    else
                        m_buf->leaveAltScreen();
                    break;
                default: break;    // 2004 括号粘贴等忽略
                }
            }
        }
        break;
    }
    case 'n': {
        if (!m_params.isEmpty() && m_params.at(0) == 6) {
            const QByteArray r = QByteArray("\x1b[")
                                 + QByteArray::number(m_buf->cursorY() + 1) + ";"
                                 + QByteArray::number(m_buf->cursorX() + 1) + "R";
            m_buf->queueResponse(r);
        } else if (!m_params.isEmpty() && m_params.at(0) == 5) {
            m_buf->queueResponse(QByteArray("\x1b[0n"));
        }
        break;
    }
    case 'c': {
        if (m_params.isEmpty() || m_params.at(0) == 0)
            m_buf->queueResponse(QByteArray("\x1b[?1;2c"));
        break;
    }
    default: break;
    }
}
