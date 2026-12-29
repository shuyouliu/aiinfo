#include "core/SftpClient.h"

#include "core/SshSession.h"

#include <libssh/libssh.h>
#include <libssh/sftp.h>

#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QMetaObject>
#include <QThread>
#include <QVector>

#include <algorithm>
#include <fcntl.h>
#include <sys/stat.h>

#ifndef S_IFLNK
#  define S_IFLNK 0xA000
#endif
#ifndef S_IFDIR
#  define S_IFDIR 0x4000
#endif

namespace {

QString permsString(sftp_attributes attr)
{
    QString s;
    const mode_t m = attr->permissions;
    s.append((m & S_IFDIR) ? 'd' : ((m & S_IFLNK) ? 'l' : '-'));
    const char rwx[] = "rwx";
    for (int i = 0; i < 9; ++i)
        s.append((m & (1u << (8 - i))) ? rwx[i % 3] : '-');
    return s;
}

QString humanSize(qint64 bytes)
{
    const char *units[] = {"B", "KB", "MB", "GB", "TB"};
    double v = static_cast<double>(bytes);
    int i = 0;
    while (v >= 1024.0 && i < 4) {
        v /= 1024.0;
        ++i;
    }
    return QString::number(v, 'f', i == 0 ? 0 : 1) + " " + units[i];
}

} // namespace

// 真正干活的对象，运行在独立线程里
class SftpInternal : public QObject
{
public:
    SftpInternal(SftpClient *owner, const SshWorker::Params &p)
        : m_owner(owner), m_params(p) {}

    ~SftpInternal() override { shutdown(); }

    void shutdown()
    {
        if (m_sftp) {
            sftp_free(m_sftp);
            m_sftp = nullptr;
        }
        m_ssh.disconnect();
    }

    bool ensureOpen(QString *err)
    {
        if (m_sftp)
            return true;

        QString fp;
        const auto accept = [](const QString &, bool changed) { return !changed; };
        if (!m_ssh.connectTo(m_params.address, m_params.port, m_params.user,
                             m_params.knownFingerprint, accept, &fp)) {
            *err = m_ssh.errorString();
            return false;
        }
        if (!m_ssh.authenticate(m_params.user, m_params.password,
                                m_params.keyPath, m_params.passphrase)) {
            *err = m_ssh.errorString();
            return false;
        }

        m_sftp = sftp_new(static_cast<ssh_session>(m_ssh.rawSession()));
        if (!m_sftp) {
            *err = QStringLiteral("无法创建 SFTP 会话");
            return false;
        }
        if (sftp_init(m_sftp) != SSH_OK) {
            *err = QStringLiteral("SFTP 初始化失败: %1").arg(sftpError());
            sftp_free(m_sftp);
            m_sftp = nullptr;
            return false;
        }
        return true;
    }

    void open()
    {
        QString err;
        if (!ensureOpen(&err)) {
            emit m_owner->failed(err);
            return;
        }
        QString home = QStringLiteral("/");
        char *canon = sftp_canonicalize_path(m_sftp, ".");
        if (canon) {
            home = QString::fromUtf8(canon);
            ssh_string_free_char(canon);
        }
        emit m_owner->opened(home);
    }

    void listDir(const QString &path)
    {
        QString err;
        if (!ensureOpen(&err)) {
            emit m_owner->failed(err);
            return;
        }

        sftp_dir dir = sftp_opendir(m_sftp, path.toUtf8().constData());
        if (!dir) {
            emit m_owner->failed(QStringLiteral("无法打开目录 %1：%2").arg(path, sftpError()));
            return;
        }

        QVector<SftpClient::Entry> list;
        while (sftp_attributes attr = sftp_readdir(m_sftp, dir)) {
            const QString name = QString::fromUtf8(attr->name);
            if (name != "." && name != "..") {
                SftpClient::Entry e;
                e.name = name;
                e.isDir = (attr->permissions & S_IFDIR) != 0;
                e.isLink = (attr->permissions & S_IFLNK) != 0;
                e.size = static_cast<qint64>(attr->size);
                e.mtime = QDateTime::fromSecsSinceEpoch(static_cast<qint64>(attr->mtime));
                e.perms = permsString(attr);
                list.append(e);
            }
            sftp_attributes_free(attr);
        }
        sftp_closedir(dir);

        std::sort(list.begin(), list.end(), [](const auto &a, const auto &b) {
            if (a.isDir != b.isDir)
                return a.isDir;
            return a.name.localeAwareCompare(b.name) < 0;
        });

        emit m_owner->dirListed(path, list);
    }

    void makeDir(const QString &path)
    {
        QString err;
        if (!ensureOpen(&err)) { emit m_owner->failed(err); return; }
        if (sftp_mkdir(m_sftp, path.toUtf8().constData(), 0755) != SSH_OK)
            emit m_owner->failed(QStringLiteral("创建目录失败：%1").arg(sftpError()));
        else
            emit m_owner->operationDone(QStringLiteral("已创建目录 %1").arg(path));
    }

    void removePath(const QString &path, bool recursive)
    {
        QString err;
        if (!ensureOpen(&err)) { emit m_owner->failed(err); return; }
        if (removeRecursive(path, recursive))
            emit m_owner->operationDone(QStringLiteral("已删除 %1").arg(path));
        else
            emit m_owner->failed(QStringLiteral("删除失败：%1").arg(sftpError()));
    }

    bool removeRecursive(const QString &path, bool recursive)
    {
        sftp_attributes attr = sftp_lstat(m_sftp, path.toUtf8().constData());
        if (!attr)
            return false;
        const bool isDir = (attr->permissions & S_IFDIR) != 0;
        sftp_attributes_free(attr);

        if (isDir) {
            if (!recursive)
                return sftp_rmdir(m_sftp, path.toUtf8().constData()) == SSH_OK;
            sftp_dir dir = sftp_opendir(m_sftp, path.toUtf8().constData());
            if (!dir)
                return false;
            QStringList children;
            while (sftp_attributes a = sftp_readdir(m_sftp, dir)) {
                const QString n = QString::fromUtf8(a->name);
                if (n != "." && n != "..")
                    children << n;
                sftp_attributes_free(a);
            }
            sftp_closedir(dir);
            for (const auto &c : children) {
                if (!removeRecursive(path + "/" + c, true))
                    return false;
            }
            return sftp_rmdir(m_sftp, path.toUtf8().constData()) == SSH_OK;
        }
        return sftp_unlink(m_sftp, path.toUtf8().constData()) == SSH_OK;
    }

    void renamePath(const QString &from, const QString &to)
    {
        QString err;
        if (!ensureOpen(&err)) { emit m_owner->failed(err); return; }
        if (sftp_rename(m_sftp, from.toUtf8().constData(), to.toUtf8().constData()) != SSH_OK)
            emit m_owner->failed(QStringLiteral("重命名失败：%1").arg(sftpError()));
        else
            emit m_owner->operationDone(QStringLiteral("已重命名为 %1").arg(to));
    }

    void downloadFile(const QString &remote, const QString &local)
    {
        const QString id = remote;
        QString err;
        if (!ensureOpen(&err)) {
            emit m_owner->transferFinished(id, false, err);
            return;
        }

        sftp_attributes attr = sftp_stat(m_sftp, remote.toUtf8().constData());
        if (!attr) {
            emit m_owner->transferFinished(id, false,
                                           QStringLiteral("无法读取远端文件信息：%1").arg(sftpError()));
            return;
        }
        const qint64 total = static_cast<qint64>(attr->size);
        sftp_attributes_free(attr);

        sftp_file rf = sftp_open(m_sftp, remote.toUtf8().constData(), O_RDONLY, 0);
        if (!rf) {
            emit m_owner->transferFinished(id, false,
                                           QStringLiteral("打开远端文件失败：%1").arg(sftpError()));
            return;
        }

        QFile lf(local);
        if (!lf.open(QIODevice::WriteOnly)) {
            sftp_close(rf);
            emit m_owner->transferFinished(id, false,
                                           QStringLiteral("无法写入本地文件：%1").arg(local));
            return;
        }

        QByteArray buf(65536, Qt::Uninitialized);
        qint64 done = 0;
        QElapsedTimer tick;
        tick.start();
        bool ok = true;
        QString msg;

        while (true) {
            const ssize_t n = sftp_read(rf, buf.data(), static_cast<size_t>(buf.size()));
            if (n == 0)
                break;
            if (n < 0) {
                ok = false;
                msg = QStringLiteral("读取失败：%1").arg(sftpError());
                break;
            }
            if (lf.write(buf.constData(), n) != n) {
                ok = false;
                msg = QStringLiteral("写入本地磁盘失败（空间不足？）");
                break;
            }
            done += n;
            if (tick.elapsed() > 60) {
                tick.restart();
                emit m_owner->transferProgress(id, done, total);
            }
        }

        lf.close();
        sftp_close(rf);
        emit m_owner->transferProgress(id, done, total);
        emit m_owner->transferFinished(
            id, ok,
            ok ? QStringLiteral("下载完成：%1（%2）")
                     .arg(QFileInfo(local).fileName(), humanSize(done))
               : msg);
    }

    void uploadFile(const QString &local, const QString &remote)
    {
        const QString id = remote;
        QString err;
        if (!ensureOpen(&err)) {
            emit m_owner->transferFinished(id, false, err);
            return;
        }

        QFile lf(local);
        if (!lf.open(QIODevice::ReadOnly)) {
            emit m_owner->transferFinished(id, false,
                                           QStringLiteral("无法读取本地文件：%1").arg(local));
            return;
        }
        const qint64 total = lf.size();

        sftp_file rf = sftp_open(m_sftp, remote.toUtf8().constData(),
                                 O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (!rf) {
            lf.close();
            emit m_owner->transferFinished(id, false,
                                           QStringLiteral("创建远端文件失败：%1").arg(sftpError()));
            return;
        }

        QByteArray buf(65536, Qt::Uninitialized);
        qint64 done = 0;
        QElapsedTimer tick;
        tick.start();
        bool ok = true;
        QString msg;

        while (true) {
            const qint64 n = lf.read(buf.data(), buf.size());
            if (n <= 0)
                break;
            qint64 off = 0;
            while (off < n) {
                const ssize_t w = sftp_write(rf, buf.constData() + off,
                                             static_cast<size_t>(n - off));
                if (w <= 0) {
                    ok = false;
                    msg = QStringLiteral("写入远端失败：%1").arg(sftpError());
                    break;
                }
                off += w;
            }
            if (!ok)
                break;
            done += n;
            if (tick.elapsed() > 60) {
                tick.restart();
                emit m_owner->transferProgress(id, done, total);
            }
        }

        sftp_close(rf);
        lf.close();
        emit m_owner->transferProgress(id, done, total);
        emit m_owner->transferFinished(
            id, ok,
            ok ? QStringLiteral("上传完成：%1（%2）")
                     .arg(QFileInfo(local).fileName(), humanSize(done))
               : msg);
    }

    QString sftpError() const
    {
        if (m_sftp) {
            const int code = sftp_get_error(m_sftp);
            if (code != 0) {
                const char *msg = ssh_get_error(static_cast<ssh_session>(m_ssh.rawSession()));
                if (msg && *msg)
                    return QString::fromUtf8(msg);
                return QStringLiteral("错误码 %1").arg(code);
            }
        }
        return m_ssh.errorString();
    }

private:
    SftpClient *m_owner;
    SshWorker::Params m_params;
    SshSession m_ssh;
    sftp_session m_sftp = nullptr;
};

// ============================ SftpClient ============================

SftpClient::SftpClient(QObject *parent)
    : QObject(parent)
{
    m_thread = new QThread(this);
    m_thread->setObjectName(QStringLiteral("sftp"));
    m_thread->start();
}

SftpClient::~SftpClient()
{
    if (m_thread) {
        m_thread->quit();
        m_thread->wait(3000);
    }
}

void SftpClient::configure(const SshWorker::Params &p)
{
    if (m_internal)
        return;
    m_internal = new SftpInternal(this, p);
    m_internal->moveToThread(m_thread);
    connect(m_thread, &QThread::finished, m_internal, &QObject::deleteLater);
}

void SftpClient::open()
{
    if (!m_internal)
        return;
    auto *w = m_internal;
    QMetaObject::invokeMethod(w, [w]() { w->open(); }, Qt::QueuedConnection);
}

void SftpClient::close()
{
    if (!m_internal)
        return;
    auto *w = m_internal;
    QMetaObject::invokeMethod(w, [w]() { w->shutdown(); }, Qt::QueuedConnection);
}

void SftpClient::listDir(const QString &path)
{
    if (!m_internal)
        return;
    auto *w = m_internal;
    QMetaObject::invokeMethod(w, [w, path]() { w->listDir(path); }, Qt::QueuedConnection);
}

void SftpClient::makeDir(const QString &path)
{
    if (!m_internal)
        return;
    auto *w = m_internal;
    QMetaObject::invokeMethod(w, [w, path]() { w->makeDir(path); }, Qt::QueuedConnection);
}

void SftpClient::removePath(const QString &path, bool recursive)
{
    if (!m_internal)
        return;
    auto *w = m_internal;
    QMetaObject::invokeMethod(w, [w, path, recursive]() { w->removePath(path, recursive); },
                              Qt::QueuedConnection);
}

void SftpClient::renamePath(const QString &from, const QString &to)
{
    if (!m_internal)
        return;
    auto *w = m_internal;
    QMetaObject::invokeMethod(w, [w, from, to]() { w->renamePath(from, to); },
                              Qt::QueuedConnection);
}

void SftpClient::downloadFile(const QString &remote, const QString &local)
{
    if (!m_internal)
        return;
    auto *w = m_internal;
    QMetaObject::invokeMethod(w, [w, remote, local]() { w->downloadFile(remote, local); },
                              Qt::QueuedConnection);
}

void SftpClient::uploadFile(const QString &local, const QString &remote)
{
    if (!m_internal)
        return;
    auto *w = m_internal;
    QMetaObject::invokeMethod(w, [w, local, remote]() { w->uploadFile(local, remote); },
                              Qt::QueuedConnection);
}
