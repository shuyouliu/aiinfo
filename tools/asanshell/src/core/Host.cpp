#include "core/Host.h"
#include <QJsonArray>
#include <QUuid>

QJsonObject Host::toJson() const
{
    QJsonObject o;
    o["id"] = id;
    o["name"] = name;
    o["address"] = address;
    o["port"] = static_cast<int>(port);
    o["user"] = user;
    o["password"] = passwordEnc;
    o["keyPath"] = keyPath;
    o["passphrase"] = passphraseEnc;
    o["group"] = group;
    o["note"] = note;
    o["proxyJump"] = proxyJump;
    o["tags"] = QJsonArray::fromStringList(tags);
    return o;
}

Host Host::fromJson(const QJsonObject &o)
{
    Host h;
    h.id = o.value("id").toString();
    if (h.id.isEmpty())
        h.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    h.name = o.value("name").toString();
    h.address = o.value("address").toString();
    h.port = static_cast<quint16>(o.value("port").toInt(22));
    h.user = o.value("user").toString();
    h.passwordEnc = o.value("password").toString();
    h.keyPath = o.value("keyPath").toString();
    h.passphraseEnc = o.value("passphrase").toString();
    h.group = o.value("group").toString();
    h.note = o.value("note").toString();
    h.proxyJump = o.value("proxyJump").toString();
    const QJsonArray arr = o.value("tags").toArray();
    for (const auto &v : arr)
        h.tags << v.toString();
    return h;
}
