#pragma once

#include "core/SshWorker.h"

#include <QDateTime>
#include <QObject>
#include <QString>
#include <QVector>

class QThread;
class SftpInternal;

// SFTP 客户端：使用独立的 SSH 连接与独立的线程，避免大文件传输阻塞终端。
class SftpClient : public QObject
{
    Q_OBJECT

public:
    struct Entry
    {
        QString name;
        bool isDir = false;
        bool isLink = false;
        qint64 size = 0;
        QDateTime mtime;
        QString perms;
    };

    explicit SftpClient(QObject *parent = nullptr);
    ~SftpClient() override;

    void configure(const SshWorker::Params &p);

    // 以下方法可在任意线程调用（内部投递到 SFTP 线程执行）
    void open();
    void close();
    void listDir(const QString &path);
    void makeDir(const QString &path);
    void removePath(const QString &path, bool recursive);
    void renamePath(const QString &from, const QString &to);
    void downloadFile(const QString &remote, const QString &local);
    void uploadFile(const QString &local, const QString &remote);

signals:
    void opened(const QString &homeDir);
    void failed(const QString &error);
    void dirListed(const QString &path, const QVector<SftpClient::Entry> &entries);
    void operationDone(const QString &what);
    void transferProgress(const QString &id, qint64 done, qint64 total);
    void transferFinished(const QString &id, bool ok, const QString &msg);

private:
    QThread *m_thread = nullptr;
    SftpInternal *m_internal = nullptr;
};

Q_DECLARE_METATYPE(SftpClient::Entry)
Q_DECLARE_METATYPE(QVector<SftpClient::Entry>)
