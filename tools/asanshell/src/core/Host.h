#pragma once

#include <QString>
#include <QStringList>
#include <QJsonObject>
#include <QList>

// 一台主机的配置。密码/口令以 DPAPI 密文（base64）存储，见 Secret。
struct Host
{
    QString id;                          // 稳定唯一标识（uuid）
    QString name;                        // 显示名
    QString address;                     // 主机名或 IP
    quint16 port = 22;
    QString user;
    QString passwordEnc;                 // base64(DPAPI)
    QString keyPath;                     // 私钥文件路径（可选）
    QString passphraseEnc;               // base64(DPAPI)，私钥口令
    QString group;                       // 分组名，空表示根
    QString note;
    QString proxyJump;                   // 跳板机 id（可选，暂时保留）
    QStringList tags;

    bool isValid() const { return !address.isEmpty(); }
    QString displayName() const { return name.isEmpty() ? (user + "@" + address) : name; }
    QString endpoint() const { return QStringLiteral("%1@%2:%3").arg(user, address).arg(port); }

    QJsonObject toJson() const;
    static Host fromJson(const QJsonObject &o);
};

using HostList = QList<Host>;
