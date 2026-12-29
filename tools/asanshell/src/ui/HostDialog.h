#pragma once

#include "core/Host.h"

#include <QDialog>

class QLineEdit;
class QSpinBox;
class QComboBox;
class QCheckBox;
class QLabel;
class QPushButton;

// 新建 / 编辑主机。密码在 accept() 时由调用方加密保存。
class HostDialog : public QDialog
{
    Q_OBJECT

public:
    explicit HostDialog(QWidget *parent = nullptr);

    void setHost(const Host &h, const QString &plainPassword, const QString &plainPassphrase);
    Host host() const;
    QString plainPassword() const;
    QString plainPassphrase() const;

signals:
    void testRequested(const Host &h, const QString &password, const QString &passphrase);

public slots:
    void showTestResult(bool ok, const QString &message);

private slots:
    void onAuthChanged();
    void onTest();

private:
    void buildUi();
    void fillFromHost();

    Host m_host;

    QLineEdit *m_name = nullptr;
    QLineEdit *m_group = nullptr;
    QLineEdit *m_address = nullptr;
    QSpinBox *m_port = nullptr;
    QLineEdit *m_user = nullptr;
    QComboBox *m_auth = nullptr;
    QLineEdit *m_password = nullptr;
    QLineEdit *m_keyPath = nullptr;
    QLineEdit *m_passphrase = nullptr;
    QLineEdit *m_note = nullptr;
    QCheckBox *m_savePassword = nullptr;
    QLabel *m_testResult = nullptr;
    QPushButton *m_testBtn = nullptr;
};
