#pragma once

#include <QString>

// 使用 Windows DPAPI（CryptProtectData）以当前登录用户为密钥保护敏感串。
// 密文只能在同一用户、同一台机器上解开，不需要应用自己维护主密钥文件。
namespace Secret {

// 返回 base64 密文；失败返回空串。空输入返回空串。
QString protect(const QString &plain);

// 解密 base64 密文；失败返回空串。
QString unprotect(const QString &cipher);

// 简单判断一个串是否像我们写出的密文
bool looksEncrypted(const QString &s);

} // namespace Secret
