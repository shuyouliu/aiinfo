#include "ui/HostDialog.h"

#include "core/Secret.h"
#include "core/SshSession.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QThread>
#include <QUuid>
#include <QVBoxLayout>

HostDialog::HostDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("主机"));
    buildUi();
}

void HostDialog::buildUi()
{
    auto *form = new QFormLayout;

    m_name = new QLineEdit;
    m_name->setPlaceholderText(QStringLiteral("留空则显示 用户@地址"));
    form->addRow(QStringLiteral("名称"), m_name);

    m_group = new QLineEdit;
    m_group->setPlaceholderText(QStringLiteral("可选，用于在左侧分组"));
    form->addRow(QStringLiteral("分组"), m_group);

    m_address = new QLineEdit;
    m_address->setPlaceholderText(QStringLiteral("IP 或域名"));
    form->addRow(QStringLiteral("地址"), m_address);

    m_port = new QSpinBox;
    m_port->setRange(1, 65535);
    m_port->setValue(22);
    form->addRow(QStringLiteral("端口"), m_port);

    m_user = new QLineEdit;
    m_user->setPlaceholderText(QStringLiteral("root"));
    form->addRow(QStringLiteral("用户名"), m_user);

    m_auth = new QComboBox;
    m_auth->addItem(QStringLiteral("密码"), 0);
    m_auth->addItem(QStringLiteral("私钥文件"), 1);
    form->addRow(QStringLiteral("认证方式"), m_auth);

    m_password = new QLineEdit;
    m_password->setEchoMode(QLineEdit::Password);
    form->addRow(QStringLiteral("密码"), m_password);

    auto *keyRow = new QHBoxLayout;
    m_keyPath = new QLineEdit;
    m_keyPath->setPlaceholderText(QStringLiteral("例如 C:/Users/you/.ssh/id_rsa"));
    auto *browse = new QPushButton(QStringLiteral("浏览"));
    keyRow->addWidget(m_keyPath, 1);
    keyRow->addWidget(browse);
    form->addRow(QStringLiteral("私钥"), keyRow);

    m_passphrase = new QLineEdit;
    m_passphrase->setEchoMode(QLineEdit::Password);
    form->addRow(QStringLiteral("私钥口令"), m_passphrase);

    m_savePassword = new QCheckBox(QStringLiteral("保存到本机（DPAPI 加密，仅当前 Windows 账户可解）"));
    m_savePassword->setChecked(true);
    form->addRow(QString(), m_savePassword);

    m_note = new QLineEdit;
    m_note->setPlaceholderText(QStringLiteral("备注"));
    form->addRow(QStringLiteral("备注"), m_note);

    m_testResult = new QLabel;
    m_testResult->setWordWrap(true);
    form->addRow(QString(), m_testResult);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    // 不依赖 Qt 自带翻译文件，直接给定中文按钮文本
    if (auto *ok = buttons->button(QDialogButtonBox::Ok))
        ok->setText(QStringLiteral("保存"));
    if (auto *cancel = buttons->button(QDialogButtonBox::Cancel))
        cancel->setText(QStringLiteral("取消"));
    m_testBtn = buttons->addButton(QStringLiteral("测试连接"), QDialogButtonBox::ActionRole);
    m_testBtn->setAutoDefault(false);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_auth, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &HostDialog::onAuthChanged);
    connect(browse, &QPushButton::clicked, this, [this]() {
        const QString f = QFileDialog::getOpenFileName(this, QStringLiteral("选择私钥文件"));
        if (!f.isEmpty())
            m_keyPath->setText(f);
    });
    connect(m_testBtn, &QPushButton::clicked, this, &HostDialog::onTest);

    resize(520, 460);
    onAuthChanged();
}

void HostDialog::onAuthChanged()
{
    const bool useKey = m_auth->currentData().toInt() == 1;
    m_password->setEnabled(!useKey);
    m_keyPath->setEnabled(useKey);
    m_passphrase->setEnabled(useKey);
}

void HostDialog::setHost(const Host &h, const QString &plainPassword, const QString &plainPassphrase)
{
    m_host = h;
    if (m_host.id.isEmpty())
        m_host.id = QUuid::createUuid().toString(QUuid::WithoutBraces);

    m_name->setText(h.name);
    m_group->setText(h.group);
    m_address->setText(h.address);
    m_port->setValue(h.port);
    m_user->setText(h.user);
    m_auth->setCurrentIndex(h.keyPath.isEmpty() ? 0 : 1);
    m_password->setText(plainPassword);
    m_keyPath->setText(h.keyPath);
    m_passphrase->setText(plainPassphrase);
    m_note->setText(h.note);
    m_savePassword->setChecked(!h.passwordEnc.isEmpty() || plainPassword.isEmpty());
    onAuthChanged();
}

Host HostDialog::host() const
{
    Host h = m_host;
    h.name = m_name->text().trimmed();
    h.group = m_group->text().trimmed();
    h.address = m_address->text().trimmed();
    h.port = static_cast<quint16>(m_port->value());
    h.user = m_user->text().trimmed();
    h.keyPath = (m_auth->currentData().toInt() == 1) ? m_keyPath->text().trimmed() : QString();
    h.passphraseEnc = Secret::protect(m_passphrase->text());
    h.note = m_note->text().trimmed();
    h.passwordEnc = m_savePassword->isChecked() ? Secret::protect(m_password->text())
                                                : QString();
    return h;
}

QString HostDialog::plainPassword() const
{
    return m_password->text();
}

QString HostDialog::plainPassphrase() const
{
    return m_passphrase->text();
}

void HostDialog::showTestResult(bool ok, const QString &message)
{
    m_testResult->setStyleSheet(ok ? "color:#2e7d32;" : "color:#c62828;");
    m_testResult->setText(message);
    m_testBtn->setEnabled(true);
}

void HostDialog::onTest()
{
    const Host h = host();
    if (h.address.isEmpty()) {
        showTestResult(false, QStringLiteral("请先填写地址"));
        return;
    }

    m_testBtn->setEnabled(false);
    m_testResult->setStyleSheet("color:#616161;");
    m_testResult->setText(QStringLiteral("正在连接..."));

    const QString password = m_password->text();
    const QString passphrase = m_passphrase->text();
    const QString keyPath = h.keyPath;
    const QString user = h.user;
    const QString address = h.address;
    const quint16 port = h.port;

    QThread *t = QThread::create([this, address, port, user, password, keyPath, passphrase]() {
        SshSession s;
        QString fp;
        const auto accept = [](const QString &, bool) { return true; };
        QString msg;
        bool ok = false;
        if (!s.connectTo(address, port, user, QString(), accept, &fp)) {
            msg = QStringLiteral("连接失败：%1").arg(s.errorString());
        } else if (!s.authenticate(user, password, keyPath, passphrase)) {
            msg = QStringLiteral("认证失败：%1").arg(s.errorString());
        } else {
            ok = true;
            msg = QStringLiteral("连接成功，主机指纹 %1").arg(fp);
        }
        s.disconnect();
        QMetaObject::invokeMethod(this, [this, ok, msg]() { showTestResult(ok, msg); },
                                  Qt::QueuedConnection);
    });
    connect(t, &QThread::finished, t, &QObject::deleteLater);
    t->start();
}
