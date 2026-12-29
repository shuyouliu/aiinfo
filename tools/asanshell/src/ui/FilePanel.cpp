#include "ui/FilePanel.h"

#include "core/Store.h"

#include <QApplication>
#include <QCheckBox>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSplitter>
#include <QStandardPaths>
#include <QTableWidget>
#include <QVBoxLayout>

namespace {

QString sizeText(qint64 bytes)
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

QString remoteJoin(const QString &dir, const QString &name)
{
    if (dir.endsWith('/'))
        return dir + name;
    return dir + "/" + name;
}

} // namespace

FilePanel::FilePanel(QWidget *parent, SftpClient *sftp, const QString &title)
    : QDialog(parent), m_sftp(sftp)
{
    buildUi(title);

    connect(m_sftp, &SftpClient::opened, this, &FilePanel::onOpened);
    connect(m_sftp, &SftpClient::dirListed, this, &FilePanel::onDirListed);
    connect(m_sftp, &SftpClient::failed, this, &FilePanel::onFailed);
    connect(m_sftp, &SftpClient::operationDone, this, &FilePanel::onOpDone);
    connect(m_sftp, &SftpClient::transferProgress, this, &FilePanel::onProgress);
    connect(m_sftp, &SftpClient::transferFinished, this, &FilePanel::onFinished);

    // 本地目录先取上次用过的，其次下载目录，最后 home
    m_localDir = Store::instance().value(QStringLiteral("sftp.localDir"));
    if (m_localDir.isEmpty() || !QDir(m_localDir).exists()) {
        m_localDir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
        if (m_localDir.isEmpty())
            m_localDir = QDir::homePath();
    }
    m_localPath->setText(QDir::toNativeSeparators(m_localDir));
    refreshLocal();

    setBusy(true, QStringLiteral("正在连接 SFTP..."));
    m_sftp->open();
}

void FilePanel::buildUi(const QString &title)
{
    setWindowTitle(QStringLiteral("文件传输 - %1").arg(title));
    resize(1080, 640);

    m_localTable = new QTableWidget(0, 3);
    m_localTable->setHorizontalHeaderLabels({QStringLiteral("名称"), QStringLiteral("大小"),
                                             QStringLiteral("修改时间")});
    m_localTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_localTable->verticalHeader()->setVisible(false);
    m_localTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_localTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_localTable->setEditTriggers(QAbstractItemView::NoEditTriggers);

    m_remoteTable = new QTableWidget(0, 4);
    m_remoteTable->setHorizontalHeaderLabels({QStringLiteral("名称"), QStringLiteral("大小"),
                                              QStringLiteral("修改时间"), QStringLiteral("权限")});
    m_remoteTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_remoteTable->verticalHeader()->setVisible(false);
    m_remoteTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_remoteTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_remoteTable->setEditTriggers(QAbstractItemView::NoEditTriggers);

    m_localPath = new QLineEdit;
    m_remotePath = new QLineEdit;

    m_followBox = new QCheckBox(QStringLiteral("跟随远程目录"));
    m_followBox->setChecked(true);
    m_followBox->setToolTip(QStringLiteral(
        "勾选后，远程切换目录时本地自动切到与它配对过的目录；\n"
        "每次手动调整本地目录都会被记住，下次进入同一个远程目录直接复用。"));

    auto *localUpBtn = new QPushButton(QStringLiteral("上级"));
    auto *remoteUpBtn = new QPushButton(QStringLiteral("上级"));

    auto *localBar = new QHBoxLayout;
    localBar->addWidget(m_localPath, 1);
    localBar->addWidget(localUpBtn);
    localBar->addWidget(m_followBox);

    auto *remoteBar = new QHBoxLayout;
    remoteBar->addWidget(m_remotePath, 1);
    remoteBar->addWidget(remoteUpBtn);

    auto *left = new QWidget;
    auto *leftLayout = new QVBoxLayout(left);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->addWidget(new QLabel(QStringLiteral("本地")));
    leftLayout->addLayout(localBar);
    leftLayout->addWidget(m_localTable, 1);

    auto *right = new QWidget;
    auto *rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->addWidget(new QLabel(QStringLiteral("远程")));
    rightLayout->addLayout(remoteBar);
    rightLayout->addWidget(m_remoteTable, 1);

    auto *splitter = new QSplitter(Qt::Horizontal);
    splitter->addWidget(left);
    splitter->addWidget(right);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);

    m_uploadBtn = new QPushButton(QStringLiteral("上传 →"));
    m_downloadBtn = new QPushButton(QStringLiteral("← 下载"));
    auto *mkdirBtn = new QPushButton(QStringLiteral("新建目录"));
    auto *renameBtn = new QPushButton(QStringLiteral("重命名"));
    auto *removeBtn = new QPushButton(QStringLiteral("删除"));
    auto *closeBtn = new QPushButton(QStringLiteral("关闭"));

    m_progress = new QProgressBar;
    m_progress->setRange(0, 100);
    m_progress->setValue(0);
    m_progress->setMaximumWidth(220);

    m_status = new QLabel(QStringLiteral("就绪"));

    auto *bottom = new QHBoxLayout;
    bottom->addWidget(m_uploadBtn);
    bottom->addWidget(m_downloadBtn);
    bottom->addSpacing(12);
    bottom->addWidget(mkdirBtn);
    bottom->addWidget(renameBtn);
    bottom->addWidget(removeBtn);
    bottom->addSpacing(12);
    bottom->addWidget(m_status, 1);
    bottom->addWidget(m_progress);
    bottom->addWidget(closeBtn);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(splitter, 1);
    layout->addLayout(bottom);

    connect(localUpBtn, &QPushButton::clicked, this, &FilePanel::localUp);
    connect(remoteUpBtn, &QPushButton::clicked, this, &FilePanel::remoteUp);
    connect(m_localPath, &QLineEdit::returnPressed, this, &FilePanel::refreshLocal);
    connect(m_remotePath, &QLineEdit::returnPressed, this, &FilePanel::refreshRemote);
    connect(m_localTable, &QTableWidget::cellDoubleClicked, this, &FilePanel::localActivated);
    connect(m_remoteTable, &QTableWidget::cellDoubleClicked, this, &FilePanel::remoteActivated);
    connect(m_uploadBtn, &QPushButton::clicked, this, &FilePanel::uploadSelected);
    connect(m_downloadBtn, &QPushButton::clicked, this, &FilePanel::downloadSelected);
    connect(mkdirBtn, &QPushButton::clicked, this, &FilePanel::makeRemoteDir);
    connect(removeBtn, &QPushButton::clicked, this, &FilePanel::removeRemote);
    connect(renameBtn, &QPushButton::clicked, this, &FilePanel::renameRemote);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
}

void FilePanel::setBusy(bool busy, const QString &text)
{
    if (!text.isEmpty())
        m_status->setText(text);
    m_uploadBtn->setEnabled(!busy);
    m_downloadBtn->setEnabled(!busy);
}

void FilePanel::onOpened(const QString &home)
{
    // 起点优先级：
    //   1) 终端当前目录（最贴合"我正在哪"）
    //   2) 当前本地目录唯一配对过的远程目录（左右两边能配套）
    //   3) 这台主机上次停留的目录
    //   4) 登录 home
    QString start = m_initialDir;
    if (start.isEmpty() && !m_localDir.isEmpty())
        start = Store::instance().remoteForLocal(m_localDir);
    if (start.isEmpty() && !m_hostKey.isEmpty())
        start = Store::instance().value(QStringLiteral("sftp.remoteDir:") + m_hostKey);
    if (start.isEmpty())
        start = home;
    m_remoteDir = start;
    m_remotePath->setText(start);
    setBusy(false, QStringLiteral("已连接"));
    m_sftp->listDir(start);
}

void FilePanel::onDirListed(const QString &path, const QVector<SftpClient::Entry> &entries)
{
    m_remoteDir = path;
    m_remotePath->setText(path);
    // 按主机记住停在这里，下次打开先回到这里
    if (!m_hostKey.isEmpty())
        Store::instance().setValue(QStringLiteral("sftp.remoteDir:") + m_hostKey, path);

    // 远程换目录时，把本地切到曾经搭配过的目录
    if (m_followBox && m_followBox->isChecked())
        syncLocalToRemote(path);

    m_remoteEntries = entries;
    m_remoteNames.clear();

    m_remoteTable->setRowCount(0);
    for (const auto &e : entries) {
        const int row = m_remoteTable->rowCount();
        m_remoteTable->insertRow(row);
        const QString display = e.isDir ? e.name + "/" : e.name;
        m_remoteTable->setItem(row, 0, new QTableWidgetItem(display));
        m_remoteTable->setItem(row, 1, new QTableWidgetItem(e.isDir ? QStringLiteral("<目录>")
                                                                    : sizeText(e.size)));
        m_remoteTable->setItem(row, 2, new QTableWidgetItem(
                                           e.mtime.isValid() ? e.mtime.toString("yyyy-MM-dd HH:mm")
                                                             : QString()));
        m_remoteTable->setItem(row, 3, new QTableWidgetItem(e.perms));
        m_remoteNames << e.name;
    }
    setBusy(false, QStringLiteral("已列出 %1 项").arg(entries.size()));
}

void FilePanel::onFailed(const QString &error)
{
    setBusy(false);
    m_status->setText(error);
    QMessageBox::warning(this, QStringLiteral("SFTP"), error);
}

void FilePanel::onOpDone(const QString &what)
{
    m_status->setText(what);
    refreshRemote();
}

void FilePanel::onProgress(const QString &id, qint64 done, qint64 total)
{
    Q_UNUSED(id);
    if (total > 0)
        m_progress->setValue(static_cast<int>(done * 100 / total));
}

void FilePanel::onFinished(const QString &id, bool ok, const QString &msg)
{
    Q_UNUSED(id);
    m_progress->setValue(ok ? 100 : 0);
    m_status->setText(msg);
    setBusy(false);
    if (ok)
        refreshRemote();
}

void FilePanel::syncLocalToRemote(const QString &remote)
{
    const QString want = Store::instance().localForRemote(remote);
    if (want.isEmpty() || !QDir(want).exists())
        return;
    if (QDir::cleanPath(want) == QDir::cleanPath(m_localDir))
        return;
    m_localPath->setText(QDir::toNativeSeparators(want));
    refreshLocal();
}

void FilePanel::refreshLocal()
{
    QString dir = QDir::fromNativeSeparators(m_localPath->text().trimmed());
    if (dir.isEmpty())
        dir = QDir::homePath();
    QDir d(dir);
    if (!d.exists()) {
        m_status->setText(QStringLiteral("本地目录不存在：%1").arg(dir));
        return;
    }
    m_localDir = d.absolutePath();
    m_localPath->setText(QDir::toNativeSeparators(m_localDir));
    Store::instance().setValue(QStringLiteral("sftp.localDir"), m_localDir);
    // 记住"这个远程目录 ↔ 这个本地目录"的搭配，下次再来就直接切过去
    if (!m_remoteDir.isEmpty())
        Store::instance().rememberDirPair(m_remoteDir, m_localDir);

    m_localNames.clear();
    m_localTable->setRowCount(0);

    const QFileInfoList list = d.entryInfoList(QDir::Dirs | QDir::Files | QDir::NoDot,
                                               QDir::DirsFirst | QDir::Name);
    for (const auto &fi : list) {
        const int row = m_localTable->rowCount();
        m_localTable->insertRow(row);
        m_localTable->setItem(row, 0, new QTableWidgetItem(
                                          fi.isDir() ? fi.fileName() + "/" : fi.fileName()));
        m_localTable->setItem(row, 1, new QTableWidgetItem(
                                          fi.isDir() ? QStringLiteral("<目录>")
                                                     : sizeText(fi.size())));
        m_localTable->setItem(row, 2, new QTableWidgetItem(
                                          fi.lastModified().toString("yyyy-MM-dd HH:mm")));
        m_localNames << fi.fileName();
    }
}

void FilePanel::refreshRemote()
{
    const QString p = m_remotePath->text().trimmed();
    if (p.isEmpty())
        return;
    setBusy(true, QStringLiteral("正在读取远程目录..."));
    m_sftp->listDir(p);
}

void FilePanel::localUp()
{
    QDir d(m_localDir);
    if (d.cdUp()) {
        m_localPath->setText(QDir::toNativeSeparators(d.absolutePath()));
        refreshLocal();
    }
}

void FilePanel::remoteUp()
{
    QString p = m_remoteDir;
    while (p.endsWith('/') && p.size() > 1)
        p.chop(1);
    const int idx = p.lastIndexOf('/');
    if (idx > 0)
        p = p.left(idx);
    else
        p = "/";
    m_remotePath->setText(p);
    refreshRemote();
}

void FilePanel::localActivated(int row, int col)
{
    Q_UNUSED(col);
    if (row < 0 || row >= m_localNames.size())
        return;
    const QString path = m_localDir + "/" + m_localNames.at(row);
    if (QFileInfo(path).isDir()) {
        m_localPath->setText(QDir::toNativeSeparators(path));
        refreshLocal();
    }
}

void FilePanel::remoteActivated(int row, int col)
{
    Q_UNUSED(col);
    if (row < 0 || row >= m_remoteEntries.size())
        return;
    const auto &e = m_remoteEntries.at(row);
    if (e.isDir) {
        m_remotePath->setText(remoteJoin(m_remoteDir, e.name));
        refreshRemote();
    }
}

QString FilePanel::selectedLocalFile() const
{
    const int row = m_localTable->currentRow();
    if (row < 0 || row >= m_localNames.size())
        return {};
    const QString path = m_localDir + "/" + m_localNames.at(row);
    return QFileInfo(path).isFile() ? path : QString();
}

QString FilePanel::selectedRemoteName() const
{
    const int row = m_remoteTable->currentRow();
    if (row < 0 || row >= m_remoteNames.size())
        return {};
    return m_remoteNames.at(row);
}

QString FilePanel::selectedRemoteFull() const
{
    const QString n = selectedRemoteName();
    if (n.isEmpty())
        return {};
    return remoteJoin(m_remoteDir, n);
}

void FilePanel::uploadSelected()
{
    const QString local = selectedLocalFile();
    if (local.isEmpty()) {
        m_status->setText(QStringLiteral("请先在左侧选中一个文件"));
        return;
    }
    const QString remote = remoteJoin(m_remoteDir, QFileInfo(local).fileName());
    setBusy(true, QStringLiteral("正在上传 %1 ...").arg(QFileInfo(local).fileName()));
    m_sftp->uploadFile(local, remote);
}

void FilePanel::downloadSelected()
{
    const QString name = selectedRemoteName();
    if (name.isEmpty()) {
        m_status->setText(QStringLiteral("请先在右侧选中一个文件"));
        return;
    }
    const int row = m_remoteTable->currentRow();
    if (row >= 0 && row < m_remoteEntries.size() && m_remoteEntries.at(row).isDir) {
        m_status->setText(QStringLiteral("暂不支持整目录下载，请进入目录后逐个下载"));
        return;
    }

    QString localPath = m_localDir + "/" + name;
    if (QFileInfo::exists(localPath)) {
        QFileInfo fi(localPath);
        const QString base = fi.completeBaseName();
        const QString suffix = fi.suffix().isEmpty() ? QString() : "." + fi.suffix();
        localPath = m_localDir + "/" + base + ".remote" + suffix;
    }
    setBusy(true, QStringLiteral("正在下载 %1 ...").arg(name));
    m_sftp->downloadFile(remoteJoin(m_remoteDir, name), localPath);
}

void FilePanel::makeRemoteDir()
{
    bool ok = false;
    const QString name = QInputDialog::getText(this, QStringLiteral("新建目录"),
                                               QStringLiteral("目录名："), QLineEdit::Normal,
                                               QString(), &ok);
    if (!ok || name.trimmed().isEmpty())
        return;
    m_sftp->makeDir(remoteJoin(m_remoteDir, name.trimmed()));
}

void FilePanel::removeRemote()
{
    const QString name = selectedRemoteName();
    if (name.isEmpty())
        return;
    const int row = m_remoteTable->currentRow();
    const bool isDir = (row >= 0 && row < m_remoteEntries.size()) && m_remoteEntries.at(row).isDir;

    const auto ret = QMessageBox::question(
        this, QStringLiteral("确认删除"),
        QStringLiteral("确定删除远程 %1 吗？%2")
            .arg(name, isDir ? QStringLiteral("\n目录会被递归删除。") : QString()));
    if (ret != QMessageBox::Yes)
        return;

    setBusy(true, QStringLiteral("正在删除 %1 ...").arg(name));
    m_sftp->removePath(remoteJoin(m_remoteDir, name), isDir);
}

void FilePanel::renameRemote()
{
    const QString name = selectedRemoteName();
    if (name.isEmpty())
        return;
    bool ok = false;
    const QString newName = QInputDialog::getText(this, QStringLiteral("重命名"),
                                                  QStringLiteral("新名称："), QLineEdit::Normal,
                                                  name, &ok);
    if (!ok || newName.trimmed().isEmpty() || newName == name)
        return;
    m_sftp->renamePath(remoteJoin(m_remoteDir, name), remoteJoin(m_remoteDir, newName.trimmed()));
}
