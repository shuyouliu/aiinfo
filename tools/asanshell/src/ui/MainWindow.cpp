#include "ui/MainWindow.h"

#include "core/Secret.h"
#include "core/SftpClient.h"
#include "core/SshWorker.h"
#include "core/Store.h"
#include "ui/FilePanel.h"
#include "ui/HostDialog.h"
#include "ui/TerminalView.h"
#include "ui/TunnelPanel.h"

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QSplitter>
#include <QStatusBar>
#include <QTabWidget>
#include <QThread>
#include <QTimer>
#include <QToolBar>
#include <QTreeWidget>
#include <QUrl>

#include <libssh/libssh.h>

struct Session
{
    int id = 0;
    QString hostId;
    TerminalView *view = nullptr;
    SshWorker *worker = nullptr;
    QThread *thread = nullptr;
    SftpClient *sftp = nullptr;
    SshWorker::Params params;
    bool connected = false;
    bool closing = false;
};

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    buildUi();
    rebuildTree();
    restoreUiState();
    updateStatus();
}

MainWindow::~MainWindow() = default;

void MainWindow::buildUi()
{
    setWindowTitle(QStringLiteral("asanShell"));
    resize(1200, 760);

    // 左侧主机树
    m_tree = new QTreeWidget;
    m_tree->setHeaderLabels({QStringLiteral("主机"), QStringLiteral("地址")});
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    m_tree->setRootIsDecorated(true);
    m_tree->setAlternatingRowColors(true);
    m_tree->setColumnWidth(0, 200);
    // 只接受鼠标点击进入，否则 Tab 键会在树和终端之间切换焦点，
    // 用户敲命令时按 Tab 就变成"补全没反应"
    m_tree->setFocusPolicy(Qt::ClickFocus);

    connect(m_tree, &QTreeWidget::itemDoubleClicked, this, &MainWindow::onTreeActivated);
    connect(m_tree, &QTreeWidget::customContextMenuRequested, this,
            &MainWindow::onTreeContextMenu);

    // 右侧标签页
    m_tabs = new QTabWidget;
    m_tabs->setTabsClosable(true);
    m_tabs->setMovable(true);
    m_tabs->setDocumentMode(true);
    connect(m_tabs, &QTabWidget::tabCloseRequested, this, &MainWindow::onTabCloseRequested);
    connect(m_tabs, &QTabWidget::currentChanged, this, &MainWindow::onTabChanged);
    // 标签标题栏不接键盘焦点，避免 Tab 被它吃掉
    m_tabs->tabBar()->setFocusPolicy(Qt::NoFocus);

    auto *splitter = new QSplitter(Qt::Horizontal);
    splitter->addWidget(m_tree);
    splitter->addWidget(m_tabs);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({260, 940});
    setCentralWidget(splitter);

    // 工具栏
    auto *tb = addToolBar(QStringLiteral("主工具栏"));
    tb->setMovable(false);
    tb->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);

    auto *newAct = tb->addAction(QStringLiteral("新建主机"));
    connect(newAct, &QAction::triggered, this, &MainWindow::onNewHost);
    auto *connectAct = tb->addAction(QStringLiteral("连接"));
    connect(connectAct, &QAction::triggered, this, &MainWindow::onConnect);
    auto *discAct = tb->addAction(QStringLiteral("断开"));
    connect(discAct, &QAction::triggered, this, &MainWindow::onDisconnectCurrent);
    tb->addSeparator();
    auto *sftpAct = tb->addAction(QStringLiteral("文件传输"));
    connect(sftpAct, &QAction::triggered, this, &MainWindow::onOpenFilePanel);
    auto *tunnelAct = tb->addAction(QStringLiteral("SSH 隧道"));
    connect(tunnelAct, &QAction::triggered, this, &MainWindow::onOpenTunnelPanel);

    // 菜单
    auto *fileMenu = menuBar()->addMenu(QStringLiteral("文件"));
    fileMenu->addAction(QStringLiteral("新建主机"), this, &MainWindow::onNewHost);
    fileMenu->addAction(QStringLiteral("编辑主机"), this, &MainWindow::onEditHost);
    fileMenu->addAction(QStringLiteral("删除主机"), this, &MainWindow::onDeleteHost);
    fileMenu->addSeparator();
    fileMenu->addAction(QStringLiteral("打开配置目录"), this, []() {
        QDesktopServices::openUrl(QUrl::fromLocalFile(Store::instance().dataDir()));
    });
    fileMenu->addSeparator();
    fileMenu->addAction(QStringLiteral("退出"), this, &QWidget::close);

    auto *sessMenu = menuBar()->addMenu(QStringLiteral("会话"));
    sessMenu->addAction(QStringLiteral("连接选中主机"), this, &MainWindow::onConnect);
    sessMenu->addAction(QStringLiteral("断开当前"), this, &MainWindow::onDisconnectCurrent);

    auto *toolMenu = menuBar()->addMenu(QStringLiteral("工具"));
    toolMenu->addAction(QStringLiteral("文件传输"), this, &MainWindow::onOpenFilePanel);
    toolMenu->addAction(QStringLiteral("SSH 隧道"), this, &MainWindow::onOpenTunnelPanel);
    toolMenu->addSeparator();
    auto *imeAct = toolMenu->addAction(QStringLiteral("终端允许中文输入"));
    imeAct->setCheckable(true);
    imeAct->setChecked(false);
    connect(imeAct, &QAction::toggled, this, [this](bool on) {
        m_imeEnabled = on;
        for (auto *v : m_tabs->findChildren<TerminalView *>())
            v->setImeEnabled(on);
        statusBar()->showMessage(on ? QStringLiteral("终端已允许中文输入，按 Shift 切换中英文")
                                    : QStringLiteral("终端已禁用输入法，命令直接输入"),
                                 4000);
    });

    auto *helpMenu = menuBar()->addMenu(QStringLiteral("帮助"));
    helpMenu->addAction(QStringLiteral("关于"), this, [this]() {
        QMessageBox::about(this, QStringLiteral("关于 asanShell"),
                           QStringLiteral("<b>asanShell %1</b><br>"
                                          "原生 C++/Qt6 远程运维终端<br><br>"
                                          "终端：自绘字符网格 + 内置 VT100/ANSI 解析<br>"
                                          "传输：SFTP<br>"
                                          "隧道：本地转发 -L / SOCKS5 -D / 远程 -R<br>"
                                          "凭据：Windows DPAPI 加密，绑定当前账户<br><br>"
                                          "Qt %2 · libssh %3")
                               .arg(QStringLiteral(ASANSHELL_VERSION),
                                    QString::fromLatin1(qVersion()),
                                    QString::fromLatin1(ssh_version(0))));
    });

    m_statusLabel = new QLabel;
    statusBar()->addPermanentWidget(m_statusLabel);
    statusBar()->showMessage(QStringLiteral("就绪"));
}

void MainWindow::rebuildTree()
{
    const QString keep = selectedHostId();
    m_tree->clear();

    const Store &store = Store::instance();
    QHash<QString, QTreeWidgetItem *> groups;

    for (const auto &g : store.groups()) {
        auto *item = new QTreeWidgetItem(m_tree);
        item->setText(0, g);
        item->setData(0, Qt::UserRole, QStringLiteral("group"));
        item->setExpanded(true);
        QFont f = item->font(0);
        f.setBold(true);
        item->setFont(0, f);
        groups.insert(g, item);
    }

    for (const auto &h : store.hosts()) {
        QTreeWidgetItem *parent = groups.value(h.group, nullptr);
        addHostNode(parent, h);
    }

    if (!keep.isEmpty()) {
        for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
            auto *top = m_tree->topLevelItem(i);
            if (top->data(0, Qt::UserRole).toString() == keep) {
                m_tree->setCurrentItem(top);
                return;
            }
            for (int j = 0; j < top->childCount(); ++j) {
                auto *child = top->child(j);
                if (child->data(0, Qt::UserRole).toString() == keep) {
                    m_tree->setCurrentItem(child);
                    return;
                }
            }
        }
    }
}

void MainWindow::addHostNode(QTreeWidgetItem *parent, const Host &h)
{
    auto *item = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_tree);
    item->setText(0, h.displayName());
    item->setText(1, QStringLiteral("%1:%2").arg(h.address).arg(h.port));
    item->setData(0, Qt::UserRole, h.id);
    item->setToolTip(0, QStringLiteral("%1\n%2").arg(h.endpoint(), h.note));
}

QString MainWindow::selectedHostId() const
{
    auto *item = m_tree->currentItem();
    if (!item)
        return {};
    const QString v = item->data(0, Qt::UserRole).toString();
    if (v == QStringLiteral("group"))
        return {};
    return v;
}

void MainWindow::onTreeActivated(QTreeWidgetItem *item, int column)
{
    Q_UNUSED(column);
    if (!item || item->data(0, Qt::UserRole).toString() == QStringLiteral("group"))
        return;
    onConnect();
}

void MainWindow::onTreeContextMenu(const QPoint &pos)
{
    QTreeWidgetItem *item = m_tree->itemAt(pos);
    const QString id = item ? item->data(0, Qt::UserRole).toString() : QString();
    const bool isGroup = (id == QStringLiteral("group"));

    QMenu menu(this);
    if (!isGroup && !id.isEmpty()) {
        menu.addAction(QStringLiteral("连接"), this, &MainWindow::onConnect);
        menu.addAction(QStringLiteral("文件传输"), this, &MainWindow::onOpenFilePanel);
        menu.addAction(QStringLiteral("SSH 隧道"), this, &MainWindow::onOpenTunnelPanel);
        menu.addSeparator();
        menu.addAction(QStringLiteral("编辑"), this, &MainWindow::onEditHost);
        menu.addAction(QStringLiteral("复制一份"), this, [this]() {
            const QString sid = selectedHostId();
            const Host *src = Store::instance().find(sid);
            if (!src)
                return;
            Host copy = *src;
            copy.id.clear();
            copy.name = src->name + QStringLiteral(" 副本");
            HostDialog dlg(this);
            dlg.setHost(copy, Secret::unprotect(src->passwordEnc),
                        Secret::unprotect(src->passphraseEnc));
            if (dlg.exec() == QDialog::Accepted) {
                Store::instance().upsert(dlg.host());
                Store::instance().save();
                rebuildTree();
            }
        });
        menu.addAction(QStringLiteral("删除"), this, &MainWindow::onDeleteHost);
    } else {
        menu.addAction(QStringLiteral("新建主机"), this, &MainWindow::onNewHost);
    }
    menu.exec(m_tree->viewport()->mapToGlobal(pos));
}

void MainWindow::connectFromArgs(const QString &address, quint16 port, const QString &user,
                                 const QString &password)
{
    Host h;
    h.address = address;
    h.port = (port > 0 && port < 65536) ? port : 22;
    h.user = user;
    h.name = user.isEmpty() ? address : QStringLiteral("%1@%2").arg(user, address);

    const QString pwd = password;
    openSession(h, &pwd, nullptr);
}

void MainWindow::prefillNewHost(const QString &user, const QString &password)
{
    HostDialog dlg(this);
    Host h;
    h.name = user.isEmpty() ? QStringLiteral("新主机 %1").arg(++m_newHostCounter)
                            : QStringLiteral("%1 的主机").arg(user);
    h.user = user;
    dlg.setHost(h, password, QString());
    if (dlg.exec() == QDialog::Accepted) {
        const Host out = dlg.host();
        if (out.address.isEmpty()) {
            QMessageBox::warning(this, QStringLiteral("提示"),
                                 QStringLiteral("地址不能为空"));
            return;
        }
        Store::instance().upsert(out);
        Store::instance().save();
        rebuildTree();
        statusBar()->showMessage(
            QStringLiteral("已保存主机 %1，双击就能连").arg(out.displayName()), 3000);
    }
}

void MainWindow::onNewHost()
{
    HostDialog dlg(this);
    Host h;
    h.name = QStringLiteral("新主机 %1").arg(++m_newHostCounter);
    dlg.setHost(h, QString(), QString());
    if (dlg.exec() == QDialog::Accepted) {
        const Host out = dlg.host();
        if (out.address.isEmpty()) {
            QMessageBox::warning(this, QStringLiteral("提示"),
                                 QStringLiteral("地址不能为空"));
            return;
        }
        Store::instance().upsert(out);
        Store::instance().save();
        rebuildTree();
        statusBar()->showMessage(QStringLiteral("已保存主机 %1").arg(out.displayName()), 3000);
    }
}

void MainWindow::onEditHost()
{
    const QString id = selectedHostId();
    Host *h = Store::instance().find(id);
    if (!h)
        return;

    HostDialog dlg(this);
    dlg.setHost(*h, Secret::unprotect(h->passwordEnc), Secret::unprotect(h->passphraseEnc));
    if (dlg.exec() == QDialog::Accepted) {
        Store::instance().upsert(dlg.host());
        Store::instance().save();
        rebuildTree();
    }
}

void MainWindow::onDeleteHost()
{
    const QString id = selectedHostId();
    const Host *h = Store::instance().find(id);
    if (!h)
        return;
    const auto ret = QMessageBox::question(
        this, QStringLiteral("删除主机"),
        QStringLiteral("确定删除「%1」吗？").arg(h->displayName()));
    if (ret != QMessageBox::Yes)
        return;
    Store::instance().remove(id);
    Store::instance().save();
    rebuildTree();
}

bool MainWindow::resolveCredentials(const Host &h, QString *password, QString *passphrase)
{
    *password = Secret::unprotect(h.passwordEnc);
    *passphrase = Secret::unprotect(h.passphraseEnc);

    const bool needPassword = h.keyPath.isEmpty() && password->isEmpty();
    if (needPassword) {
        bool ok = false;
        const QString pwd = QInputDialog::getText(
            this, QStringLiteral("输入密码"),
            QStringLiteral("%1 的密码：").arg(h.endpoint()),
            QLineEdit::Password, QString(), &ok);
        if (!ok)
            return false;
        *password = pwd;
    }
    return true;
}

SshWorker::Params MainWindow::makeParams(const Host &h, const QString &password,
                                         const QString &passphrase) const
{
    SshWorker::Params p;
    p.hostId = h.id;
    p.address = h.address;
    p.port = h.port;
    p.user = h.user;
    p.password = password;
    p.keyPath = h.keyPath;
    p.passphrase = passphrase;
    p.knownFingerprint = Store::instance().knownFingerprint(
        QStringLiteral("%1:%2").arg(h.address).arg(h.port));
    return p;
}

void MainWindow::onConnect()
{
    const QString id = selectedHostId();
    const Host *h = Store::instance().find(id);
    if (!h) {
        statusBar()->showMessage(QStringLiteral("请先在左侧选择一台主机"), 3000);
        return;
    }
    openSession(*h);
}

void MainWindow::openSession(const Host &h, const QString *passwordOverride,
                             const QString *passphraseOverride)
{
    QString password, passphrase;
    if (passwordOverride) {
        password = *passwordOverride;
        if (passphraseOverride)
            passphrase = *passphraseOverride;
    } else if (!resolveCredentials(h, &password, &passphrase)) {
        return;
    }

    const int sid = m_nextSessionId++;

    auto *view = new TerminalView;
    view->setImeEnabled(m_imeEnabled);
    view->setBanner(QStringLiteral("正在连接 %1 ...").arg(h.endpoint()));

    Session *s = new Session;
    s->id = sid;
    s->hostId = h.id;
    s->view = view;
    s->params = makeParams(h, password, passphrase);

    const int index = m_tabs->addTab(view, h.displayName());
    m_tabs->tabBar()->setTabData(index, sid);
    m_tabs->setTabToolTip(index, h.endpoint());
    m_tabs->setCurrentIndex(index);
    view->setFocus();

    s->thread = new QThread(this);
    s->thread->setObjectName(QStringLiteral("ssh-%1").arg(sid));
    s->worker = new SshWorker;
    s->worker->moveToThread(s->thread);

    connect(s->thread, &QThread::started, s->worker, &SshWorker::start);
    connect(s->worker, &SshWorker::output, view, &TerminalView::feed);

    connect(view, &TerminalView::dataToSend, this, [s](const QByteArray &d) {
        if (s->worker)
            s->worker->postWrite(d);
    });
    connect(view, &TerminalView::sizeChanged, this, [s](int cols, int rows) {
        if (s->worker)
            s->worker->postResize(cols, rows);
    });

    connect(s->worker, &SshWorker::ready, this, [this, s, view](const QString &fp, bool isNew) {
        s->connected = true;
        view->setConnected(true);
        view->setFocus();
        // 建会话时布局可能还没定稿，连上后再按当前网格校准一次 PTY
        if (s->worker)
            s->worker->postResize(view->terminalCols(), view->terminalRows());
        if (isNew && !fp.isEmpty()) {
            const QString ep = QStringLiteral("%1:%2").arg(s->params.address).arg(s->params.port);
            Store::instance().rememberFingerprint(ep, fp);
            Store::instance().save();
            statusBar()->showMessage(
                QStringLiteral("首次连接，已记录主机指纹 %1").arg(fp), 6000);
        }
        view->feed(QByteArray("\x1b[2J\x1b[H"));
        updateStatus();
    });

    connect(s->worker, &SshWorker::failed, this, [this, s, view](const QString &err) {
        if (s->closing)
            return;
        view->setConnected(false);
        view->setBanner(QStringLiteral("连接失败：\n%1\n\n按 Ctrl+W 或点标签上的 × 关闭").arg(err));
        statusBar()->showMessage(err, 6000);
    });

    connect(s->worker, &SshWorker::closed, this, [this, s, view](const QString &reason) {
        s->connected = false;
        view->setConnected(false);
        if (!reason.isEmpty())
            view->setBanner(QStringLiteral("会话已结束：%1").arg(reason));
        updateStatus();
    });

    m_sessions.insert(sid, s);

    // 推迟一拍再建连：此刻标签页刚加入布局，终端网格还是构造默认值 100x30。
    // 等布局定稿后取真实网格，PTY 才能按正确列数开局，否则 vim / ls 全按 100x30 排版。
    QTimer::singleShot(0, this, [s, view]() {
        if (s->closing)
            return;
        s->params.cols = view->terminalCols();
        s->params.rows = view->terminalRows();
        s->worker->setParams(s->params);
        s->thread->start();
    });
    updateStatus();
}

Session *MainWindow::sessionById(int id)
{
    return m_sessions.value(id, nullptr);
}

Session *MainWindow::currentSession()
{
    const int index = m_tabs->currentIndex();
    if (index < 0)
        return nullptr;
    const int sid = m_tabs->tabBar()->tabData(index).toInt();
    return sessionById(sid);
}

void MainWindow::onTabChanged(int index)
{
    Q_UNUSED(index);
    updateStatus();
}

void MainWindow::onTabCloseRequested(int index)
{
    const int sid = m_tabs->tabBar()->tabData(index).toInt();
    closeSession(sid);
}

void MainWindow::onDisconnectCurrent()
{
    Session *s = currentSession();
    if (!s)
        return;
    closeSession(s->id);
}

void MainWindow::closeSession(int sessionId, bool removeTab)
{
    Session *s = m_sessions.value(sessionId, nullptr);
    if (!s)
        return;

    s->closing = true;

    if (s->worker && s->thread && s->thread->isRunning()) {
        QMetaObject::invokeMethod(s->worker, [s]() { s->worker->stop(); },
                                  Qt::BlockingQueuedConnection);
        s->thread->quit();
        s->thread->wait(3000);
    }

    if (s->sftp) {
        s->sftp->close();
        s->sftp->deleteLater();
        s->sftp = nullptr;
    }

    delete s->worker;
    s->worker = nullptr;

    if (s->thread) {
        s->thread->deleteLater();
        s->thread = nullptr;
    }

    if (removeTab) {
        for (int i = 0; i < m_tabs->count(); ++i) {
            if (m_tabs->tabBar()->tabData(i).toInt() == sessionId) {
                QWidget *w = m_tabs->widget(i);
                m_tabs->removeTab(i);
                if (w)
                    w->deleteLater();
                break;
            }
        }
    }

    m_sessions.remove(sessionId);
    delete s;
    updateStatus();
}

void MainWindow::onOpenFilePanel()
{
    Session *s = currentSession();
    QString hostId;
    SshWorker::Params params;

    if (s) {
        hostId = s->hostId;
        params = s->params;
    } else {
        const QString id = selectedHostId();
        const Host *h = Store::instance().find(id);
        if (!h) {
            statusBar()->showMessage(QStringLiteral("请先选择主机或打开一个会话"), 3000);
            return;
        }
        QString password, passphrase;
        if (!resolveCredentials(*h, &password, &passphrase))
            return;
        hostId = h->id;
        params = makeParams(*h, password, passphrase);
    }

    const Host *h = Store::instance().find(hostId);
    const QString title = h ? h->displayName() : params.address;

    // 每个会话复用同一个 SFTP 连接
    SftpClient *client = nullptr;
    if (s) {
        if (!s->sftp) {
            s->sftp = new SftpClient(this);
            s->sftp->configure(params);
        }
        client = s->sftp;
    } else {
        client = new SftpClient(this);
        client->configure(params);
        client->setProperty("temporary", true);
    }

    auto *panel = new FilePanel(this, client, title);
    panel->setAttribute(Qt::WA_DeleteOnClose, true);
    panel->setHostKey(hostId);
    // 默认落在终端当前所在目录；终端还没报告过目录（没 cd 过、shell 也没发 OSC 7）
    // 就回落到这台主机上次停留的目录，再不行才是 home
    if (s && s->view)
        panel->setInitialRemoteDir(s->view->currentDir());
    panel->exec();
    // 面板里记录的本地目录 / 目录搭配在关闭时统一落盘，避免每次切目录都写文件
    Store::instance().save();
}

void MainWindow::onOpenTunnelPanel()
{
    Session *s = currentSession();
    QString hostId;
    SshWorker::Params params;

    if (s) {
        hostId = s->hostId;
        params = s->params;
    } else {
        const QString id = selectedHostId();
        const Host *h = Store::instance().find(id);
        if (!h) {
            statusBar()->showMessage(QStringLiteral("请先选择主机或打开一个会话"), 3000);
            return;
        }
        QString password, passphrase;
        if (!resolveCredentials(*h, &password, &passphrase))
            return;
        hostId = h->id;
        params = makeParams(*h, password, passphrase);
    }

    const Host *h = Store::instance().find(hostId);
    Host fallback;
    fallback.id = hostId;
    fallback.address = params.address;
    fallback.name = params.address;

    TunnelPanel panel(this, h ? *h : fallback, params);
    panel.exec();
}

void MainWindow::updateStatus()
{
    int connected = 0;
    for (auto *s : m_sessions) {
        if (s && s->connected)
            ++connected;
    }
    m_statusLabel->setText(QStringLiteral("会话 %1 / 已连接 %2")
                               .arg(m_sessions.size())
                               .arg(connected));
}

void MainWindow::saveUiState()
{
    Store &store = Store::instance();
    store.setValue("window.geometry", QString::fromLatin1(saveGeometry().toBase64()));
    store.setValue("window.state", QString::fromLatin1(saveState().toBase64()));
    store.save();
}

void MainWindow::restoreUiState()
{
    Store &store = Store::instance();
    const QByteArray geo = QByteArray::fromBase64(store.value("window.geometry").toLatin1());
    if (!geo.isEmpty())
        restoreGeometry(geo);
    const QByteArray st = QByteArray::fromBase64(store.value("window.state").toLatin1());
    if (!st.isEmpty())
        restoreState(st);
}

// 自检：造一个演示会话，把 ANSI 颜色 / 中文宽字符 / 光标控制都过一遍，
// 再渲染成 PNG，用来在无人值守环境里验证界面与终端绘制是否正确。
void MainWindow::runSelfTest(const QString &outPath)
{
    auto *view = new TerminalView;
    const int index = m_tabs->addTab(view, QStringLiteral("demo@local"));
    m_tabs->setCurrentIndex(index);
    view->setConnected(true);

    QTimer::singleShot(400, this, [this, view, outPath]() {
        QByteArray demo;
        demo += "\x1b[2J\x1b[H";
        demo += "\x1b[1;36masanShell\x1b[0m 自检 · 原生 C++/Qt 终端\r\n";
        demo += "\x1b[90m────────────────────────────────────────────────────────────\x1b[0m\r\n";
        demo += "\x1b[32muser@host\x1b[0m:\x1b[34m~/work\x1b[0m$ ls -lh\r\n";
        demo += "total 12K\r\n";
        demo += "drwxr-xr-x 2 user user 4.0K Dec 15 09:12 \x1b[1;34mconfig\x1b[0m\r\n";
        demo += "-rw-r--r-- 1 user user 1.2K Dec 15 09:10 \x1b[32mdeploy.sh\x1b[0m\r\n";
        demo += "-rw-r--r-- 1 user user 8.0K Dec 15 09:11 notes.md\r\n";
        demo += "\r\n";
        demo += "\x1b[33m中文宽字符测试\x1b[0m：终端里中文占两格，必须对齐。\r\n";
        demo += "  名称        状态      大小\r\n";
        demo += "  网关服务    \x1b[32m运行中\x1b[0m    128MB\r\n";
        demo += "  日志采集    \x1b[31m已停止\x1b[0m    32MB\r\n";
        demo += "\r\n";
        demo += "\x1b[1m粗体\x1b[0m \x1b[4m下划线\x1b[0m \x1b[7m反显\x1b[0m ";
        demo += "\x1b[38;5;208m256色橙色\x1b[0m \x1b[38;2;120;200;255m真彩色\x1b[0m\r\n";
        demo += "\x1b[35muser@host\x1b[0m:\x1b[34m~\x1b[0m$ ";
        view->feed(demo);

        QTimer::singleShot(500, this, [this, outPath]() {
            const QPixmap shot = grab();
            shot.save(outPath, "PNG");
            qApp->quit();
        });
    });
}

void MainWindow::runLiveShot(const QString &address, quint16 port, const QString &user,
                             const QString &password, const QString &outPath)
{
    Host h;
    h.id = QStringLiteral("liveshot");
    h.name = QStringLiteral("%1@%2").arg(user, address);
    h.address = address;
    h.port = port;
    h.user = user;
    h.group = QStringLiteral("验证");
    openSession(h, &password, nullptr);

    // 给足握手 + 首屏输出的时间
    QTimer::singleShot(3500, this, [this, outPath]() {
        const QPixmap shot = grab();
        shot.save(outPath, "PNG");
        qApp->quit();
    });
}

void MainWindow::runFileShot(const QString &address, quint16 port, const QString &user,
                             const QString &password, const QString &outPath)
{
    // 只建 SFTP 连接、不建终端会话：这样可以单独验证文件面板
    SshWorker::Params p;
    p.address = address;
    p.port = port;
    p.user = user;
    p.password = password;

    auto *client = new SftpClient(this);
    client->configure(p);

    auto *panel = new FilePanel(this, client,
                                QStringLiteral("文件传输 · %1@%2").arg(user, address));
    panel->resize(1020, 640);
    panel->show();
    panel->raise();
    activateWindow();

    QTimer::singleShot(4500, this, [panel, outPath]() {
        panel->grab().save(outPath, "PNG");
        panel->close();
        qApp->quit();
    });
}

void MainWindow::runTunnelShot(const QString &outPath)
{
    Host h;
    h.id = QStringLiteral("shot");
    h.address = QStringLiteral("127.0.0.1");
    h.user = QStringLiteral("testuser");

    SshWorker::Params p;
    p.address = h.address;
    p.port = 2222;
    p.user = h.user;

    // 截图用：预置几条典型规则，便于看清表格形态（不写盘，进程退出即丢弃）
    Store::instance().setValue(
        QStringLiteral("tunnels:shot"),
        QStringLiteral("[{\"type\":0,\"bindHost\":\"127.0.0.1\",\"bindPort\":8080,"
                       "\"targetHost\":\"10.0.3.14\",\"targetPort\":80},"
                       "{\"type\":1,\"bindHost\":\"127.0.0.1\",\"bindPort\":1080,"
                       "\"targetHost\":\"\",\"targetPort\":0},"
                       "{\"type\":0,\"bindHost\":\"127.0.0.1\",\"bindPort\":3307,"
                       "\"targetHost\":\"10.0.3.9\",\"targetPort\":3306}]"));

    auto *panel = new TunnelPanel(this, h, p);
    panel->resize(900, 560);
    panel->show();
    panel->raise();

    QTimer::singleShot(1200, this, [panel, outPath]() {
        panel->grab().save(outPath, "PNG");
        panel->close();
        qApp->quit();
    });
}

void MainWindow::runHostShot(const QString &outPath)
{
    auto *dlg = new HostDialog(this);
    Host h;
    h.name = QStringLiteral("生产 Web 01");
    h.group = QStringLiteral("生产环境");
    h.address = QStringLiteral("192.168.10.21");
    h.port = 22;
    h.user = QStringLiteral("deploy");
    h.note = QStringLiteral("Nginx 前置机，部署走 ansible");
    dlg->setHost(h, QStringLiteral("example-password"), QString());
    dlg->resize(560, 620);
    dlg->show();
    dlg->raise();

    QTimer::singleShot(1200, this, [dlg, outPath]() {
        dlg->grab().save(outPath, "PNG");
        dlg->close();
        qApp->quit();
    });
}

void MainWindow::runAnsiShot(const QString &inputPath, const QString &outPath)
{
    QFile in(inputPath);
    if (!in.open(QIODevice::ReadOnly)) {
        qWarning("cannot open %s", qPrintable(inputPath));
        qApp->quit();
        return;
    }
    const QByteArray raw = in.readAll();
    in.close();

    auto *view = new TerminalView(this);
    view->resize(1500, 900);
    view->setConnected(true);
    view->show();
    view->raise();

    // 分块喂入，模拟 SSH 数据包边界（大包和逐字节边界都覆盖）
    QTimer::singleShot(200, this, [view, raw, outPath]() {
        const int chunk = 97;
        for (int i = 0; i < raw.size(); i += chunk)
            view->feed(raw.mid(i, chunk));

        QTimer::singleShot(600, view, [view, outPath]() {
            QFile dump(outPath + QStringLiteral(".txt"));
            if (dump.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                dump.write(view->dumpBuffer().toUtf8());
                dump.close();
            }
            view->grab().save(outPath, "PNG");
            qApp->quit();
        });
    });
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    if (!m_sessions.isEmpty()) {
        const auto ret = QMessageBox::question(
            this, QStringLiteral("退出"),
            QStringLiteral("还有 %1 个会话未关闭，确定退出吗？").arg(m_sessions.size()));
        if (ret != QMessageBox::Yes) {
            e->ignore();
            return;
        }
    }

    const QList<int> ids = m_sessions.keys();
    for (int id : ids)
        closeSession(id);

    saveUiState();
    e->accept();
}
