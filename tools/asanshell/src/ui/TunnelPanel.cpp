#include "ui/TunnelPanel.h"

#include "core/Store.h"

#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>

TunnelPanel::TunnelPanel(QWidget *parent, const Host &host, const SshWorker::Params &params)
    : QDialog(parent), m_host(host), m_params(params)
{
    buildUi();
    loadRules(Store::instance().value("tunnels:" + host.id));
    rebuildTable();
}

void TunnelPanel::buildUi()
{
    setWindowTitle(QStringLiteral("SSH 隧道 - %1").arg(m_host.displayName()));
    resize(860, 520);

    m_table = new QTableWidget(0, 5);
    m_table->setHorizontalHeaderLabels({QStringLiteral("类型"), QStringLiteral("监听地址"),
                                        QStringLiteral("端口"), QStringLiteral("目标"),
                                        QStringLiteral("状态")});
    m_table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    m_table->verticalHeader()->setVisible(false);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);

    auto *box = new QGroupBox(QStringLiteral("新增规则"));
    m_type = new QComboBox;
    m_type->addItem(QStringLiteral("本地转发 (-L)"), TunnelRule::Local);
    m_type->addItem(QStringLiteral("动态代理 SOCKS5 (-D)"), TunnelRule::Dynamic);
    m_type->addItem(QStringLiteral("远程转发 (-R)"), TunnelRule::Remote);

    m_bindHost = new QLineEdit(QStringLiteral("127.0.0.1"));
    m_bindPort = new QSpinBox;
    m_bindPort->setRange(1, 65535);
    m_bindPort->setValue(8080);
    m_targetHost = new QLineEdit(QStringLiteral("127.0.0.1"));
    m_targetPort = new QSpinBox;
    m_targetPort->setRange(1, 65535);
    m_targetPort->setValue(80);

    auto *form = new QFormLayout(box);
    form->addRow(QStringLiteral("类型"), m_type);
    auto *bindRow = new QHBoxLayout;
    bindRow->addWidget(m_bindHost, 2);
    bindRow->addWidget(new QLabel(QStringLiteral(":")));
    bindRow->addWidget(m_bindPort, 1);
    form->addRow(QStringLiteral("监听"), bindRow);
    auto *targetRow = new QHBoxLayout;
    targetRow->addWidget(m_targetHost, 2);
    targetRow->addWidget(new QLabel(QStringLiteral(":")));
    targetRow->addWidget(m_targetPort, 1);
    form->addRow(QStringLiteral("目标"), targetRow);

    auto *addBtn = new QPushButton(QStringLiteral("添加"));
    form->addRow(QString(), addBtn);

    // 动态代理没有明确目标，禁用目标输入
    connect(m_type, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        const bool dynamic = m_type->currentData().toInt() == TunnelRule::Dynamic;
        m_targetHost->setEnabled(!dynamic);
        m_targetPort->setEnabled(!dynamic);
    });

    auto *startBtn = new QPushButton(QStringLiteral("启动 / 停止选中"));
    auto *delBtn = new QPushButton(QStringLiteral("删除选中"));
    auto *stopAllBtn = new QPushButton(QStringLiteral("全部停止"));
    auto *closeBtn = new QPushButton(QStringLiteral("关闭"));

    m_status = new QLabel(QStringLiteral("提示：隧道使用独立 SSH 连接，断开终端不影响隧道。"));

    auto *bottom = new QHBoxLayout;
    bottom->addWidget(startBtn);
    bottom->addWidget(delBtn);
    bottom->addWidget(stopAllBtn);
    bottom->addStretch(1);
    bottom->addWidget(closeBtn);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_table, 1);
    layout->addWidget(box);
    layout->addWidget(m_status);
    layout->addLayout(bottom);

    connect(addBtn, &QPushButton::clicked, this, &TunnelPanel::addRule);
    connect(delBtn, &QPushButton::clicked, this, &TunnelPanel::removeRule);
    connect(startBtn, &QPushButton::clicked, this, &TunnelPanel::toggleSelected);
    connect(stopAllBtn, &QPushButton::clicked, this, &TunnelPanel::stopAll);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
}

QString TunnelPanel::serialize() const
{
    QJsonArray arr;
    for (const auto &r : m_rules) {
        QJsonObject o;
        o["type"] = static_cast<int>(r.type);
        o["bindHost"] = r.bindHost;
        o["bindPort"] = r.bindPort;
        o["targetHost"] = r.targetHost;
        o["targetPort"] = r.targetPort;
        arr.append(o);
    }
    return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

void TunnelPanel::loadRules(const QString &json)
{
    if (json.isEmpty())
        return;
    const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8());
    if (!doc.isArray())
        return;
    for (const auto &v : doc.array()) {
        const QJsonObject o = v.toObject();
        TunnelRule r;
        r.type = static_cast<TunnelRule::Type>(o.value("type").toInt());
        r.bindHost = o.value("bindHost").toString("127.0.0.1");
        r.bindPort = o.value("bindPort").toInt(8080);
        r.targetHost = o.value("targetHost").toString();
        r.targetPort = o.value("targetPort").toInt(80);
        m_rules.append(r);
    }
}

void TunnelPanel::rebuildTable()
{
    m_table->setRowCount(0);
    for (int i = 0; i < m_rules.size(); ++i) {
        const TunnelRule &r = m_rules.at(i);
        m_table->insertRow(i);

        QString typeText;
        switch (r.type) {
        case TunnelRule::Local: typeText = "-L 本地"; break;
        case TunnelRule::Dynamic: typeText = "-D 代理"; break;
        case TunnelRule::Remote: typeText = "-R 远程"; break;
        }

        m_table->setItem(i, 0, new QTableWidgetItem(typeText));
        m_table->setItem(i, 1, new QTableWidgetItem(r.bindHost));
        m_table->setItem(i, 2, new QTableWidgetItem(QString::number(r.bindPort)));
        m_table->setItem(i, 3, new QTableWidgetItem(
                                   r.type == TunnelRule::Dynamic ? QStringLiteral("(SOCKS5)")
                                                                 : QStringLiteral("%1:%2")
                                                                       .arg(r.targetHost)
                                                                       .arg(r.targetPort)));

        bool running = false;
        for (auto *runner : m_runners) {
            if (runner && runner->rule().bindPort == r.bindPort
                && runner->rule().type == r.type)
                running = true;
        }
        auto *st = new QTableWidgetItem(running ? QStringLiteral("运行中")
                                                : QStringLiteral("已停止"));
        st->setForeground(running ? QColor(0x2e, 0x7d, 0x32) : QColor(0x9e, 0x9e, 0x9e));
        m_table->setItem(i, 4, st);
    }
}

void TunnelPanel::addRule()
{
    TunnelRule r;
    r.type = static_cast<TunnelRule::Type>(m_type->currentData().toInt());
    r.bindHost = m_bindHost->text().trimmed();
    if (r.bindHost.isEmpty())
        r.bindHost = QStringLiteral("127.0.0.1");
    r.bindPort = m_bindPort->value();
    r.targetHost = m_targetHost->text().trimmed();
    r.targetPort = m_targetPort->value();

    if (r.type != TunnelRule::Dynamic && r.targetHost.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("参数不完整"),
                             QStringLiteral("请填写目标地址"));
        return;
    }

    for (const auto &x : m_rules) {
        if (x.type == r.type && x.bindPort == r.bindPort && x.bindHost == r.bindHost) {
            QMessageBox::warning(this, QStringLiteral("规则重复"),
                                 QStringLiteral("已有相同监听端口的同类规则"));
            return;
        }
    }

    m_rules.append(r);
    rebuildTable();
    Store::instance().setValue("tunnels:" + m_host.id, serialize());
    Store::instance().save();
}

void TunnelPanel::removeRule()
{
    const int row = m_table->currentRow();
    if (row < 0 || row >= m_rules.size())
        return;
    m_rules.removeAt(row);
    rebuildTable();
    Store::instance().setValue("tunnels:" + m_host.id, serialize());
    Store::instance().save();
}

void TunnelPanel::toggleSelected()
{
    const int row = m_table->currentRow();
    if (row < 0 || row >= m_rules.size())
        return;
    const TunnelRule rule = m_rules.at(row);

    // 已有运行中的同规则 → 停止
    for (int i = 0; i < m_runners.size(); ++i) {
        TunnelRunner *runner = m_runners.at(i);
        if (runner && runner->rule().type == rule.type
            && runner->rule().bindPort == rule.bindPort) {
            runner->stop();
            runner->deleteLater();
            m_runners.removeAt(i);
            m_status->setText(QStringLiteral("已停止：%1").arg(rule.describe()));
            rebuildTable();
            return;
        }
    }

    auto *runner = new TunnelRunner(m_params, rule, this);
    connect(runner, &TunnelRunner::stateChanged, this, &TunnelPanel::onRunnerState);
    m_runners.append(runner);
    runner->start();
    m_status->setText(QStringLiteral("正在启动：%1").arg(rule.describe()));
}

void TunnelPanel::onRunnerState(bool running, const QString &message)
{
    m_status->setText(message);
    rebuildTable();
    if (!running && message.startsWith(QStringLiteral("运行中")) == false)
        return;
}

void TunnelPanel::stopAll()
{
    for (auto *runner : m_runners) {
        if (runner) {
            runner->stop();
            runner->deleteLater();
        }
    }
    m_runners.clear();
    m_status->setText(QStringLiteral("已全部停止"));
    rebuildTable();
}
