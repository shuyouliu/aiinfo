#include "core/Store.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

Store &Store::instance()
{
    static Store s;
    return s;
}

QString Store::dataDir() const
{
    QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (base.isEmpty())
        base = QDir::homePath() + "/.asanshell";

    // Qt 会拼成 <组织>/<应用>；两者同名时会出现 asanShell/asanShell 双层目录，
    // 这里折叠成单层，数据都放在 %APPDATA%\asanShell 下。
    const QString org = QCoreApplication::organizationName();
    const QString app = QCoreApplication::applicationName();
    if (!org.isEmpty() && org == app && base.endsWith(QLatin1Char('/') + org))
        base.chop(org.size() + 1);

    // 兼容早期版本产生的双层目录：如果新位置没数据、老位置有，就搬过来
    const QString legacy = base + QLatin1Char('/') + app;
    if (!QFile::exists(base + QStringLiteral("/hosts.json"))
        && QFile::exists(legacy + QStringLiteral("/hosts.json"))) {
        QDir().mkpath(base);
        for (const QString &name : {QStringLiteral("hosts.json"), QStringLiteral("asanshell.log")}) {
            const QString from = legacy + QLatin1Char('/') + name;
            if (QFile::exists(from))
                QFile::rename(from, base + QLatin1Char('/') + name);
        }
    }

    QDir d(base);
    if (!d.exists())
        d.mkpath(".");
    return base;
}

QString Store::configPath() const
{
    return dataDir() + "/hosts.json";
}

bool Store::load()
{
    QFile f(configPath());
    if (!f.exists())
        return true;
    if (!f.open(QIODevice::ReadOnly))
        return false;

    const QByteArray raw = f.readAll();
    f.close();

    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject())
        return false;

    const QJsonObject root = doc.object();

    m_hosts.clear();
    const QJsonArray hosts = root.value("hosts").toArray();
    for (const auto &v : hosts)
        m_hosts.append(Host::fromJson(v.toObject()));

    m_knownHosts.clear();
    const QJsonObject kh = root.value("knownHosts").toObject();
    for (auto it = kh.begin(); it != kh.end(); ++it)
        m_knownHosts.insert(it.key(), it.value().toString());

    m_ui.clear();
    const QJsonObject ui = root.value("ui").toObject();
    for (auto it = ui.begin(); it != ui.end(); ++it)
        m_ui.insert(it.key(), it.value().toString());

    return true;
}

bool Store::save() const
{
    QJsonArray hosts;
    for (const auto &h : m_hosts)
        hosts.append(h.toJson());

    QJsonObject kh;
    for (auto it = m_knownHosts.begin(); it != m_knownHosts.end(); ++it)
        kh.insert(it.key(), it.value());

    QJsonObject ui;
    for (auto it = m_ui.begin(); it != m_ui.end(); ++it)
        ui.insert(it.key(), it.value());

    QJsonObject root;
    root["version"] = 1;
    root["hosts"] = hosts;
    root["knownHosts"] = kh;
    root["ui"] = ui;

    QSaveFile f(configPath());
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    return f.commit();
}

Host *Store::find(const QString &id)
{
    for (auto &h : m_hosts)
        if (h.id == id)
            return &h;
    return nullptr;
}

const Host *Store::find(const QString &id) const
{
    for (const auto &h : m_hosts)
        if (h.id == id)
            return &h;
    return nullptr;
}

void Store::upsert(const Host &h)
{
    for (auto &x : m_hosts) {
        if (x.id == h.id) {
            x = h;
            return;
        }
    }
    m_hosts.append(h);
}

void Store::remove(const QString &id)
{
    for (int i = 0; i < m_hosts.size(); ++i) {
        if (m_hosts.at(i).id == id) {
            m_hosts.removeAt(i);
            return;
        }
    }
}

QStringList Store::groups() const
{
    QStringList out;
    for (const auto &h : m_hosts) {
        if (!h.group.isEmpty() && !out.contains(h.group))
            out << h.group;
    }
    out.sort();
    return out;
}

QString Store::knownFingerprint(const QString &endpoint) const
{
    return m_knownHosts.value(endpoint);
}

void Store::rememberFingerprint(const QString &endpoint, const QString &fingerprint)
{
    m_knownHosts.insert(endpoint, fingerprint);
}

QString Store::value(const QString &key, const QString &def) const
{
    return m_ui.value(key, def);
}

void Store::setValue(const QString &key, const QString &v)
{
    m_ui.insert(key, v);
}

namespace {
const char *kPairPrefix = "sftp.pair:";
}

// 反查：某个本地目录配对过哪些远程目录。只有唯一命中才算数——
// 同一个本地目录常被多个远程目录共用，多命中时猜哪个都会错。
QString Store::remoteForLocal(const QString &local) const
{
    if (local.isEmpty())
        return QString();
    const QString want = QDir::cleanPath(local);
    const QString prefix = QLatin1String(kPairPrefix);
    QString found;
    for (auto it = m_ui.constBegin(); it != m_ui.constEnd(); ++it) {
        if (!it.key().startsWith(prefix))
            continue;
        if (QDir::cleanPath(it.value()) != want)
            continue;
        if (!found.isEmpty())
            return QString();
        found = it.key().mid(prefix.size());
    }
    return found;
}

QString Store::localForRemote(const QString &remote) const
{
    if (remote.isEmpty())
        return QString();

    QString probe = remote;
    while (probe.endsWith('/') && probe.size() > 1)
        probe.chop(1);

    while (!probe.isEmpty()) {
        const QString hit = m_ui.value(QLatin1String(kPairPrefix) + probe);
        if (!hit.isEmpty()) {
            if (probe == remote)
                return hit;
            // 命中的是祖先目录：把剩余层级拼到本地路径后面
            QString rel = remote.mid(probe.size());
            while (rel.startsWith('/'))
                rel.remove(0, 1);
            QString full = hit;
            const QStringList segs = rel.split('/', Qt::SkipEmptyParts);
            for (const QString &seg : segs)
                full = QDir(full).filePath(seg);
            return QDir::cleanPath(full);
        }
        const int slash = probe.lastIndexOf('/');
        if (slash <= 0)
            break;
        probe.truncate(slash);
    }
    return QString();
}

void Store::rememberDirPair(const QString &remote, const QString &local)
{
    if (remote.isEmpty() || local.isEmpty())
        return;
    QString r = remote;
    while (r.endsWith('/') && r.size() > 1)
        r.chop(1);
    m_ui.insert(QLatin1String(kPairPrefix) + r, QDir::cleanPath(local));
}
