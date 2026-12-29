#pragma once

#include "core/SshSession.h"

#include <QByteArray>
#include <QMutex>
#include <QObject>
#include <QString>

class QTimer;
class QThread;

// 一个 SSH 终端会话。对象被 moveToThread 到独立线程，
// 内部的 QTimer 以固定周期做非阻塞 IO，避免任何 UI 卡顿。
class SshWorker : public QObject
{
    Q_OBJECT

public:
    struct Params
    {
        QString hostId;
        QString address;
        quint16 port = 22;
        QString user;
        QString password;
        QString keyPath;
        QString passphrase;
        QString knownFingerprint;
        QString term = QStringLiteral("xterm-256color");
        int cols = 100;
        int rows = 30;
    };

    explicit SshWorker(QObject *parent = nullptr);
    ~SshWorker() override;

    void setParams(const Params &p) { m_params = p; }

    // 线程安全：任意线程可调用
    void postWrite(const QByteArray &data);
    void postResize(int cols, int rows);
    void requestStop();

signals:
    void ready(const QString &fingerprint, bool newHostKey);
    void failed(const QString &error);
    void output(const QByteArray &data);
    void closed(const QString &reason);

public slots:
    void start();
    void stop();

private slots:
    void pollOnce();

private:
    void flushPendingWrites();
    void applyPendingResize();
    void emitClosedOnce(const QString &reason);

    Params m_params;
    SshSession m_ssh;
    QTimer *m_timer = nullptr;

    mutable QMutex m_mutex;
    QByteArray m_pendingWrite;
    int m_pendingCols = -1;
    int m_pendingRows = -1;
    bool m_stopRequested = false;
    bool m_closedEmitted = false;

    bool m_running = false;
    qint64 m_lastKeepAlive = 0;
    char m_readBuf[65536];
};
