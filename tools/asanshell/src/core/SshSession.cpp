#include "core/SshSession.h"

#include <libssh/libssh.h>

#include <QFileInfo>

SshSession::SshSession() = default;

SshSession::~SshSession()
{
    disconnect();
}

void SshSession::pullError()
{
    if (m_session) {
        const char *e = ssh_get_error(m_session);
        m_lastError = e ? QString::fromUtf8(e) : QStringLiteral("未知错误");
    }
}

bool SshSession::connectTo(const QString &address, quint16 port, const QString &user,
                           const QString &knownFingerprint,
                           std::function<bool(const QString &, bool)> hostKeyPrompt,
                           QString *outFingerprint)
{
    disconnect();

    m_session = ssh_new();
    if (!m_session) {
        m_lastError = QStringLiteral("无法创建 SSH 会话");
        return false;
    }

    const QByteArray hostBytes = address.toUtf8();
    const QByteArray userBytes = user.toUtf8();
    int p = static_cast<int>(port);
    long timeout = 15;
    int verbosity = SSH_LOG_NOLOG;

    ssh_options_set(m_session, SSH_OPTIONS_HOST, hostBytes.constData());
    ssh_options_set(m_session, SSH_OPTIONS_PORT, &p);
    if (!userBytes.isEmpty())
        ssh_options_set(m_session, SSH_OPTIONS_USER, userBytes.constData());
    ssh_options_set(m_session, SSH_OPTIONS_TIMEOUT, &timeout);
    ssh_options_set(m_session, SSH_OPTIONS_LOG_VERBOSITY, &verbosity);
    // 自己处理 known_hosts（TOFU），不让 libssh 弹交互
    int strict = 0;
    ssh_options_set(m_session, SSH_OPTIONS_STRICTHOSTKEYCHECK, &strict);

    if (ssh_connect(m_session) != SSH_OK) {
        pullError();
        if (m_lastError.isEmpty())
            m_lastError = QStringLiteral("无法连接到 %1:%2").arg(address).arg(port);
        disconnect();
        return false;
    }

    // TOFU 指纹校验
    ssh_key srvKey = nullptr;
    if (ssh_get_server_publickey(m_session, &srvKey) == SSH_OK && srvKey) {
        unsigned char *hash = nullptr;
        size_t hlen = 0;
        if (ssh_get_publickey_hash(srvKey, SSH_PUBLICKEY_HASH_SHA256, &hash, &hlen) == SSH_OK) {
            char *fp = ssh_get_fingerprint_hash(SSH_PUBLICKEY_HASH_SHA256, hash, hlen);
            if (fp) {
                m_fingerprint = QString::fromUtf8(fp);
                ssh_string_free_char(fp);
            }
            ssh_clean_pubkey_hash(&hash);
        }
        ssh_key_free(srvKey);
    }

    if (outFingerprint)
        *outFingerprint = m_fingerprint;

    if (!m_fingerprint.isEmpty() && hostKeyPrompt) {
        const bool changed = !knownFingerprint.isEmpty() && knownFingerprint != m_fingerprint;
        const bool isNew = knownFingerprint.isEmpty();
        if ((isNew || changed) && !hostKeyPrompt(m_fingerprint, changed)) {
            m_lastError = changed
                              ? QStringLiteral("主机密钥与本地记录的指纹不一致，已拒绝连接。\n"
                                               "已记录：%1\n本次看到：%2\n\n"
                                               "若确认是服务器重装或升级导致，可在主机属性里更新指纹后重连。")
                                    .arg(knownFingerprint, m_fingerprint)
                              : QStringLiteral("主机密钥未被接受");
            disconnect();
            return false;
        }
    }

    return true;
}

bool SshSession::authenticate(const QString &user, const QString &password,
                              const QString &keyPath, const QString &passphrase)
{
    if (!m_session)
        return false;

    const QByteArray userBytes = user.toUtf8();

    int rc = ssh_userauth_none(m_session, userBytes.isEmpty() ? nullptr : userBytes.constData());
    if (rc == SSH_AUTH_SUCCESS)
        return true;

    // 1) 密码
    if (!password.isEmpty()) {
        const QByteArray pw = password.toUtf8();
        rc = ssh_userauth_password(m_session, nullptr, pw.constData());
        if (rc == SSH_AUTH_SUCCESS)
            return true;

        // 有些服务器只接受 keyboard-interactive
        rc = ssh_userauth_kbdint(m_session, nullptr, nullptr);
        while (rc == SSH_AUTH_INFO) {
            const int n = ssh_userauth_kbdint_getnprompts(m_session);
            for (int i = 0; i < n; ++i) {
                char echo = 0;
                ssh_userauth_kbdint_getprompt(m_session, static_cast<unsigned>(i), &echo);
                ssh_userauth_kbdint_setanswer(m_session, static_cast<unsigned>(i), pw.constData());
            }
            rc = ssh_userauth_kbdint(m_session, nullptr, nullptr);
        }
        if (rc == SSH_AUTH_SUCCESS)
            return true;
    }

    // 2) 私钥
    if (!keyPath.isEmpty() && QFileInfo::exists(keyPath)) {
        const QByteArray kp = keyPath.toUtf8();
        ssh_options_set(m_session, SSH_OPTIONS_IDENTITY, kp.constData());

        ssh_key key = nullptr;
        const QByteArray passBytes = passphrase.toUtf8();
        const char *pass = passBytes.isEmpty() ? nullptr : passBytes.constData();
        if (ssh_pki_import_privkey_file(kp.constData(), pass, nullptr, nullptr, &key) == SSH_OK) {
            rc = ssh_userauth_publickey(m_session, nullptr, key);
            ssh_key_free(key);
            if (rc == SSH_AUTH_SUCCESS)
                return true;
        }
    }

    // 3) 默认 agent / 默认密钥
    rc = ssh_userauth_publickey_auto(m_session, nullptr, nullptr);
    if (rc == SSH_AUTH_SUCCESS)
        return true;

    pullError();
    if (m_lastError.isEmpty())
        m_lastError = QStringLiteral("认证失败（用户名、密码或密钥不正确）");
    return false;
}

bool SshSession::openShell(const QString &term, int cols, int rows)
{
    if (!m_session)
        return false;

    auto ch = ssh_channel_new(m_session);
    if (!ch) {
        pullError();
        return false;
    }
    m_channel = ch;

    if (ssh_channel_open_session(ch) != SSH_OK) {
        pullError();
        closeChannel();
        return false;
    }

    const QByteArray termBytes = term.toUtf8();
    if (ssh_channel_request_pty_size(ch, termBytes.constData(), cols, rows) != SSH_OK) {
        pullError();
        closeChannel();
        return false;
    }

    if (ssh_channel_request_shell(ch) != SSH_OK) {
        pullError();
        closeChannel();
        return false;
    }

    ssh_channel_set_blocking(ch, 0);
    return true;
}

bool SshSession::openExec(const QString &command)
{
    if (!m_session)
        return false;

    auto ch = ssh_channel_new(m_session);
    if (!ch) {
        pullError();
        return false;
    }
    m_channel = ch;

    if (ssh_channel_open_session(ch) != SSH_OK) {
        pullError();
        closeChannel();
        return false;
    }

    const QByteArray cmd = command.toUtf8();
    if (ssh_channel_request_exec(ch, cmd.constData()) != SSH_OK) {
        pullError();
        closeChannel();
        return false;
    }

    ssh_channel_set_blocking(ch, 0);
    return true;
}

int SshSession::write(const QByteArray &data)
{
    if (!m_channel)
        return -1;
    return ssh_channel_write(static_cast<ssh_channel>(m_channel), data.constData(),
                             static_cast<uint32_t>(data.size()));
}

int SshSession::read(char *buf, int maxLen, bool stderrStream)
{
    if (!m_channel)
        return -1;
    return ssh_channel_read_nonblocking(static_cast<ssh_channel>(m_channel), buf,
                                        static_cast<uint32_t>(maxLen), stderrStream ? 1 : 0);
}

int SshSession::poll(bool stderrStream)
{
    if (!m_channel)
        return -1;
    return ssh_channel_poll(static_cast<ssh_channel>(m_channel), stderrStream ? 1 : 0);
}

bool SshSession::resizePty(int cols, int rows)
{
    if (!m_channel)
        return false;
    const int rc = ssh_channel_change_pty_size(static_cast<ssh_channel>(m_channel), cols, rows);
    qInfo("resize pty %dx%d rc=%d", cols, rows, rc);
    return rc == SSH_OK;
}

bool SshSession::channelOpen() const
{
    if (!m_channel)
        return false;
    return ssh_channel_is_open(static_cast<ssh_channel>(m_channel)) != 0;
}

bool SshSession::channelEof() const
{
    if (!m_channel)
        return true;
    return ssh_channel_is_eof(static_cast<ssh_channel>(m_channel)) != 0;
}

int SshSession::exitStatus() const
{
    if (!m_channel)
        return -1;
    return ssh_channel_get_exit_status(static_cast<ssh_channel>(m_channel));
}

void SshSession::closeChannel()
{
    if (!m_channel)
        return;
    auto ch = static_cast<ssh_channel>(m_channel);
    if (ssh_channel_is_open(ch)) {
        ssh_channel_send_eof(ch);
        ssh_channel_close(ch);
    }
    ssh_channel_free(ch);
    m_channel = nullptr;
}

void SshSession::disconnect()
{
    closeChannel();
    if (m_session) {
        ssh_disconnect(m_session);
        ssh_free(m_session);
        m_session = nullptr;
    }
}

int SshSession::socketHandle() const
{
    if (!m_session)
        return -1;
    return static_cast<int>(ssh_get_fd(m_session));
}

bool SshSession::isConnected() const
{
    if (!m_session)
        return false;
    return ssh_is_connected(m_session) != 0;
}

void SshSession::sendKeepAlive()
{
    if (m_session)
        ssh_send_ignore(m_session, "");
}
