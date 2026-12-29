#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>

#include <cstdint>

// 一个字符格。颜色用 0xAARRGGBB 表示，默认色用哨兵值。
struct Cell
{
    char32_t ch = U' ';
    quint32 fg = 0;
    quint32 bg = 0;
    quint8 flags = 0;    // bit0 粗体 bit1 下划线 bit2 反显 bit3 暗淡 bit4 斜体
    quint8 width = 1;    // 1=半角 2=全角（宽字符占两格，第二格 ch=0）
};

namespace TermColor {
constexpr quint32 kFgDefault = 0xFF000000u;
constexpr quint32 kBgDefault = 0xFF000001u;
quint32 ansi256(int index);
quint32 ansi16(int index);
} // namespace TermColor

namespace CellFlag {
constexpr quint8 Bold = 0x01;
constexpr quint8 Underline = 0x02;
constexpr quint8 Reverse = 0x04;
constexpr quint8 Dim = 0x08;
constexpr quint8 Italic = 0x10;
} // namespace CellFlag

// 终端字符网格 + 滚动缓冲。所有坐标以“可见屏”为基准，内部自行处理历史行。
class TerminalBuffer
{
public:
    TerminalBuffer(int cols = 100, int rows = 30, int scrollback = 5000);

    void resize(int cols, int rows);
    void reset(bool clearScrollback = true);

    int cols() const { return m_cols; }
    int rows() const { return m_rows; }
    int scrollbackLines() const { return m_scrollback; }
    int totalLines() const { return m_lines.size(); }
    int screenTop() const { return m_top; }

    bool cursorVisible() const { return m_cursorVisible; }
    int cursorX() const { return m_cx; }
    int cursorY() const { return m_cy; }        // 相对可见屏
    int cursorAbsLine() const { return m_top + m_cy; }

    // 读写格子
    const Cell &at(int absLine, int col) const;
    Cell &atMutable(int absLine, int col);
    const Cell &screenAt(int row, int col) const;

    // 供解析器调用
    void putChar(char32_t ch, int width);
    void lineFeed();
    void carriageReturn();
    void backspace();
    void tab(int n = 1);
    void eraseInLine(int mode);
    void eraseInDisplay(int mode);
    void eraseChars(int n);
    void insertChars(int n);
    void deleteChars(int n);
    void insertLines(int n);
    void deleteLines(int n);
    void scrollUp(int n);
    void scrollDown(int n);
    void setCursor(int row, int col);           // 1 基
    void moveCursor(int dRow, int dCol);
    void setScrollRegion(int top, int bottom);  // 1 基，0/0 表示复位全屏
    int scrollTop() const { return m_scrollTop; }
    int scrollBottom() const { return m_scrollBottom; }
    void saveCursor();
    void restoreCursor();
    void setAutoWrap(bool on) { m_autoWrap = on; }
    void setCursorVisible(bool v) { m_cursorVisible = v; }
    void setTabStopEvery(int n) { m_tabStop = n > 0 ? n : 8; }

    // 备用屏（vim / less 使用）
    void enterAltScreen();
    void leaveAltScreen();
    bool inAltScreen() const { return m_inAlt; }

    // 应用请求的鼠标上报（DECSET 私有模式）
    // 0 = 关；1000 = 按下/抬起；1002 = 按下并拖动；1003 = 任意移动
    void setMouseMode(int mode) { m_mouseMode = mode; }
    int mouseMode() const { return m_mouseMode; }
    void setMouseEncoding(int enc) { m_mouseEnc = enc; }   // 0=utf8/默认，1006=SGR，1015=urxvt
    int mouseEncoding() const { return m_mouseEnc; }

    // 应用光标键模式（DECCKM，?1）：方向键发 ESC O A 而不是 ESC [ A
    void setAppCursor(bool on) { m_appCursor = on; }
    bool appCursor() const { return m_appCursor; }

    // 当前绘图属性（由解析器设置，putChar 使用）
    void setAttributes(quint32 fg, quint32 bg, quint8 flags);

    // 滚动视图（用户滚轮），返回是否发生了变化
    void scrollViewBy(int lines);
    void scrollToBottom();
    void scrollToTop();
    void setScrollOffset(int linesFromBottom);
    int scrollOffset() const { return m_viewOffset; }

    // 选区辅助
    QString lineText(int absLine) const;

    // 视口内容变化计数，渲染用
    quint64 revision() const { return m_revision; }
    void bumpRevision() { ++m_revision; }

    QByteArray takeResponse();          // 解析器产生的回写数据（如光标位置查询答复）
    void queueResponse(const QByteArray &b);

private:
    struct CursorState { int x = 0, y = 0; quint32 fg = 0; quint32 bg = 0; quint8 flags = 0; };

    void ensureLine(int absLine);
    void trimScrollback();
    void clampCursor();
    void pushLine();
    void clearLine(int absLine);
    Cell blankCell() const;             // 擦除用：带当前背景色的空格
    QVector<Cell> blankLineCache() const;
    void scrollRegionUp(int n);
    void scrollRegionDown(int n);

    int m_cols;
    int m_rows;
    int m_scrollback;
    int m_scrollTop = 0;                // 滚动区上边界（0 基，含）
    int m_scrollBottom = 0;             // 滚动区下边界（0 基，含）
    QVector<QVector<Cell>> m_lines;
    QVector<QVector<Cell>> m_mainLines;      // 进入备用屏时保存主屏
    int m_mainTop = 0;
    int m_top = 0;
    int m_cx = 0;
    int m_cy = 0;
    int m_tabStop = 8;
    bool m_autoWrap = true;
    bool m_cursorVisible = true;
    bool m_inAlt = false;
    int m_mouseMode = 0;
    int m_mouseEnc = 0;
    bool m_appCursor = false;
    int m_viewOffset = 0;
    quint64 m_revision = 0;
    CursorState m_saved;
    QByteArray m_response;

    // 当前绘图属性
    quint32 m_curFg = TermColor::kFgDefault;
    quint32 m_curBg = TermColor::kBgDefault;
    quint8 m_curFlags = 0;
};

// VT100 / ANSI 转义序列解析器。把字节流翻译成 TerminalBuffer 上的操作。
class AnsiParser
{
public:
    explicit AnsiParser(TerminalBuffer *buffer);

    void feed(const QByteArray &bytes);
    void reset();

    // 当前绘图属性
    quint32 fg() const { return m_fg; }
    quint32 bg() const { return m_bg; }
    quint8 flags() const { return m_flags; }

    // 取走 OSC 7 报告的工作目录（取到后清空；空串表示这次没有新报告）
    QString takeOscCwd();

private:
    enum class State { Ground, Escape, Csi, Osc, Charset, DcsIgnore };

    void handleChar(char32_t ch);
    void handleControl(char ch);
    void executeCsi(char final);
    void applySgr(const QVector<int> &params);
    void utf8Byte(unsigned char b);
    void handleOsc(const QByteArray &payload);

    TerminalBuffer *m_buf;
    State m_state = State::Ground;
    QByteArray m_oscBuf;
    QString m_oscCwd;
    QVector<int> m_params;
    QByteArray m_paramStr;
    char m_privatePrefix = 0;
    char m_intermediate = 0;

    quint32 m_fg = TermColor::kFgDefault;
    quint32 m_bg = TermColor::kBgDefault;
    quint8 m_flags = 0;

    // UTF-8 增量解码
    char32_t m_cp = 0;
    int m_need = 0;
    int m_seen = 0;

    bool m_lastWasWide = false;
};
