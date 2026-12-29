#include "core/SftpClient.h"
#include "core/SshCheck.h"
#include "core/SshSession.h"
#include "core/Store.h"
#include "ui/MainWindow.h"
#include "ui/TerminalView.h"

#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QKeyEvent>
#include <QLibraryInfo>
#include <QLocale>
#include <QPalette>
#include <QStandardPaths>
#include <QTextStream>
#include <QThread>
#include <QTimer>
#include <QTranslator>

#include <libssh/libssh.h>
#include <libssh/sftp.h>

#ifdef Q_OS_WIN
#  include <windows.h>
#endif

namespace {

void installLogHandler()
{
    const QString dir = Store::instance().dataDir();
    const QString path = dir + "/asanshell.log";

    static QFile *logFile = new QFile(path);
    if (logFile->open(QIODevice::Append | QIODevice::Text)) {
        qInstallMessageHandler([](QtMsgType type, const QMessageLogContext &, const QString &msg) {
            const QString line = QStringLiteral("%1 [%2] %3\n")
                                     .arg(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"))
                                     .arg(static_cast<int>(type))
                                     .arg(msg);
            logFile->write(line.toUtf8());
            logFile->flush();
        });
    }
}

void applyDarkTheme(QApplication &app)
{
    app.setStyle(QStringLiteral("Fusion"));

    QPalette p;
    p.setColor(QPalette::Window, QColor(0x1e, 0x20, 0x26));
    p.setColor(QPalette::WindowText, QColor(0xd6, 0xd9, 0xe0));
    p.setColor(QPalette::Base, QColor(0x25, 0x28, 0x2f));
    p.setColor(QPalette::AlternateBase, QColor(0x2b, 0x2e, 0x36));
    p.setColor(QPalette::ToolTipBase, QColor(0x2b, 0x2e, 0x36));
    p.setColor(QPalette::ToolTipText, QColor(0xd6, 0xd9, 0xe0));
    p.setColor(QPalette::Text, QColor(0xd6, 0xd9, 0xe0));
    p.setColor(QPalette::Button, QColor(0x2b, 0x2e, 0x36));
    p.setColor(QPalette::ButtonText, QColor(0xd6, 0xd9, 0xe0));
    p.setColor(QPalette::BrightText, QColor(0xff, 0x55, 0x55));
    p.setColor(QPalette::Highlight, QColor(0x33, 0x5c, 0x8f));
    p.setColor(QPalette::HighlightedText, QColor(0xff, 0xff, 0xff));
    p.setColor(QPalette::Link, QColor(0x6c, 0xb6, 0xff));
    p.setColor(QPalette::Disabled, QPalette::Text, QColor(0x77, 0x7c, 0x88));
    p.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(0x77, 0x7c, 0x88));
    app.setPalette(p);

    app.setStyleSheet(QStringLiteral(R"(
QToolBar { background:#23262d; border:0; padding:3px; spacing:4px; }
QToolButton { padding:4px 8px; border-radius:4px; }
QToolButton:hover { background:#333844; }
QTabWidget::pane { border:1px solid #2b2e36; }
QTabBar::tab { background:#23262d; padding:6px 14px; border:1px solid #2b2e36; border-bottom:0; }
QTabBar::tab:selected { background:#2f333d; }
QTreeWidget { background:#22252c; border:0; }
QHeaderView::section { background:#2b2e36; border:0; padding:4px; }
QTableWidget { background:#22252c; gridline-color:#2f333d; border:1px solid #2b2e36; }
QLineEdit, QSpinBox, QComboBox { background:#25282f; border:1px solid #3a3f4b; border-radius:3px; padding:3px 6px; }
QPushButton { background:#2f333d; border:1px solid #3a3f4b; border-radius:4px; padding:5px 12px; }
QPushButton:hover { background:#3a3f4b; }
QProgressBar { border:1px solid #3a3f4b; border-radius:3px; text-align:center; }
QProgressBar::chunk { background:#3f6fa8; }
)"));
}

} // namespace

int main(int argc, char *argv[])
{
#ifdef Q_OS_WIN
    // 让定时器分辨率到 1ms，终端 IO 轮询才能稳定在个位毫秒
    timeBeginPeriod(1);
#endif

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("asanShell"));
    app.setOrganizationName(QStringLiteral("asanShell"));
    app.setApplicationDisplayName(QStringLiteral("asanShell"));

    qRegisterMetaType<QVector<SftpClient::Entry>>("QVector<SftpClient::Entry>");
    qRegisterMetaType<SftpClient::Entry>("SftpClient::Entry");

    installLogHandler();
    applyDarkTheme(app);

    // 标准对话框（按钮、文件选择、消息框）用系统语言，缺少翻译文件时回退英文
    auto *qtTr = new QTranslator(&app);
    const QStringList uiLangs = QLocale::system().uiLanguages();
    for (const QString &lang : uiLangs) {
        if (lang.startsWith(QLatin1String("zh"))) {
            // windeployqt 可能把 qtbase_zh_CN.qm 部署成 qt_zh_CN.qm，两个名字都试
            const QString base = QLibraryInfo::path(QLibraryInfo::TranslationsPath);
            if (qtTr->load(QLatin1String("qt_zh_CN"), base)
                || qtTr->load(QLatin1String("qtbase_zh_CN"), base)) {
                app.installTranslator(qtTr);
            }
            break;
        }
    }

    if (!Store::instance().load()) {
        // 配置损坏时备份并重建，不阻断启动
        const QString path = Store::instance().configPath();
        QFile::rename(path, path + ".broken");
    }

    MainWindow w;
    w.show();

    // --selftest <png>：渲染演示界面后退出，用于自动化验证
    const QStringList args = app.arguments();

    // 主项目（AsanInfo）拉起本程序时，把账号密码直接带过来，省得再手敲一遍：
    //   --connect <host> <port> --user <账号> --password <密码>   连一条会话
    //   --user <账号> --password <密码>                           预填「新建主机」对话框
    {
        const int ci = args.indexOf(QStringLiteral("--connect"));
        const int ui = args.indexOf(QStringLiteral("--user"));
        const int pi = args.indexOf(QStringLiteral("--password"));
        const QString cliUser = (ui >= 0) ? args.value(ui + 1, QString()) : QString();
        const QString cliPwd  = (pi >= 0) ? args.value(pi + 1, QString()) : QString();

        if (ci >= 0) {
            const QString addr = args.value(ci + 1, QString());
            if (!addr.isEmpty() && !addr.startsWith(QLatin1Char('-'))) {
                quint16 port = 22;
                const QString ps = args.value(ci + 2, QString());
                if (!ps.isEmpty() && !ps.startsWith(QLatin1Char('-'))) {
                    bool ok = false;
                    const uint v = ps.toUInt(&ok);
                    if (ok && v > 0 && v < 65536)
                        port = static_cast<quint16>(v);
                }
                QTimer::singleShot(0, &w, [&w, addr, port, cliUser, cliPwd]() {
                    w.connectFromArgs(addr, port, cliUser, cliPwd);
                });
                return app.exec();
            }
        } else if (!cliUser.isEmpty() || !cliPwd.isEmpty()) {
            QTimer::singleShot(0, &w, [&w, cliUser, cliPwd]() {
                w.prefillNewHost(cliUser, cliPwd);
            });
            return app.exec();
        }
    }

    const int stIdx = args.indexOf(QStringLiteral("--selftest"));
    if (stIdx >= 0) {
        const QString out = (args.size() > stIdx + 1 && !args.at(stIdx + 1).startsWith('-'))
                                ? args.at(stIdx + 1)
                                : QStringLiteral("selftest.png");
        w.runSelfTest(out);
        return app.exec();
    }

    // --live <host> <port> <user> <password> <png>：真实连接后截图
    const int liveIdx = args.indexOf(QStringLiteral("--live"));
    if (liveIdx >= 0) {
        w.runLiveShot(args.value(liveIdx + 1), static_cast<quint16>(args.value(liveIdx + 2).toInt()),
                      args.value(liveIdx + 3), args.value(liveIdx + 4), args.value(liveIdx + 5));
        return app.exec();
    }

    // --file-shot：真实连接后打开文件传输面板截图
    const int fIdx = args.indexOf(QStringLiteral("--file-shot"));
    if (fIdx >= 0) {
        w.runFileShot(args.value(fIdx + 1), static_cast<quint16>(args.value(fIdx + 2).toInt()),
                      args.value(fIdx + 3), args.value(fIdx + 4), args.value(fIdx + 5));
        return app.exec();
    }

    // --tunnel-shot / --host-shot：面板截图
    if (args.contains(QStringLiteral("--tunnel-shot"))) {
        w.runTunnelShot(args.value(args.indexOf(QStringLiteral("--tunnel-shot")) + 1));
        return app.exec();
    }
    if (args.contains(QStringLiteral("--host-shot"))) {
        w.runHostShot(args.value(args.indexOf(QStringLiteral("--host-shot")) + 1));
        return app.exec();
    }
    if (args.contains(QStringLiteral("--ansi-shot"))) {
        const int i = args.indexOf(QStringLiteral("--ansi-shot"));
        w.runAnsiShot(args.value(i + 1), args.value(i + 2));
        return app.exec();
    }

    // --keytest：验证按键 → 发往服务器的字节 这条链路（含 Tab）
    if (args.contains(QStringLiteral("--keytest"))) {
        const int i = args.indexOf(QStringLiteral("--keytest"));
        const QString out = args.value(i + 1);

        QWidget holder;
        holder.resize(600, 300);
        auto *view = new TerminalView(&holder);
        view->setGeometry(0, 0, 600, 300);
        QByteArray got;
        QObject::connect(view, &TerminalView::dataToSend,
                         [&got](const QByteArray &d) { got += d; });
        holder.show();
        app.processEvents();

        struct Probe { int key; Qt::KeyboardModifiers mod; QString text; const char *name; };
        const Probe probes[] = {
            {Qt::Key_E,    Qt::NoModifier, QStringLiteral("e"),  "e"},
            {Qt::Key_C,    Qt::NoModifier, QStringLiteral("c"),  "c"},
            {Qt::Key_Tab,  Qt::NoModifier, QStringLiteral("\t"), "Tab"},
            {Qt::Key_Tab,  Qt::NoModifier, QStringLiteral("\t"), "Tab2"},
            {Qt::Key_Enter, Qt::NoModifier, QStringLiteral("\r"), "Enter"},
        };
        QString log;
        for (const Probe &p : probes) {
            got.clear();
            QKeyEvent ev(QEvent::KeyPress, p.key, p.mod, p.text);
            QApplication::sendEvent(view, &ev);
            log += QStringLiteral("%1 -> %2\n")
                       .arg(QString::fromLatin1(p.name), QString::fromLatin1(got.toHex()));
        }

        // Ctrl+V 粘贴
        QApplication::clipboard()->setText(QStringLiteral("pasted-cmd"));
        got.clear();
        {
            QKeyEvent ev(QEvent::KeyPress, Qt::Key_V, Qt::ControlModifier, QString());
            QApplication::sendEvent(view, &ev);
        }
        log += QStringLiteral("Ctrl+V -> %1 (%2)\n")
                   .arg(QString::fromLatin1(got.toHex()), QString::fromUtf8(got));

        // 把粘贴那一行结算掉，清空行缓冲，否则后面的 cd 会被拼到它后面
        {
            QKeyEvent ev(QEvent::KeyPress, Qt::Key_Enter, Qt::NoModifier, QStringLiteral("\r"));
            QApplication::sendEvent(view, &ev);
        }

        // cd 跟踪：敲 "cd /home/app" 回车
        got.clear();
        for (const QChar c : QStringLiteral("cd /home/app")) {
            QKeyEvent ev(QEvent::KeyPress, c.toUpper().unicode(), Qt::NoModifier, QString(c));
            QApplication::sendEvent(view, &ev);
        }
        {
            QKeyEvent ev(QEvent::KeyPress, Qt::Key_Enter, Qt::NoModifier, QStringLiteral("\r"));
            QApplication::sendEvent(view, &ev);
        }
        log += QStringLiteral("cwd after 'cd /home/app' = %1\n").arg(view->currentDir());

        // 相对路径
        for (const QChar c : QStringLiteral("cd ../log")) {
            QKeyEvent ev(QEvent::KeyPress, c.toUpper().unicode(), Qt::NoModifier, QString(c));
            QApplication::sendEvent(view, &ev);
        }
        {
            QKeyEvent ev(QEvent::KeyPress, Qt::Key_Enter, Qt::NoModifier, QStringLiteral("\r"));
            QApplication::sendEvent(view, &ev);
        }
        log += QStringLiteral("cwd after 'cd ../log' = %1\n").arg(view->currentDir());

        // OSC 7 报告
        view->feed(QByteArray("\x1b]7;file://ZHLWSY-T-032/var/lib/mysql\x1b\\"));
        log += QStringLiteral("cwd after OSC7 = %1\n").arg(view->currentDir());

        // 目录配对记忆（只改内存，本分支不落盘，不污染真实配置）
        Store &st = Store::instance();
        st.rememberDirPair(QStringLiteral("/var/www/html"), QStringLiteral("D:/work/www"));
        st.rememberDirPair(QStringLiteral("/home/app"), QStringLiteral("D:/work/app"));
        log += QStringLiteral("pair exact -> %1\n")
                   .arg(st.localForRemote(QStringLiteral("/var/www/html")));
        log += QStringLiteral("pair child -> %1\n")
                   .arg(st.localForRemote(QStringLiteral("/var/www/html/css")));
        log += QStringLiteral("pair child2 -> %1\n")
                   .arg(st.localForRemote(QStringLiteral("/home/app/tmp/x")));
        log += QStringLiteral("pair rooted -> %1\n")
                   .arg(st.localForRemote(QStringLiteral("/var/www/html/")));
        log += QStringLiteral("pair miss -> %1\n")
                   .arg(st.localForRemote(QStringLiteral("/opt/tools")));
        log += QStringLiteral("reverse unique -> %1\n")
                   .arg(st.remoteForLocal(QStringLiteral("D:/work/app")));
        log += QStringLiteral("reverse none -> %1\n")
                   .arg(st.remoteForLocal(QStringLiteral("E:/nowhere")));
        st.rememberDirPair(QStringLiteral("/srv/b"), QStringLiteral("D:/work/www"));
        log += QStringLiteral("reverse multi -> %1 (应为空)\n")
                   .arg(st.remoteForLocal(QStringLiteral("D:/work/www")));

        // 方向键随 DECCKM（?1）变化：vim 启动即开启，发错格式会被整串丢掉
        auto keyOf = [&](int k, Qt::KeyboardModifiers m) {
            got.clear();
            QKeyEvent ev(QEvent::KeyPress, k, m, QString());
            QApplication::sendEvent(view, &ev);
            return QString::fromLatin1(got.toHex());
        };
        log += QStringLiteral("Up normal -> %1\n").arg(keyOf(Qt::Key_Up, Qt::NoModifier));
        view->feed(QByteArray("\x1b[?1h"));
        log += QStringLiteral("Up appcurs -> %1\n").arg(keyOf(Qt::Key_Up, Qt::NoModifier));
        log += QStringLiteral("Down appcurs -> %1\n").arg(keyOf(Qt::Key_Down, Qt::NoModifier));
        view->feed(QByteArray("\x1b[?1l"));
        log += QStringLiteral("Up restored -> %1\n").arg(keyOf(Qt::Key_Up, Qt::NoModifier));

        // 滚轮：主屏翻本地滚回，备用屏发方向键，开了鼠标上报发 SGR 序列
        auto wheel = [&](int dy) {
            got.clear();
            const QPointF pos(100, 50);
            QWheelEvent ev(pos, pos, QPoint(), QPoint(0, dy), Qt::NoButton, Qt::NoModifier,
                           Qt::NoScrollPhase, false);
            QApplication::sendEvent(view, &ev);
            return QString::fromLatin1(got.toHex());
        };
        log += QStringLiteral("wheel main -> %1 (空即本地滚动)\n").arg(wheel(120));
        view->feed(QByteArray("\x1b[?1049h"));
        view->feed(QByteArray("\x1b[?1h"));   // vim 进备用屏后同时开 DECCKM
        log += QStringLiteral("wheel alt up -> %1\n").arg(wheel(120));
        log += QStringLiteral("wheel alt down -> %1\n").arg(wheel(-120));
        view->feed(QByteArray("\x1b[?1l"));
        view->feed(QByteArray("\x1b[?1000;1006h"));
        log += QStringLiteral("wheel mouse up -> %1\n").arg(wheel(120));
        log += QStringLiteral("wheel mouse down -> %1\n").arg(wheel(-120));
        view->feed(QByteArray("\x1b[?1000;1006l"));
        view->feed(QByteArray("\x1b[?1049l"));
        log += QStringLiteral("wheel back main -> %1\n").arg(wheel(120));

        QFile f(out);
        if (f.open(QIODevice::WriteOnly | QIODevice::Text))
            f.write(log.toUtf8());
        return 0;
    }

    // --imecheck：真发按键，验证输入法确实没拦住命令
    if (args.contains(QStringLiteral("--imecheck"))) {
        const int i = args.indexOf(QStringLiteral("--imecheck"));
        const QString out = args.value(i + 1);

        QWidget holder;
        holder.resize(720, 420);
        auto *view = new TerminalView(&holder);
        view->setGeometry(0, 0, 720, 420);
        QByteArray got;
        QObject::connect(view, &TerminalView::dataToSend,
                         [&got](const QByteArray &d) { got += d; });

        holder.show();
        holder.raise();
        holder.activateWindow();
        app.processEvents();
        QThread::msleep(250);
        app.processEvents();
        const bool imeOff = view->applyAsciiIme();

#ifdef Q_OS_WIN
        // 从后台进程抢前台需要挂到当前前台线程才生效，否则 SetForegroundWindow 会被系统忽略
        HWND hwnd = reinterpret_cast<HWND>(holder.winId());
        HWND fg = GetForegroundWindow();
        DWORD fgThread = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
        DWORD myThread = GetCurrentThreadId();
        if (fgThread && fgThread != myThread)
            AttachThreadInput(myThread, fgThread, TRUE);
        SetForegroundWindow(hwnd);
        BringWindowToTop(hwnd);
        SetFocus(hwnd);
        if (fgThread && fgThread != myThread)
            AttachThreadInput(myThread, fgThread, FALSE);

        view->setFocus();
        app.processEvents();
        QThread::msleep(250);

        auto sendKey = [](WORD vk) {
            INPUT in[2] = {};
            in[0].type = INPUT_KEYBOARD;
            in[0].ki.wVk = vk;
            in[0].ki.wScan = static_cast<WORD>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
            in[1] = in[0];
            in[1].ki.dwFlags = KEYEVENTF_KEYUP;
            SendInput(2, in, sizeof(INPUT));
        };
        sendKey('L');
        sendKey('S');
#endif
        QThread::msleep(350);
        app.processEvents();

        QFile f(out);
        if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
            f.write(imeOff ? "IME=disabled-ok\n" : "IME=disabled-fail\n");
            f.write("RECV=");
            f.write(got.toHex());
            f.write("\nTEXT=");
            f.write(got);
            f.write("\n");
        }
        return imeOff ? 0 : 3;
    }

    // --storecheck：主机库加密落盘 → 重启读取 → 解密登录 的闭环诊断
    if (args.contains(QStringLiteral("--storecheck")))
        return runStoreCheck(app, args);

    // --sshcheck：无界面端到端诊断
    if (args.contains(QStringLiteral("--sshcheck"))) {
        w.hide();
        const int rc2 = runSshCheck(app, args);
#ifdef Q_OS_WIN
        timeEndPeriod(1);
#endif
        return rc2;
    }

    const int rc = app.exec();

#ifdef Q_OS_WIN
    timeEndPeriod(1);
#endif

    return rc;
}
