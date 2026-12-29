#pragma once

#include "core/SshWorker.h"

#include <QObject>
#include <QString>

class QThread;
class TunnelInternal;

// 单条端口转发规则
struct TunnelRule
{
    enum Type { Local = 0, Dynamic = 1, Remote = 2 };

    Type type = Local;
    QString bindHost = QStringLiteral("127.0.0.1");   // 本地监听地址 / 远端监听地址
    int bindPort = 8080;
    QString targetHost;                                // Local/Remote 的目标主机
    int targetPort = 80;
    bool enabled = false;

    QString describe() const;
};

// 隧道运行器：每条规则一条独立 SSH 连接、一个独立线程，互不影响，也不影响终端。
class TunnelRunner : public QObject
{
    Q_OBJECT

public:
    explicit TunnelRunner(const SshWorker::Params &sshParams, const TunnelRule &rule,
                          QObject *parent = nullptr);
    ~TunnelRunner() override;

    void start();
    void stop();
    const TunnelRule &rule() const { return m_rule; }

signals:
    void stateChanged(bool running, const QString &message);

private:
    QThread *m_thread = nullptr;
    TunnelInternal *m_internal = nullptr;
    TunnelRule m_rule;
    SshWorker::Params m_params;
};
