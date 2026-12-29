#include "core/Tunnel.h"

#include "core/SshSession.h"

#include <libssh/libssh.h>

#include <QHostAddress>
#include <QMetaObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
#include <QTimer>

#include <cstring>
#include <memory>

QString TunnelRule::describe() const
{
    switch (type) {
    case Local:
        return QStringLiteral("本地转发  %1:%2 → %3:%4")
            .arg(bindHost).arg(bindPort).arg(targetHost).arg(targetPort);
    case Dynamic:
        return QStringLiteral("动态代理  %1:%2 (SOCKS5)").arg(bindHost).arg(bindPort);
    case Remote:
        return QStringLiteral("远程转发  %1:%2 → %3:%4")
            .arg(bindHost).arg(bindPort).arg(targetHost).arg(targetPort);
    }
    return {};
}

namespace {

// 一条转发链路上的连接
struct ForwardConn
{
    QTcpSocket *sock = nullptr;
    ssh_channel channel = nullptr;
    QByteArray toRemote;        // 尚未写给远端的缓冲
    // SOCKS5 握手状态
    int socksStage = 0;         // 0=等待greeting 1=等待request 2=转发中 3=失败
    QByteArray socksBuf;
};

constexpr int kPumpIntervalMs = 5;

} // namespace

// 这条 SSH 连接只服务于一条隧道规则
class TunnelInternal : public QObject
{
public:
    TunnelInternal(TunnelRunner *owner, const SshWorker::Params &p, const TunnelRule &r)
        : m_owner(owner), m_params(p), m_rule(r) {}

    ~TunnelInternal() override { shutdown(); }

    void shutdown()
    {
        if (m_shutdownDone)
            return;
        m_shutdownDone = true;

        for (auto &c : m_conns)
            closeConn(c);
        m_conns.clear();

        if (m_server) {
            m_server->close();
            delete m_server;
            m_server = nullptr;
        }
        if (m_remoteListening) {
            const QByteArray bind = m_rule.bindHost.toUtf8();
            ssh_channel_cancel_forward(m_session, bind.constData(), m_rule.bindPort);
            m_remoteListening = false;
        }
        m_timer.reset();
        m_ssh.disconnect();
        emit m_owner->stateChanged(false, QStringLiteral("已停止"));
    }

    void start()
    {
        QString fp;
        const auto accept = [](const QString &, bool changed) { return !changed; };
        if (!m_ssh.connectTo(m_params.address, m_params.port, m_params.user,
                             m_params.knownFingerprint, accept, &fp)) {
            emit m_owner->stateChanged(false, QStringLiteral("连接失败：%1").arg(m_ssh.errorString()));
            return;
        }
        if (!m_ssh.authenticate(m_params.user, m_params.password,
                                m_params.keyPath, m_params.passphrase)) {
            emit m_owner->stateChanged(false, QStringLiteral("认证失败：%1").arg(m_ssh.errorString()));
            return;
        }

        m_session = static_cast<ssh_session>(m_ssh.rawSession());

        if (m_rule.type == TunnelRule::Remote) {
            if (!startRemote()) {
                emit m_owner->stateChanged(false, QStringLiteral("远程转发建立失败：%1")
                                                        .arg(m_ssh.errorString()));
                return;
            }
        } else {
            if (!startLocalServer()) {
                emit m_owner->stateChanged(false, QStringLiteral("本地端口监听失败：%1").arg(m_lastListenError));
                return;
            }
        }

        m_timer = std::make_unique<QTimer>();
        m_timer->setInterval(kPumpIntervalMs);
        QObject::connect(m_timer.get(), &QTimer::timeout, [this]() { pump(); });
        m_timer->start();

        emit m_owner->stateChanged(true, QStringLiteral("运行中"));
    }

    bool startLocalServer()
    {
        m_server = new QTcpServer(this);
        const QHostAddress addr(m_rule.bindHost.isEmpty() ? QStringLiteral("127.0.0.1")
                                                          : m_rule.bindHost);
        if (!m_server->listen(addr, static_cast<quint16>(m_rule.bindPort))) {
            m_lastListenError = m_server->errorString();
            return false;
        }
        QObject::connect(m_server, &QTcpServer::newConnection, [this]() {
            while (m_server->hasPendingConnections()) {
                QTcpSocket *sock = m_server->nextPendingConnection();
                ForwardConn conn;
                conn.sock = sock;
                conn.socksStage = (m_rule.type == TunnelRule::Dynamic) ? 0 : 2;
                conn.channel = nullptr;
                m_conns.append(conn);
                if (m_rule.type == TunnelRule::Local) {
                    if (!openForward(m_conns.last(), m_rule.targetHost, m_rule.targetPort))
                        closeConn(m_conns.last());
                }
            }
        });
        return true;
    }

    bool startRemote()
    {
        const QByteArray bind = m_rule.bindHost.toUtf8();
        int boundPort = 0;
        if (ssh_channel_listen_forward(m_session, bind.constData(), m_rule.bindPort,
                                       &boundPort) != SSH_OK)
            return false;
        m_remoteListening = true;
        return true;
    }

    bool openForward(ForwardConn &conn, const QString &host, int port)
    {
        conn.channel = ssh_channel_new(m_session);
        if (!conn.channel)
            return false;
        const QByteArray h = host.toUtf8();
        const QByteArray src = QStringLiteral("127.0.0.1").toUtf8();
        if (ssh_channel_open_forward(conn.channel, h.constData(), port,
                                     src.constData(), 0) != SSH_OK) {
            ssh_channel_free(conn.channel);
            conn.channel = nullptr;
            return false;
        }
        ssh_channel_set_blocking(conn.channel, 0);
        return true;
    }

    void closeConn(ForwardConn &conn)
    {
        if (conn.channel) {
            if (ssh_channel_is_open(conn.channel)) {
                ssh_channel_send_eof(conn.channel);
                ssh_channel_close(conn.channel);
            }
            ssh_channel_free(conn.channel);
            conn.channel = nullptr;
        }
        if (conn.sock) {
            conn.sock->disconnect();
            conn.sock->deleteLater();
            conn.sock = nullptr;
        }
    }

    // SOCKS5：返回 true 表示握手仍在继续（不要读远端）
    bool handleSocks(ForwardConn &conn)
    {
        conn.socksBuf.append(conn.sock->readAll());

        if (conn.socksStage == 0) {
            if (conn.socksBuf.size() < 2)
                return true;
            const int nMethods = static_cast<unsigned char>(conn.socksBuf.at(1));
            if (conn.socksBuf.size() < 2 + nMethods)
                return true;
            // 只支持 无认证
            conn.sock->write(QByteArray("\x05\x00", 2));
            conn.socksBuf.clear();
            conn.socksStage = 1;
            return true;
        }

        if (conn.socksStage == 1) {
            if (conn.socksBuf.size() < 5)
                return true;
            if (static_cast<unsigned char>(conn.socksBuf.at(0)) != 0x05) {
                conn.socksStage = 3;
                return true;
            }
            const int cmd = static_cast<unsigned char>(conn.socksBuf.at(1));
            const int atyp = static_cast<unsigned char>(conn.socksBuf.at(3));
            if (cmd != 0x01) {
                conn.sock->write(QByteArray("\x05\x07\x00\x01\x00\x00\x00\x00\x00\x00", 10));
                conn.socksStage = 3;
                return true;
            }

            QString host;
            int need = 0;
            int portOffset = 0;
            if (atyp == 0x01) {
                need = 4;
                if (conn.socksBuf.size() < 4 + need + 2)
                    return true;
                const auto *p = reinterpret_cast<const unsigned char *>(conn.socksBuf.constData() + 4);
                host = QStringLiteral("%1.%2.%3.%4").arg(p[0]).arg(p[1]).arg(p[2]).arg(p[3]);
                portOffset = 8;
            } else if (atyp == 0x03) {
                if (conn.socksBuf.size() < 5)
                    return true;
                const int len = static_cast<unsigned char>(conn.socksBuf.at(4));
                if (conn.socksBuf.size() < 5 + len + 2)
                    return true;
                host = QString::fromUtf8(conn.socksBuf.constData() + 5, len);
                portOffset = 5 + len;
            } else if (atyp == 0x04) {
                if (conn.socksBuf.size() < 4 + 16 + 2)
                    return true;
                QHostAddress a;
                a.setAddress(reinterpret_cast<const quint8 *>(conn.socksBuf.constData() + 4));
                host = a.toString();
                portOffset = 20;
            } else {
                conn.socksStage = 3;
                return true;
            }

            const auto *pp = reinterpret_cast<const unsigned char *>(conn.socksBuf.constData() + portOffset);
            const int port = (pp[0] << 8) | pp[1];

            if (!openForward(conn, host, port)) {
                conn.sock->write(QByteArray("\x05\x05\x00\x01\x00\x00\x00\x00\x00\x00", 10));
                conn.socksStage = 3;
                return true;
            }

            conn.sock->write(QByteArray("\x05\x00\x00\x01\x00\x00\x00\x00\x00\x00", 10));
            conn.socksBuf.clear();
            conn.socksStage = 2;
            return true;
        }

        return false;
    }

    void pump()
    {
        if (!m_session)
            return;

        // 远端转发的入站连接
        if (m_remoteListening) {
            while (true) {
                int destPort = 0;
                ssh_channel ch = ssh_channel_accept_forward(m_session, 0, &destPort);
                if (!ch)
                    break;
                QTcpSocket *sock = new QTcpSocket();
                sock->connectToHost(m_rule.targetHost, static_cast<quint16>(m_rule.targetPort));
                ForwardConn conn;
                conn.sock = sock;
                conn.channel = ch;
                conn.socksStage = 2;
                ssh_channel_set_blocking(ch, 0);
                m_conns.append(conn);
            }
        }

        for (int i = m_conns.size() - 1; i >= 0; --i) {
            ForwardConn &conn = m_conns[i];
            bool dead = false;

            if (!conn.sock) {
                dead = true;
            } else {
                if (m_rule.type == TunnelRule::Dynamic && conn.socksStage != 2) {
                    if (conn.sock->bytesAvailable() > 0) {
                        if (handleSocks(conn) && conn.socksStage == 3)
                            dead = true;
                    }
                    if (conn.sock->state() != QAbstractSocket::ConnectedState
                        && conn.socksStage != 3)
                        dead = true;
                    if (dead) {
                        closeConn(conn);
                        m_conns.removeAt(i);
                    }
                    continue;
                }

                // 本地 → 远端
                if (conn.sock->bytesAvailable() > 0)
                    conn.toRemote.append(conn.sock->readAll());

                if (!conn.toRemote.isEmpty() && conn.channel) {
                    const int n = ssh_channel_write(conn.channel, conn.toRemote.constData(),
                                                    static_cast<uint32_t>(conn.toRemote.size()));
                    if (n > 0)
                        conn.toRemote.remove(0, n);
                    else if (n < 0)
                        dead = true;
                }

                // 远端 → 本地
                if (conn.channel) {
                    while (true) {
                        const int avail = ssh_channel_poll(conn.channel, 0);
                        if (avail <= 0)
                            break;
                        char buf[65536];
                        const int want = avail > static_cast<int>(sizeof(buf))
                                             ? static_cast<int>(sizeof(buf)) : avail;
                        const int n = ssh_channel_read_nonblocking(conn.channel, buf, want, 0);
                        if (n <= 0)
                            break;
                        conn.sock->write(buf, n);
                    }
                    if (ssh_channel_is_eof(conn.channel))
                        dead = true;
                }

                if (conn.sock->state() != QAbstractSocket::ConnectedState)
                    dead = true;
            }

            if (dead) {
                closeConn(conn);
                m_conns.removeAt(i);
            }
        }
    }

private:
    TunnelRunner *m_owner;
    SshWorker::Params m_params;
    TunnelRule m_rule;
    SshSession m_ssh;
    ssh_session m_session = nullptr;
    QTcpServer *m_server = nullptr;
    bool m_remoteListening = false;
    bool m_shutdownDone = false;
    QVector<ForwardConn> m_conns;
    std::unique_ptr<QTimer> m_timer;
    QString m_lastListenError;
};

// ============================ TunnelRunner ============================

TunnelRunner::TunnelRunner(const SshWorker::Params &sshParams, const TunnelRule &rule,
                           QObject *parent)
    : QObject(parent), m_rule(rule), m_params(sshParams)
{
    m_thread = new QThread(this);
    m_thread->setObjectName(QStringLiteral("tunnel-%1").arg(rule.bindPort));
    m_thread->start();

    m_internal = new TunnelInternal(this, sshParams, rule);
    m_internal->moveToThread(m_thread);
    connect(m_thread, &QThread::finished, m_internal, &QObject::deleteLater);
}

TunnelRunner::~TunnelRunner()
{
    if (m_internal)
        stop();
    if (m_thread) {
        m_thread->quit();
        m_thread->wait(2000);
    }
}

void TunnelRunner::start()
{
    if (!m_internal)
        return;
    auto *w = m_internal;
    QMetaObject::invokeMethod(w, [w]() { w->start(); }, Qt::QueuedConnection);
}

void TunnelRunner::stop()
{
    if (!m_internal)
        return;
    auto *w = m_internal;
    QMetaObject::invokeMethod(w, [w]() { w->shutdown(); }, Qt::QueuedConnection);
}
