#pragma once

#include "core/Host.h"
#include "core/SshWorker.h"

#include <QHash>
#include <QMainWindow>

class QTreeWidget;
class QTreeWidgetItem;
class QTabWidget;
class TerminalView;
class QLabel;

struct Session;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    // 自检：构造一个演示会话（含 ANSI 颜色、中文宽字符、光标控制），
    // 延迟渲染后把整窗图像保存到 outPath，用于无人值守的界面验证。
    void runSelfTest(const QString &outPath);

    // 真实连接一条 SSH 会话，等提示符出现后截图退出。用于端到端界面验证。
    void runLiveShot(const QString &address, quint16 port, const QString &user,
                     const QString &password, const QString &outPath);

    // 真实连接后打开文件传输面板并截图，用于验证 SFTP 界面。
    void runFileShot(const QString &address, quint16 port, const QString &user,
                     const QString &password, const QString &outPath);

    // 打开隧道面板 / 主机编辑对话框并截图。
    void runTunnelShot(const QString &outPath);
    void runHostShot(const QString &outPath);

    // 把一段原始字节（含 ANSI 序列）喂给终端并截图，用于渲染回归。
    void runAnsiShot(const QString &inputPath, const QString &outPath);

    // 主项目（AsanInfo）拉起时用：命令行直接连一条会话
    //   asanshell.exe --connect <host> <port> --user <账号> --password <密码>
    void connectFromArgs(const QString &address, quint16 port, const QString &user,
                         const QString &password);

    // 只给了账号密码没给主机：打开「新建主机」对话框并预填，用户补个地址就行
    void prefillNewHost(const QString &user, const QString &password);

protected:
    void closeEvent(QCloseEvent *e) override;

private slots:
    void onNewHost();
    void onEditHost();
    void onDeleteHost();
    void onConnect();
    void onTreeActivated(QTreeWidgetItem *item, int column);
    void onTreeContextMenu(const QPoint &pos);
    void onTabCloseRequested(int index);
    void onTabChanged(int index);
    void onDisconnectCurrent();
    void onOpenFilePanel();
    void onOpenTunnelPanel();

private:
    void buildUi();
    void rebuildTree();
    void addHostNode(QTreeWidgetItem *parent, const Host &h);
    QString selectedHostId() const;
    void openSession(const Host &h, const QString *passwordOverride = nullptr,
                     const QString *passphraseOverride = nullptr);
    void closeSession(int sessionId, bool removeTab = true);
    Session *sessionById(int id);
    Session *currentSession();
    SshWorker::Params makeParams(const Host &h, const QString &password,
                                 const QString &passphrase) const;
    bool resolveCredentials(const Host &h, QString *password, QString *passphrase);
    void saveUiState();
    void restoreUiState();
    void updateStatus();

    QTreeWidget *m_tree = nullptr;
    QTabWidget *m_tabs = nullptr;
    QLabel *m_statusLabel = nullptr;
    bool m_imeEnabled = false;

    QHash<int, Session *> m_sessions;
    int m_nextSessionId = 1;
    int m_newHostCounter = 0;
};
