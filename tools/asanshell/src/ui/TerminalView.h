#pragma once

#include "ui/AnsiParser.h"

#include <QColor>
#include <QFont>
#include <QPointer>
#include <QVector>
#include <QWidget>

class QTimer;

// 自绘字符网格终端视图。不依赖任何文本控件，逐格渲染 + 自己做 ANSI 解析。
class TerminalView : public QWidget
{
    Q_OBJECT

public:
    explicit TerminalView(QWidget *parent = nullptr);
    ~TerminalView() override;

    void feed(const QByteArray &bytes);

    // 当前网格尺寸：连接时要用它设置 PTY，否则服务器按默认 100x30 排版
    int terminalCols() const { return m_buffer.cols(); }
    int terminalRows() const { return m_buffer.rows(); }

    // 调试：把当前缓冲区按行导出（含行号），用于核对解析结果
    QString dumpBuffer() const;
    void resetTerminal();
    void setConnected(bool on);
    bool isConnected() const { return m_connected; }

    void setBanner(const QString &text);

    // 终端当前所在的远端目录（来自 OSC 7 或对 cd 命令的跟踪），空串表示未知
    QString currentDir() const { return m_cwd; }

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

    // 把本视图所在窗口的输入法摘掉（终端默认不吃 IME），返回摘掉后读回的状态
    bool applyAsciiIme();
    // 允许 / 禁止终端参与输入法
    void setImeEnabled(bool on);
    bool imeEnabled() const { return m_imeEnabled; }

public slots:
    void copySelection();
    void pasteFromClipboard();
    void selectAll();
    void zoomIn();
    void zoomOut();
    void zoomReset();
    void scrollToBottom();

signals:
    void dataToSend(const QByteArray &data);
    void sizeChanged(int cols, int rows);
    void titleChanged(const QString &title);
    void bell();

protected:
    void paintEvent(QPaintEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void focusInEvent(QFocusEvent *e) override;
    void focusOutEvent(QFocusEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;
    void inputMethodEvent(QInputMethodEvent *e) override;
    QVariant inputMethodQuery(Qt::InputMethodQuery q) const override;
    bool event(QEvent *e) override;
    bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override;

private:
    void recomputeMetrics();
    void updateGridSize();
    void drawRow(QPainter &p, int screenRow, int absLine);
    QPoint cellAt(const QPoint &pos) const;
    QString selectedText() const;
    void clearSelection();
    void sendKey(const QByteArray &bytes);
    QByteArray arrowKey(char letter, Qt::KeyboardModifiers mod) const;
    void trackInput(const QByteArray &bytes);
    void applyCdLine(const QByteArray &line);

    TerminalBuffer m_buffer;
    AnsiParser m_parser;

    QFont m_font;
    int m_fontPixelSize = 14;
    qreal m_cellW = 8;
    qreal m_cellH = 16;
    qreal m_ascent = 12;
    int m_pad = 4;

    bool m_connected = false;
    bool m_cursorOn = true;
    bool m_imeEnabled = false;
    QString m_cwd;          // 远端当前目录
    QByteArray m_lineBuf;   // 当前输入行，用于识别 cd
    QString m_banner;

    QTimer *m_blink = nullptr;

    // 选区
    bool m_selecting = false;
    bool m_hasSelection = false;
    QPoint m_selAnchor;      // (absLine, col)
    QPoint m_selCursor;

    // 主题
    QColor m_bg{0x1b, 0x1d, 0x23};
    QColor m_fg{0xd6, 0xd9, 0xe0};
    QColor m_cursor{0x8f, 0xd6, 0xff};
    QColor m_selBg{0x2f, 0x4a, 0x6d};
    QColor m_ansi[16];
};
