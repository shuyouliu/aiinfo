#pragma once

#include <QByteArray>
#include <QString>

#include <functional>

typedef struct ssh_session_struct *ssh_session_t;

// 对 libssh 会话的薄封装。所有调用必须在同一个线程内完成（见 SshWorker）。
class SshSession
{
public:
    enum class Auth { Password, PublicKey, KeyboardInteractive };

    SshSession();
    ~SshSession();

    SshSession(const SshSession &) = delete;
    SshSession &operator=(const SshSession &) = delete;

    // 建立 TCP + SSH 握手。hostKeyPrompt 在首次见到主机指纹或指纹变化时回调，
    // 返回 true 表示接受。失败时 errorString() 给出原因。
    bool connectTo(const QString &address, quint16 port, const QString &user,
                   const QString &knownFingerprint,
                   std::function<bool(const QString &fp, bool changed)> hostKeyPrompt,
                   QString *outFingerprint);

    // 认证。password 为空时尝试密钥。
    bool authenticate(const QString &user,
                      const QString &password,
                      const QString &keyPath,
                      const QString &passphrase);

    // 打开交互式 shell（PTY + shell）。
    bool openShell(const QString &term, int cols, int rows);
    // 打开一条执行命令的通道（用于探活/一次性命令）。
    bool openExec(const QString &command);

    int write(const QByteArray &data);
    int read(char *buf, int maxLen, bool stderrStream);
    int poll(bool stderrStream);
    bool resizePty(int cols, int rows);

    bool channelOpen() const;
    bool channelEof() const;
    int exitStatus() const;

    void closeChannel();
    void disconnect();

    void *rawSession() const { return m_session; }
    void *rawChannel() const { return m_channel; }
    int socketHandle() const;

    QString errorString() const { return m_lastError; }
    QString fingerprint() const { return m_fingerprint; }
    bool isConnected() const;

    // 发送 SSH keepalive，用于空闲连接保活
    void sendKeepAlive();

private:
    void pullError();

    ssh_session_t m_session = nullptr;
    void *m_channel = nullptr;
    QString m_lastError;
    QString m_fingerprint;
};
