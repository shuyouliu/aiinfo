#include "ui/TerminalView.h"

#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QFontMetricsF>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QTimer>
#include <QWheelEvent>

#include <algorithm>

#ifdef Q_OS_WIN
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#  include <imm.h>
#endif

namespace {

// 终端是逐字符输入的，输入法停在中文模式会把命令字母当拼音吃掉，还会弹候选框
// 挡住内容（敲 ls 弹出"临时/历史/类似"）。
//
// 单纯 ImmSetConversionStatus 对搜狗这类 TSF 输入法无效——它读完立刻被输入法自己
// 的状态机改回去。所以这里直接把窗口的输入法上下文摘掉（ImmAssociateContext），
// 让 IME 根本不参与这个窗口的按键，键盘字符原样进 keyPressEvent。
// 需要输中文时用菜单里的开关把上下文装回去。
HIMC g_savedHimc = nullptr;
bool g_imeDisabled = false;

HWND viewHwnd(QWidget *w)
{
    if (!w || !w->window())
        return nullptr;
    return reinterpret_cast<HWND>(w->window()->winId());
}

// 返回 true 表示该窗口当前的 IME 上下文已被摘掉
bool disableIme(QWidget *w)
{
#ifdef Q_OS_WIN
    HWND hwnd = viewHwnd(w);
    if (!hwnd)
        return false;
    if (!g_imeDisabled) {
        HIMC prev = ImmAssociateContext(hwnd, nullptr);
        if (prev)
            g_savedHimc = prev;
        g_imeDisabled = true;
    } else {
        // Qt 在窗口激活等时机可能把上下文装回去，这里每次都重新摘
        ImmAssociateContext(hwnd, nullptr);
    }
    return ImmGetContext(hwnd) == nullptr;
#else
    Q_UNUSED(w);
    return false;
#endif
}

bool enableIme(QWidget *w)
{
#ifdef Q_OS_WIN
    HWND hwnd = viewHwnd(w);
    if (!hwnd)
        return false;
    // g_savedHimc 为 NULL 时传 NULL 仍然是"禁用"，这是 ImmAssociateContext 的语义；
    // 真拿不到原上下文就退回默认上下文
    if (g_savedHimc)
        ImmAssociateContext(hwnd, g_savedHimc);
    else
        ImmAssociateContext(hwnd, ImmCreateContext());
    g_imeDisabled = false;
    return true;
#else
    Q_UNUSED(w);
    return false;
#endif
}

} // namespace

TerminalView::TerminalView(QWidget *parent)
    : QWidget(parent), m_parser(&m_buffer)
{
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    // 终端默认不参与输入法：命令都是 ASCII，让 IME 介入只会吃掉字母、弹候选框
    setAttribute(Qt::WA_InputMethodEnabled, false);
    setMouseTracking(false);
    setCursor(Qt::IBeamCursor);

    m_font.setFamilies({"Cascadia Mono", "Consolas", "Courier New", "Microsoft YaHei UI"});
    m_font.setStyleHint(QFont::Monospace);
    m_font.setFixedPitch(true);
    m_font.setPixelSize(m_fontPixelSize);

    for (int i = 0; i < 16; ++i)
        m_ansi[i] = QColor(TermColor::ansi16(i));

    recomputeMetrics();

    m_blink = new QTimer(this);
    m_blink->setInterval(530);
    connect(m_blink, &QTimer::timeout, this, [this]() {
        if (!m_connected || !m_buffer.cursorVisible())
            return;
        m_cursorOn = !m_cursorOn;
        update();
    });
    m_blink->start();
}

TerminalView::~TerminalView() = default;

QSize TerminalView::sizeHint() const
{
    return QSize(static_cast<int>(m_cellW * 100) + 2 * m_pad,
                 static_cast<int>(m_cellH * 30) + 2 * m_pad);
}

QSize TerminalView::minimumSizeHint() const
{
    return QSize(static_cast<int>(m_cellW * 20) + 2 * m_pad,
                 static_cast<int>(m_cellH * 8) + 2 * m_pad);
}

void TerminalView::recomputeMetrics()
{
    const QFontMetricsF fm(m_font);
    m_cellW = fm.horizontalAdvance(QStringLiteral("M"));
    if (m_cellW < 1)
        m_cellW = 8;
    m_cellH = std::max<qreal>(fm.height(), 8);
    m_ascent = fm.ascent();
}

void TerminalView::updateGridSize()
{
    const int cols = std::max(2, static_cast<int>((width() - 2 * m_pad) / m_cellW));
    const int rows = std::max(2, static_cast<int>((height() - 2 * m_pad) / m_cellH));
    if (cols == m_buffer.cols() && rows == m_buffer.rows())
        return;
    m_buffer.resize(cols, rows);
    emit sizeChanged(cols, rows);
}

void TerminalView::feed(const QByteArray &bytes)
{
    if (bytes.isEmpty())
        return;
    m_parser.feed(bytes);
    const QString reported = m_parser.takeOscCwd();
    if (!reported.isEmpty())
        m_cwd = reported;
    const QByteArray resp = m_buffer.takeResponse();
    if (!resp.isEmpty())
        emit dataToSend(resp);
    update();
}

QString TerminalView::dumpBuffer() const
{
    QString out;
    out += QStringLiteral("cols=%1 rows=%2 top=%3 total=%4 alt=%5 cy=%6 cx=%7\n")
               .arg(m_buffer.cols())
               .arg(m_buffer.rows())
               .arg(m_buffer.screenTop())
               .arg(m_buffer.totalLines())
               .arg(m_buffer.inAltScreen() ? 1 : 0)
               .arg(m_buffer.cursorY())
               .arg(m_buffer.cursorX());
    for (int r = 0; r < m_buffer.rows(); ++r) {
        const int absLine = m_buffer.screenTop() + r;
        out += QStringLiteral("%1|%2\n")
                   .arg(r, 2, 10, QLatin1Char('0'))
                   .arg(m_buffer.lineText(absLine));
    }
    return out;
}

void TerminalView::resetTerminal()
{
    m_buffer.reset(true);
    m_parser.reset();
    clearSelection();
    update();
}

void TerminalView::setConnected(bool on)
{
    m_connected = on;
    m_banner.clear();
    update();
}

void TerminalView::setBanner(const QString &text)
{
    m_banner = text;
    update();
}

void TerminalView::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    updateGridSize();
}

void TerminalView::drawRow(QPainter &p, int screenRow, int absLine)
{
    const int cols = m_buffer.cols();
    const qreal y = m_pad + screenRow * m_cellH;

    // 1) 背景
    int c = 0;
    while (c < cols) {
        const Cell &cell = m_buffer.at(absLine, c);
        quint32 bg = cell.bg;
        const bool reverse = (cell.flags & CellFlag::Reverse) != 0;
        // 反显 = 前景/背景互换：底色取主题前景色，文字取主题背景色。
        // 早期版本取纯黑当反显底色，vim 状态栏、less 选中行就成了一条黑杠。
        if (reverse)
            bg = (cell.fg == TermColor::kFgDefault) ? m_fg.rgba() : cell.fg;
        int start = c;
        while (c < cols) {
            const Cell &x = m_buffer.at(absLine, c);
            quint32 xbg = x.bg;
            if (x.flags & CellFlag::Reverse)
                xbg = (x.fg == TermColor::kFgDefault) ? m_fg.rgba() : x.fg;
            if (xbg != bg)
                break;
            c += std::max<int>(1, x.width);
        }
        if (bg != TermColor::kBgDefault) {
            const QRectF r(m_pad + start * m_cellW, y, (c - start) * m_cellW, m_cellH);
            p.fillRect(r, QColor(QRgb(bg | 0xFF000000u)));
        } else if (m_hasSelection) {
            // 选区背景在默认底色上也要能看见，统一在下面单独画
        }
    }

    // 2) 选区
    if (m_hasSelection) {
        int a = m_selAnchor.y() * 100000 + m_selAnchor.x();
        int b = m_selCursor.y() * 100000 + m_selCursor.x();
        if (a > b)
            std::swap(a, b);
        const int startLine = a / 100000;
        const int startCol = a % 100000;
        const int endLine = b / 100000;
        const int endCol = b % 100000;

        if (absLine >= startLine && absLine <= endLine) {
            const int from = (absLine == startLine) ? startCol : 0;
            const int to = (absLine == endLine) ? endCol : cols;
            if (to > from) {
                const QRectF r(m_pad + from * m_cellW, y, (to - from) * m_cellW, m_cellH);
                p.fillRect(r, m_selBg);
            }
        }
    }

    // 3) 文本：逐字符落在自己的网格上。
    // 之前把同色字符拼成一整段 drawText，落点依赖「字体 advance 刚好等于 m_cellW」。
    // 字体一旦回退或缩放取整有误差，空格很多的一行（ls 多列输出）就会逐步漂移，
    // 列与列对不齐，反显背景和文字也会错位。
    {
        quint32 penKey = 0;
        bool penSet = false;
        quint8 fontFlags = 0xFF;
        const qreal baseline = y + m_ascent;

        for (int col = 0; col < cols; ++col) {
            const Cell &cell = m_buffer.at(absLine, col);
            if (cell.width == 0)
                continue;                       // 宽字符的第二格
            if (cell.ch == 0 || cell.ch == U' ')
                continue;                       // 背景已铺过，不必画空格

            const bool reverse = (cell.flags & CellFlag::Reverse) != 0;
            // 反显时文字用主题背景色，才和上面铺的前景色底对得上
            QColor pen = m_fg;
            quint32 key = 0xFFFFFFFFu;
            if (reverse) {
                pen = m_bg;
                key = 0xFFFFFFFEu;
            } else if (cell.fg != TermColor::kFgDefault) {
                key = cell.fg;
                pen = QColor(QRgb(key | 0xFF000000u));
            }

            if (!penSet || key != penKey) {
                p.setPen(pen);
                penKey = key;
                penSet = true;
            }
            if (cell.flags != fontFlags) {
                QFont f = m_font;
                f.setBold((cell.flags & CellFlag::Bold) != 0);
                f.setUnderline((cell.flags & CellFlag::Underline) != 0);
                f.setItalic((cell.flags & CellFlag::Italic) != 0);
                p.setFont(f);
                fontFlags = cell.flags;
            }

            const qreal x = m_pad + col * m_cellW;
            p.drawText(QPointF(x, baseline), QString::fromUcs4(&cell.ch, 1));
        }
    }
}

void TerminalView::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), m_bg);

    const int rows = m_buffer.rows();
    const int cols = m_buffer.cols();
    const int top = m_buffer.screenTop() - m_buffer.scrollOffset();

    for (int r = 0; r < rows; ++r) {
        const int absLine = top + r;
        if (absLine < 0)
            continue;
        drawRow(p, r, absLine);
    }

    // 光标
    if (m_connected && m_buffer.cursorVisible() && m_cursorOn && hasFocus()
        && m_buffer.scrollOffset() == 0) {
        const int cx = m_buffer.cursorX();
        const int cy = m_buffer.cursorY();
        if (cx >= 0 && cx <= cols && cy >= 0 && cy < rows) {
            const QRectF r(m_pad + cx * m_cellW, m_pad + cy * m_cellH, m_cellW, m_cellH);
            p.fillRect(r, m_cursor);
            // 光标下的字符用底色重绘，避免看不清
            const Cell &cell = m_buffer.screenAt(cy, std::min(cx, cols - 1));
            if (cell.ch != 0 && cell.ch != U' ') {
                p.setPen(m_bg);
                p.setFont(m_font);
                p.drawText(QPointF(r.left(), r.top() + m_ascent),
                           QString::fromUcs4(&cell.ch, 1));
            }
        }
    }

    // 未连接提示
    if (!m_connected && !m_banner.isEmpty()) {
        p.setPen(QColor(0x8a, 0x91, 0x9e));
        p.setFont(m_font);
        p.drawText(rect().adjusted(m_pad, m_pad, -m_pad, -m_pad),
                   Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, m_banner);
    }

    // 滚动指示
    if (m_buffer.scrollOffset() > 0) {
        const QString ind = QStringLiteral("↑ 已回滚 %1 行（滚轮或 Shift+PgDn 回到底部）")
                                .arg(m_buffer.scrollOffset());
        p.setPen(QColor(0xe0, 0xc0, 0x60));
        p.setFont(m_font);
        p.drawText(QRectF(m_pad, height() - m_cellH - 2, width() - 2 * m_pad, m_cellH),
                   Qt::AlignRight | Qt::AlignVCenter, ind);
    }
}

QPoint TerminalView::cellAt(const QPoint &pos) const
{
    const int col = std::clamp(static_cast<int>((pos.x() - m_pad) / m_cellW), 0, m_buffer.cols());
    const int row = std::clamp(static_cast<int>((pos.y() - m_pad) / m_cellH), 0, m_buffer.rows() - 1);
    const int absLine = m_buffer.screenTop() - m_buffer.scrollOffset() + row;
    return QPoint(col, absLine);
}

void TerminalView::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton) {
        m_selecting = true;
        const QPoint c = cellAt(e->pos());
        m_selAnchor = c;
        m_selCursor = c;
        m_hasSelection = false;
        update();
    }
    setFocus(Qt::MouseFocusReason);
}

void TerminalView::mouseMoveEvent(QMouseEvent *e)
{
    if (!m_selecting)
        return;
    const QPoint c = cellAt(e->pos());
    if (c != m_selCursor) {
        m_selCursor = c;
        m_hasSelection = (m_selAnchor != m_selCursor);
        update();
    }
}

void TerminalView::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton) {
        m_selecting = false;
        if (m_hasSelection) {
            const QString t = selectedText();
            if (!t.isEmpty())
                QApplication::clipboard()->setText(t, QClipboard::Selection);
        }
    }
}

void TerminalView::mouseDoubleClickEvent(QMouseEvent *e)
{
    const QPoint c = cellAt(e->pos());
    const QString line = m_buffer.lineText(c.y());
    if (line.isEmpty())
        return;
    // 选中整行
    m_selAnchor = QPoint(0, c.y());
    m_selCursor = QPoint(m_buffer.cols(), c.y());
    m_hasSelection = true;
    update();
    Q_UNUSED(e);
}

void TerminalView::clearSelection()
{
    m_hasSelection = false;
    m_selecting = false;
    update();
}

QString TerminalView::selectedText() const
{
    if (!m_hasSelection)
        return {};
    QPoint a = m_selAnchor;
    QPoint b = m_selCursor;
    if (a.y() > b.y() || (a.y() == b.y() && a.x() > b.x()))
        std::swap(a, b);

    QString out;
    for (int line = a.y(); line <= b.y(); ++line) {
        const int from = (line == a.y()) ? a.x() : 0;
        const int to = (line == b.y()) ? b.x() : m_buffer.cols();
        QString text;
        for (int c = from; c < to; ++c) {
            const Cell &cell = m_buffer.at(line, c);
            if (cell.width == 0)
                continue;
            if (cell.ch == 0 || cell.ch == U' ')
                text.append(QChar(' '));
            else
                text.append(QString::fromUcs4(&cell.ch, 1));
        }
        while (text.endsWith(' ') && line != b.y())
            text.chop(1);
        out.append(text);
        if (line != b.y())
            out.append('\n');
    }
    return out;
}

void TerminalView::selectAll()
{
    m_selAnchor = QPoint(0, std::max(0, m_buffer.screenTop() - m_buffer.scrollOffset()));
    m_selCursor = QPoint(m_buffer.cols(), m_buffer.screenTop() - m_buffer.scrollOffset() + m_buffer.rows() - 1);
    m_hasSelection = true;
    update();
}

void TerminalView::copySelection()
{
    const QString t = m_hasSelection ? selectedText() : QString();
    if (!t.isEmpty())
        QApplication::clipboard()->setText(t);
}

void TerminalView::pasteFromClipboard()
{
    const QString t = QApplication::clipboard()->text();
    if (t.isEmpty())
        return;
    QByteArray data = t.toUtf8();
    data.replace("\r\n", "\r");
    data.replace('\n', '\r');
    sendKey(data);
}

void TerminalView::zoomIn()
{
    m_fontPixelSize = std::min(40, m_fontPixelSize + 1);
    m_font.setPixelSize(m_fontPixelSize);
    recomputeMetrics();
    updateGridSize();
    update();
}

void TerminalView::zoomOut()
{
    m_fontPixelSize = std::max(8, m_fontPixelSize - 1);
    m_font.setPixelSize(m_fontPixelSize);
    recomputeMetrics();
    updateGridSize();
    update();
}

void TerminalView::zoomReset()
{
    m_fontPixelSize = 14;
    m_font.setPixelSize(m_fontPixelSize);
    recomputeMetrics();
    updateGridSize();
    update();
}

void TerminalView::scrollToBottom()
{
    m_buffer.scrollToBottom();
    update();
}

void TerminalView::wheelEvent(QWheelEvent *e)
{
    const int delta = e->angleDelta().y();
    if (delta == 0) {
        e->ignore();
        return;
    }

    // 1) 应用明说要鼠标事件（vim 的 :set mouse=a、less 等开了 DECSET 1000/1002/1003）
    //    就按它要求的编码把滚轮当成按键 64（上）/ 65（下）上报过去。
    if (m_buffer.mouseMode() != 0) {
        const QPointF pos = e->position();
        const int col = std::clamp(int((pos.x() - m_pad) / m_cellW), 0, m_buffer.cols() - 1) + 1;
        const int row = std::clamp(int(pos.y() / m_cellH), 0, m_buffer.rows() - 1) + 1;
        const int btn = delta > 0 ? 64 : 65;
        // 滚轮是"按下"事件，不带修饰键，末尾固定 M
        QByteArray seq;
        if (m_buffer.mouseEncoding() == 1006) {
            seq = QByteArray("\x1b[<") + QByteArray::number(btn) + ";" + QByteArray::number(col)
                  + ";" + QByteArray::number(row) + "M";
        } else if (m_buffer.mouseEncoding() == 1015) {
            seq = QByteArray("\x1b[") + QByteArray::number(32 + btn) + ";"
                  + QByteArray::number(col) + ";" + QByteArray::number(row) + "M";
        } else {
            seq = QByteArray("\x1b[M");
            seq.append(static_cast<char>(32 + btn));
            seq.append(static_cast<char>(32 + col));
            seq.append(static_cast<char>(32 + row));
        }
        m_buffer.scrollToBottom();
        emit dataToSend(seq);
        update();
        e->accept();
        return;
    }

    // 2) 备用屏里没开鼠标上报（vim 默认、less），滚轮按上下方向键处理，
    //    否则本地滚回在备用屏是空的，滚轮会完全没反应。
    if (m_buffer.inAltScreen()) {
        const int steps = std::clamp(std::abs(delta) / 120, 1, 3);
        const QByteArray k = (delta > 0)
                                 ? (m_buffer.appCursor() ? QByteArray("\x1bOA") : QByteArray("\x1b[A"))
                                 : (m_buffer.appCursor() ? QByteArray("\x1bOB") : QByteArray("\x1b[B"));
        for (int i = 0; i < steps; ++i)
            emit dataToSend(k);
        update();
        e->accept();
        return;
    }

    // 3) 普通主屏：翻本地滚回缓冲
    const int lines = delta > 0 ? 3 : -3;
    m_buffer.scrollViewBy(lines);
    update();
    e->accept();
}

void TerminalView::sendKey(const QByteArray &bytes)
{
    if (bytes.isEmpty())
        return;
    trackInput(bytes);
    m_buffer.scrollToBottom();
    emit dataToSend(bytes);
}

// 逐字节跟踪当前输入行，只为了在按回车时判断是不是一条 cd 命令。
// 方向键 / 历史回调会让跟踪失真，遇到 ESC 就放弃这一行。
void TerminalView::trackInput(const QByteArray &bytes)
{
    for (char ch : bytes) {
        const unsigned char u = static_cast<unsigned char>(ch);
        if (u == '\r' || u == '\n') {
            applyCdLine(m_lineBuf);
            m_lineBuf.clear();
        } else if (u == 0x7f || u == 0x08) {
            m_lineBuf.chop(1);
        } else if (u == 0x03 || u == 0x15) {   // Ctrl+C / Ctrl+U
            m_lineBuf.clear();
        } else if (u == 0x17) {                // Ctrl+W 删掉最后一个词
            while (m_lineBuf.endsWith(' '))
                m_lineBuf.chop(1);
            while (!m_lineBuf.isEmpty() && !m_lineBuf.endsWith(' '))
                m_lineBuf.chop(1);
        } else if (u == 0x1b) {
            m_lineBuf.clear();
        } else if (u >= 0x20) {
            m_lineBuf.append(ch);
        }
    }
}

namespace {

// 把 base + rel 规范化成绝对路径，吃掉 "." 和 ".."
QString normalizePath(const QString &base, const QString &rel)
{
    const QString joined = rel.startsWith(QLatin1Char('/')) ? rel : (base + QLatin1Char('/') + rel);
    const QStringList parts = joined.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    QStringList out;
    for (const QString &seg : parts) {
        if (seg == QLatin1String("."))
            continue;
        if (seg == QLatin1String("..")) {
            if (!out.isEmpty())
                out.removeLast();
            continue;
        }
        out.append(seg);
    }
    return QLatin1Char('/') + out.join(QLatin1Char('/'));
}

} // namespace

void TerminalView::applyCdLine(const QByteArray &raw)
{
    const QString line = QString::fromUtf8(raw).trimmed();
    if (line != QLatin1String("cd") && !line.startsWith(QLatin1String("cd ")))
        return;

    QString arg = line.mid(2).trimmed();
    if (arg.size() >= 2) {
        const QChar q = arg.front();
        if ((q == QLatin1Char('"') || q == QLatin1Char('\'')) && arg.back() == q)
            arg = arg.mid(1, arg.size() - 2).trimmed();
    }
    // 带变量、通配、复合命令的都推不出确定结果，宁可不更新
    if (arg.contains(QLatin1Char('$')) || arg.contains(QLatin1Char('`'))
        || arg.contains(QLatin1Char('|')) || arg.contains(QLatin1Char(';'))
        || arg.contains(QLatin1Char('&')) || arg.contains(QLatin1Char('*'))) {
        return;
    }
    if (arg.isEmpty() || arg == QLatin1String("~") || arg == QLatin1String("-")) {
        m_cwd.clear();
        return;
    }
    if (arg.startsWith(QLatin1String("~"))) {
        m_cwd.clear();     // 不知道远端 home，放弃
        return;
    }
    if (!arg.startsWith(QLatin1Char('/')) && m_cwd.isEmpty())
        return;            // 不知道基准目录，相对路径推不出来
    m_cwd = normalizePath(m_cwd, arg);
}

// 方向键 / Home / End 的序列随 DECCKM（?1）变化：
//   ？关：ESC [ A    ？开：ESC O A
// vim / less / man 启动时都会发 CSI ? 1 h 打开它，并且 termcap 里登记的是 ESC O A。
// 格式发错时它们会把整串当未知序列丢掉——现象就是按方向键完全没反应。
QByteArray TerminalView::arrowKey(char letter, Qt::KeyboardModifiers mod) const
{
    QByteArray seq = m_buffer.appCursor() ? QByteArray("\x1bO") : QByteArray("\x1b[");
    seq.append(letter);
    if (mod.testFlag(Qt::AltModifier))
        seq.prepend('\x1b');
    return seq;
}

void TerminalView::keyPressEvent(QKeyEvent *e)
{
    const int key = e->key();
    const Qt::KeyboardModifiers mod = e->modifiers();

    // 复制 / 粘贴 / 清屏 / 缩放
    if (mod.testFlag(Qt::ControlModifier) && mod.testFlag(Qt::ShiftModifier)) {
        if (key == Qt::Key_C) { copySelection(); return; }
        if (key == Qt::Key_V) { pasteFromClipboard(); return; }
    }
    if (mod.testFlag(Qt::ControlModifier)) {
        // Ctrl+C：有选区就复制，没选区发 SIGINT（0x03），跟 Xshell 一致
        if (key == Qt::Key_C && m_hasSelection) { copySelection(); return; }
        // Ctrl+V：直接粘贴。终端里没有别的用途比粘贴更常用
        if (key == Qt::Key_V) { pasteFromClipboard(); return; }
        if (key == Qt::Key_Plus || key == Qt::Key_Equal) { zoomIn(); return; }
        if (key == Qt::Key_Minus) { zoomOut(); return; }
        if (key == Qt::Key_0) { zoomReset(); return; }
    }
    if (mod.testFlag(Qt::ShiftModifier)) {
        if (key == Qt::Key_PageUp) { m_buffer.scrollViewBy(-m_buffer.rows() / 2); update(); return; }
        if (key == Qt::Key_PageDown) { m_buffer.scrollViewBy(m_buffer.rows() / 2); update(); return; }
        if (key == Qt::Key_Home) { m_buffer.scrollToTop(); update(); return; }
        if (key == Qt::Key_End) { m_buffer.scrollToBottom(); update(); return; }
    }

    switch (key) {
    case Qt::Key_Return:
    case Qt::Key_Enter: sendKey("\r"); return;
    case Qt::Key_Backspace: sendKey("\x7f"); return;
    case Qt::Key_Tab: sendKey("\t"); return;
    case Qt::Key_Escape: sendKey("\x1b"); return;
    case Qt::Key_Up: sendKey(arrowKey('A', mod)); return;
    case Qt::Key_Down: sendKey(arrowKey('B', mod)); return;
    case Qt::Key_Right: sendKey(arrowKey('C', mod)); return;
    case Qt::Key_Left: sendKey(arrowKey('D', mod)); return;
    case Qt::Key_Home: sendKey(arrowKey('H', mod)); return;
    case Qt::Key_End: sendKey(arrowKey('F', mod)); return;
    case Qt::Key_Insert: sendKey("\x1b[2~"); return;
    case Qt::Key_Delete: sendKey("\x1b[3~"); return;
    case Qt::Key_PageUp: sendKey("\x1b[5~"); return;
    case Qt::Key_PageDown: sendKey("\x1b[6~"); return;
    case Qt::Key_F1: sendKey("\x1bOP"); return;
    case Qt::Key_F2: sendKey("\x1bOQ"); return;
    case Qt::Key_F3: sendKey("\x1bOR"); return;
    case Qt::Key_F4: sendKey("\x1bOS"); return;
    case Qt::Key_F5: sendKey("\x1b[15~"); return;
    case Qt::Key_F6: sendKey("\x1b[17~"); return;
    case Qt::Key_F7: sendKey("\x1b[18~"); return;
    case Qt::Key_F8: sendKey("\x1b[19~"); return;
    case Qt::Key_F9: sendKey("\x1b[20~"); return;
    case Qt::Key_F10: sendKey("\x1b[21~"); return;
    case Qt::Key_F11: sendKey("\x1b[23~"); return;
    case Qt::Key_F12: sendKey("\x1b[24~"); return;
    default: break;
    }

    // Ctrl+字母 → 控制字符
    if (mod.testFlag(Qt::ControlModifier)) {
        if (key >= Qt::Key_A && key <= Qt::Key_Z) {
            const char c = static_cast<char>(key - Qt::Key_A + 1);
            sendKey(QByteArray(1, c));
            return;
        }
        if (key == Qt::Key_BracketLeft) { sendKey(QByteArray(1, 0x1b)); return; }
        if (key == Qt::Key_Backslash) { sendKey(QByteArray(1, 0x1c)); return; }
        if (key == Qt::Key_Space) { sendKey(QByteArray(1, 0x00)); return; }
    }

    const QString text = e->text();
    if (!text.isEmpty()) {
        sendKey(text.toUtf8());
        return;
    }

    QWidget::keyPressEvent(e);
}

void TerminalView::inputMethodEvent(QInputMethodEvent *e)
{
    if (!e->commitString().isEmpty()) {
        sendKey(e->commitString().toUtf8());
        e->accept();
        return;
    }
    e->ignore();
}

QVariant TerminalView::inputMethodQuery(Qt::InputMethodQuery q) const
{
    if (q == Qt::ImCursorRectangle) {
        return QRectF(m_pad + m_buffer.cursorX() * m_cellW,
                      m_pad + m_buffer.cursorY() * m_cellH, m_cellW, m_cellH);
    }
    return QWidget::inputMethodQuery(q);
}

bool TerminalView::applyAsciiIme()
{
    if (m_imeEnabled)
        return false;
    return disableIme(this);
}

void TerminalView::setImeEnabled(bool on)
{
    m_imeEnabled = on;
    setAttribute(Qt::WA_InputMethodEnabled, on);
    if (on)
        enableIme(this);
    else
        disableIme(this);
}

void TerminalView::focusInEvent(QFocusEvent *e)
{
    QWidget::focusInEvent(e);
    m_cursorOn = true;
    update();
    if (!m_imeEnabled) {
        applyAsciiIme();
        // 延后一拍再来一次：此刻窗口刚激活，Qt 可能刚把 IME 上下文挂回去
        QTimer::singleShot(0, this, [this]() {
            if (!m_imeEnabled)
                applyAsciiIme();
        });
    }
}

void TerminalView::focusOutEvent(QFocusEvent *e)
{
    QWidget::focusOutEvent(e);
    update();
}

bool TerminalView::event(QEvent *e)
{
    // 从别的程序切回窗口时焦点没变，focusInEvent 不会再触发，
    // 用户之前切到的中文输入法会一直挂着，这里补一次
    if (e->type() == QEvent::WindowActivate && hasFocus() && !m_imeEnabled) {
        applyAsciiIme();
        QTimer::singleShot(0, this, [this]() {
            if (!m_imeEnabled)
                applyAsciiIme();
        });
    }
    return QWidget::event(e);
}

bool TerminalView::nativeEvent(const QByteArray &eventType, void *message, qintptr *result)
{
#ifdef Q_OS_WIN
    // 兜底：即使输入法上下文被别处装回来，也不让它在这个窗口起组字 / 弹候选框
    if (eventType == "windows_generic_MSG" || eventType == "windows_dispatcher_MSG") {
        MSG *msg = static_cast<MSG *>(message);
        if (msg && !m_imeEnabled) {
            switch (msg->message) {
            case WM_IME_STARTCOMPOSITION:
            case WM_IME_COMPOSITION:
            case WM_IME_ENDCOMPOSITION:
                if (result)
                    *result = 0;
                return true;
            default:
                break;
            }
        }
    }
#else
    Q_UNUSED(eventType);
    Q_UNUSED(message);
    Q_UNUSED(result);
#endif
    return QWidget::nativeEvent(eventType, message, result);
}

void TerminalView::contextMenuEvent(QContextMenuEvent *e)
{
    QMenu menu(this);
    QAction *copyAct = menu.addAction(QStringLiteral("复制"));
    copyAct->setEnabled(m_hasSelection);
    QAction *pasteAct = menu.addAction(QStringLiteral("粘贴"));
    menu.addSeparator();
    QAction *allAct = menu.addAction(QStringLiteral("全选"));
    menu.addSeparator();
    QAction *zin = menu.addAction(QStringLiteral("放大字号"));
    QAction *zout = menu.addAction(QStringLiteral("缩小字号"));
    QAction *zreset = menu.addAction(QStringLiteral("重置字号"));
    menu.addSeparator();
    QAction *bottom = menu.addAction(QStringLiteral("回到最底"));

    QAction *picked = menu.exec(e->globalPos());
    if (picked == copyAct) copySelection();
    else if (picked == pasteAct) pasteFromClipboard();
    else if (picked == allAct) selectAll();
    else if (picked == zin) zoomIn();
    else if (picked == zout) zoomOut();
    else if (picked == zreset) zoomReset();
    else if (picked == bottom) scrollToBottom();
}
