#pragma once

#include "core/SftpClient.h"

#include <QDialog>
#include <QString>

class QLineEdit;
class QCheckBox;
class QTableWidget;
class QProgressBar;
class QLabel;
class QPushButton;

// SFTP 文件传输面板：左边本地、右边远端，支持上传下载、新建目录、删除、重命名。
class FilePanel : public QDialog
{
    Q_OBJECT

public:
    FilePanel(QWidget *parent, SftpClient *sftp, const QString &title);

    // 指定打开时进入的远端目录（一般是终端当前所在目录），空串表示用登录 home
    void setInitialRemoteDir(const QString &dir) { m_initialDir = dir; }
    // 主机标识，用来按主机记住上次停留的远端目录
    void setHostKey(const QString &key) { m_hostKey = key; }

private slots:
    void onOpened(const QString &home);
    void onDirListed(const QString &path, const QVector<SftpClient::Entry> &entries);
    void onFailed(const QString &error);
    void onOpDone(const QString &what);
    void onProgress(const QString &id, qint64 done, qint64 total);
    void onFinished(const QString &id, bool ok, const QString &msg);

    void refreshLocal();
    void refreshRemote();
    void syncLocalToRemote(const QString &remote);
    void localUp();
    void remoteUp();
    void localActivated(int row, int col);
    void remoteActivated(int row, int col);
    void uploadSelected();
    void downloadSelected();
    void makeRemoteDir();
    void removeRemote();
    void renameRemote();

private:
    void buildUi(const QString &title);
    QString selectedLocalFile() const;
    QString selectedRemoteName() const;
    QString selectedRemoteFull() const;
    void setBusy(bool busy, const QString &text = QString());

    SftpClient *m_sftp = nullptr;
    QLineEdit *m_localPath = nullptr;
    QLineEdit *m_remotePath = nullptr;
    QCheckBox *m_followBox = nullptr;
    QTableWidget *m_localTable = nullptr;
    QTableWidget *m_remoteTable = nullptr;
    QProgressBar *m_progress = nullptr;
    QLabel *m_status = nullptr;
    QPushButton *m_uploadBtn = nullptr;
    QPushButton *m_downloadBtn = nullptr;

    QString m_localDir;
    QString m_remoteDir;
    QString m_initialDir;
    QString m_hostKey;
    QStringList m_localNames;     // 与本地表格行一一对应
    QStringList m_remoteNames;
    QVector<SftpClient::Entry> m_remoteEntries;
};
