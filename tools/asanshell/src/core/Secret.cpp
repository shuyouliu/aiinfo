#include "core/Secret.h"

#include <QByteArray>
#include <QString>

#ifdef Q_OS_WIN
#  include <windows.h>
#  include <wincrypt.h>
#endif

namespace {

#ifdef Q_OS_WIN
const char kEntropy[] = "asanShell::v1::host-secret";

QByteArray winProtect(const QByteArray &in)
{
    if (in.isEmpty())
        return {};

    DATA_BLOB dataIn{};
    dataIn.pbData = reinterpret_cast<BYTE *>(const_cast<char *>(in.constData()));
    dataIn.cbData = static_cast<DWORD>(in.size());

    DATA_BLOB entropy{};
    entropy.pbData = reinterpret_cast<BYTE *>(const_cast<char *>(kEntropy));
    entropy.cbData = static_cast<DWORD>(sizeof(kEntropy) - 1);

    DATA_BLOB dataOut{};
    if (!CryptProtectData(&dataIn, L"asanShell", &entropy, nullptr, nullptr,
                          CRYPTPROTECT_UI_FORBIDDEN, &dataOut))
        return {};

    QByteArray out(reinterpret_cast<const char *>(dataOut.pbData),
                   static_cast<int>(dataOut.cbData));
    LocalFree(dataOut.pbData);
    return out;
}

QByteArray winUnprotect(const QByteArray &in)
{
    if (in.isEmpty())
        return {};

    DATA_BLOB dataIn{};
    dataIn.pbData = reinterpret_cast<BYTE *>(const_cast<char *>(in.constData()));
    dataIn.cbData = static_cast<DWORD>(in.size());

    DATA_BLOB entropy{};
    entropy.pbData = reinterpret_cast<BYTE *>(const_cast<char *>(kEntropy));
    entropy.cbData = static_cast<DWORD>(sizeof(kEntropy) - 1);

    DATA_BLOB dataOut{};
    if (!CryptUnprotectData(&dataIn, nullptr, &entropy, nullptr, nullptr,
                            CRYPTPROTECT_UI_FORBIDDEN, &dataOut))
        return {};

    QByteArray out(reinterpret_cast<const char *>(dataOut.pbData),
                   static_cast<int>(dataOut.cbData));
    LocalFree(dataOut.pbData);
    return out;
}
#endif

} // namespace

namespace Secret {

QString protect(const QString &plain)
{
    if (plain.isEmpty())
        return {};
#ifdef Q_OS_WIN
    const QByteArray raw = plain.toUtf8();
    const QByteArray enc = winProtect(raw);
    if (enc.isEmpty())
        return {};
    return QString::fromLatin1(enc.toBase64());
#else
    // 非 Windows 平台不提供本地加密；仅供开发机编译通过
    return QString::fromLatin1(plain.toUtf8().toBase64());
#endif
}

QString unprotect(const QString &cipher)
{
    if (cipher.isEmpty())
        return {};
#ifdef Q_OS_WIN
    const QByteArray enc = QByteArray::fromBase64(cipher.toLatin1());
    const QByteArray raw = winUnprotect(enc);
    if (raw.isEmpty())
        return {};
    return QString::fromUtf8(raw);
#else
    return QString::fromUtf8(QByteArray::fromBase64(cipher.toLatin1()));
#endif
}

bool looksEncrypted(const QString &s)
{
    if (s.size() < 24)
        return false;
    const QByteArray raw = QByteArray::fromBase64(s.toLatin1());
    return raw.size() >= 16 && s.size() % 4 == 0;
}

} // namespace Secret
