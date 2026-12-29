#pragma once

#include "core/Host.h"

#include <QHash>
#include <QString>
#include <QStringList>

// 主机库与设置持久化。
// hosts.json 放在 %APPDATA%/asanShell/ 下，密码字段是 DPAPI 密文。
class Store
{
public:
    static Store &instance();

    bool load();
    bool save() const;

    const HostList &hosts() const { return m_hosts; }
    HostList &hostsMutable() { return m_hosts; }

    Host *find(const QString &id);
    const Host *find(const QString &id) const;
    void upsert(const Host &h);
    void remove(const QString &id);

    QStringList groups() const;

    // 已知主机指纹（TOFU）：key = "地址:端口"
    QString knownFingerprint(const QString &endpoint) const;
    void rememberFingerprint(const QString &endpoint, const QString &fingerprint);

    QString value(const QString &key, const QString &def = QString()) const;
    void setValue(const QString &key, const QString &v);

    // 远程目录 ↔ 本地目录的配对记忆。
    // 精确命中直接返回；没有精确命中就逐级往上找最近的已记录祖先，
    // 把剩余部分拼到祖先的本地目录后面。都找不到返回空串。
    QString localForRemote(const QString &remote) const;
    void rememberDirPair(const QString &remote, const QString &local);

    // 反向查：这个本地目录唯一配对过的远程目录；没有或多命中都返回空
    QString remoteForLocal(const QString &local) const;

    QString dataDir() const;
    QString configPath() const;

private:
    Store() = default;

    HostList m_hosts;
    QHash<QString, QString> m_knownHosts;
    QHash<QString, QString> m_ui;
};
