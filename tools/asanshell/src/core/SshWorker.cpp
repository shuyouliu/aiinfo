#include "core/SshWorker.h"

#include <QDateTime>
#include <QMutexLocker>
#include <QTimer>

#include <cstring>

namespace {
constexpr int kPollIntervalMs = 4;      // IO 轮询周期，决定按键到发送的最大延迟
constexpr int kKeepAliveSec = 45;
} // namespace

SshWorker::SshWorker(QObject *parent)
    : QObject(parent)
{
}

SshWorker::~SshWorker()
{
    m_ssh.disconnect();
}

void SshWorker::postWrite(const QByteArray &data)
{
    QMutexLocker lock(&m_mutex);
    m_pendingWrite.append(data);
    // 防止异常情况下的内存膨胀（比如粘贴巨量内容）
    if (m_pendingWrite.size() > 8 * 1024 * 1024)
        m_pendingWrite = m_pendingWrite.right(1024 * 1024);
}

void SshWorker::postResize(int cols, int rows)
{
    QMutexLocker lock(&m_mutex);
    m_pendingCols = cols;
    m_pendingRows = rows;
}

void SshWorker::requestStop()
{
    QMutexLocker lock(&m_mutex);
    m_stopRequested = true;
}

void SshWorker::start()
{
    m_timer = new QTimer(this);
    m_timer->setInterval(kPollIntervalMs);
    connect(m_timer, &QTimer::timeout, this, &SshWorker::pollOnce);

    QString fp;
    const auto hostKeyHandler = [this](const QString &fingerprint, bool changed) {
        if (changed) {
            emit failed(QStringLiteral("主机密钥已变化，连接被拒绝。\n指纹: %1").arg(fingerprint));
            return false;
        }
        // 首次见到：直接接受，由上层落盘并提示
        return true;
    };

    if (!m_ssh.connectTo(m_params.address, m_params.port, m_params.user,
                         m_params.knownFingerprint, hostKeyHandler, &fp)) {
        emit failed(m_ssh.errorString());
        m_running = false;
        emitClosedOnce(m_ssh.errorString());
        return;
    }

    if (!m_ssh.authenticate(m_params.user, m_params.password,
                            m_params.keyPath, m_params.passphrase)) {
        emit failed(m_ssh.errorString());
        m_running = false;
        emitClosedOnce(m_ssh.errorString());
        return;
    }

    if (!m_ssh.openShell(m_params.term, m_params.cols, m_params.rows)) {
        emit failed(m_ssh.errorString());
        m_running = false;
        emitClosedOnce(m_ssh.errorString());
        return;
    }

    m_running = true;
    m_lastKeepAlive = QDateTime::currentMSecsSinceEpoch();
    emit ready(fp, m_params.knownFingerprint.isEmpty());
    m_timer->start();
}

void SshWorker::stop()
{
    if (m_timer)
        m_timer->stop();
    m_running = false;
    m_ssh.disconnect();
}

void SshWorker::emitClosedOnce(const QString &reason)
{
    if (m_closedEmitted)
        return;
    m_closedEmitted = true;
    emit closed(reason);
}

void SshWorker::flushPendingWrites()
{
    QByteArray chunk;
    {
        QMutexLocker lock(&m_mutex);
        if (m_pendingWrite.isEmpty())
            return;
        chunk.swap(m_pendingWrite);
    }

    int offset = 0;
    while (offset < chunk.size()) {
        const int n = m_ssh.write(chunk.mid(offset));
        if (n <= 0)
            break;
        offset += n;
    }

    if (offset < chunk.size()) {
        // 没能全部写完，剩下的退回队列头部，下一轮继续
        QMutexLocker lock(&m_mutex);
        m_pendingWrite.prepend(chunk.mid(offset));
    }
}

void SshWorker::applyPendingResize()
{
    int cols = -1, rows = -1;
    {
        QMutexLocker lock(&m_mutex);
        cols = m_pendingCols;
        rows = m_pendingRows;
        m_pendingCols = -1;
        m_pendingRows = -1;
    }
    if (cols > 0 && rows > 0)
        m_ssh.resizePty(cols, rows);
}

void SshWorker::pollOnce()
{
    if (!m_running)
        return;

    bool shouldStop = false;
    {
        QMutexLocker lock(&m_mutex);
        shouldStop = m_stopRequested;
    }
    if (shouldStop) {
        stop();
        emitClosedOnce(QStringLiteral("会话已断开"));
        return;
    }

    applyPendingResize();
    flushPendingWrites();

    // 读数据：stdout 与 stderr 都要读，否则远端可能被流控卡住
    bool anyOutput = false;
    for (int stream = 0; stream < 2; ++stream) {
        const bool isErr = (stream == 1);
        while (true) {
            const int avail = m_ssh.poll(isErr);
            if (avail <= 0)
                break;
            int want = avail;
            if (want > static_cast<int>(sizeof(m_readBuf)))
                want = static_cast<int>(sizeof(m_readBuf));
            const int n = m_ssh.read(m_readBuf, want, isErr);
            if (n <= 0)
                break;
            emit output(QByteArray(m_readBuf, n));
            anyOutput = true;
            if (n < want)
                break;
        }
    }
    Q_UNUSED(anyOutput);

    if (!m_ssh.channelOpen() || m_ssh.channelEof()) {
        // 再补读一次，避免丢掉最后一屏输出
        for (int stream = 0; stream < 2; ++stream) {
            while (m_ssh.poll(stream == 1) > 0) {
                const int n = m_ssh.read(m_readBuf, sizeof(m_readBuf), stream == 1);
                if (n > 0)
                    emit output(QByteArray(m_readBuf, n));
                else
                    break;
            }
        }
        m_timer->stop();
        m_running = false;
        const int code = m_ssh.exitStatus();
        emitClosedOnce(code >= 0 ? QStringLiteral("会话结束（退出码 %1）").arg(code)
                                 : QStringLiteral("会话结束"));
        return;
    }

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - m_lastKeepAlive > kKeepAliveSec * 1000LL) {
        m_lastKeepAlive = now;
        m_ssh.sendKeepAlive();
    }
}
