#pragma once

#include "core/Host.h"
#include "core/SshWorker.h"
#include "core/Tunnel.h"

#include <QDialog>
#include <QList>

class QTableWidget;
class QComboBox;
class QLineEdit;
class QSpinBox;
class QLabel;

// 端口转发管理：列出规则、启停单条、全部停止。规则随主机保存。
class TunnelPanel : public QDialog
{
    Q_OBJECT

public:
    TunnelPanel(QWidget *parent, const Host &host, const SshWorker::Params &params);

    // 序列化为 JSON 字符串（存进 hosts.json 的 ui 段）
    QString serialize() const;

private slots:
    void addRule();
    void removeRule();
    void toggleSelected();
    void stopAll();
    void onRunnerState(bool running, const QString &message);

private:
    void buildUi();
    void rebuildTable();
    void loadRules(const QString &json);
    TunnelRule ruleFromRow(int row) const;

    Host m_host;
    SshWorker::Params m_params;
    QList<TunnelRule> m_rules;
    QList<TunnelRunner *> m_runners;

    QTableWidget *m_table = nullptr;
    QComboBox *m_type = nullptr;
    QLineEdit *m_bindHost = nullptr;
    QSpinBox *m_bindPort = nullptr;
    QLineEdit *m_targetHost = nullptr;
    QSpinBox *m_targetPort = nullptr;
    QLabel *m_status = nullptr;
};
