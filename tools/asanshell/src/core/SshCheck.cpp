#include "core/SshCheck.h"

#include "core/SftpClient.h"
#include "core/Secret.h"
#include "core/SshWorker.h"
#include "core/Store.h"
#include "core/Tunnel.h"

#include <QApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFile>
#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>

#include <functional>

namespace {

class Logger
{
public:
    explicit Logger(const QString &path) : m_path(path)
    {
        QFile f(m_path);
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            f.close();
    }

    void line(const QString &s)
    {
        QFile f(m_path);
        if (f.open(QIODevice::Append)) {
            f.write((s + QStringLiteral("\n")).toUtf8());
            f.close();
        }
    }

    void dump(const QString &title, const QByteArray &data)
    {
        QByteArray safe = data;
        safe.replace('\x1b', "\\e");
        QString text = QString::fromUtf8(safe);
        text.replace(QLatin1Char('\r'), QLatin1String(""));

        line(title + QStringLiteral("，共 ") + QString::number(data.size()) + QStringLiteral(" 字节"));
        const QStringList lines = text.split(QLatin1Char('\n'));
        for (const QString &l : lines)
            line(QStringLiteral("    | ") + l);
    }

    void flush() {}

private:
    QString m_path;
};

} // namespace

int runSshCheck(QApplication &app, const QStringList &args)
{
    const int idx = args.indexOf(QStringLiteral("--sshcheck"));
    const QString host = args.value(idx + 1);
    const int port = args.value(idx + 2).toInt();
    const QString user = args.value(idx + 3);
    const QString pass = args.value(idx + 4);
    const QString outPath = args.value(idx + 5);
    const bool wantSftp = args.contains(QStringLiteral("--sftp"));
    const bool wantTunnel = args.contains(QStringLiteral("--tunnel"));

    Logger log(outPath);
    log.line(QStringLiteral("目标 %1:%2 用户 %3").arg(host).arg(port).arg(user));

    SshWorker::Params params;
    params.hostId = QStringLiteral("check");
    params.address = host;
    params.port = static_cast<quint16>(port);
    params.user = user;
    params.password = pass;
    params.cols = 100;
    params.rows = 30;

    // ---------- 1. 终端会话 ----------
    QThread workerThread;
    SshWorker *worker = new SshWorker;
    worker->setParams(params);
    worker->moveToThread(&workerThread);

    QByteArray shellOut;
    bool ready = false;
    bool failed = false;
    bool closed = false;
    QString errorText;
    QString fingerprint;

    QObject::connect(worker, &SshWorker::ready, [&](const QString &fp, bool isNew) {
        ready = true;
        fingerprint = fp;
        log.line(QStringLiteral("握手成功 指纹=%1 新主机=%2").arg(fp, isNew ? "是" : "否"));
    });
    QObject::connect(worker, &SshWorker::failed, [&](const QString &e) {
        failed = true;
        errorText = e;
        log.line(QStringLiteral("连接失败: ") + e);
    });
    QObject::connect(worker, &SshWorker::output, [&](const QByteArray &d) { shellOut.append(d); });
    QObject::connect(worker, &SshWorker::closed, [&](const QString &reason) {
        closed = true;
        log.line(QStringLiteral("会话关闭: ") + reason);
    });

    workerThread.start();
    QMetaObject::invokeMethod(worker, "start", Qt::QueuedConnection);

    QElapsedTimer timer;
    timer.start();
    while (!ready && !failed && timer.elapsed() < 10000)
        app.processEvents(QEventLoop::AllEvents, 10);

    if (ready) {
        // 等 banner 与提示符
        timer.restart();
        while (timer.elapsed() < 1500)
            app.processEvents(QEventLoop::AllEvents, 10);

        worker->postWrite(QByteArray("hi\r"));
        timer.restart();
        while (timer.elapsed() < 800)
            app.processEvents(QEventLoop::AllEvents, 10);

        worker->postWrite(QByteArray("uname\r"));
        timer.restart();
        while (timer.elapsed() < 800)
            app.processEvents(QEventLoop::AllEvents, 10);

        worker->postWrite(QByteArray("nosuchcmd\r"));
        timer.restart();
        while (timer.elapsed() < 800)
            app.processEvents(QEventLoop::AllEvents, 10);

        worker->postWrite(QByteArray("exit\r"));
        timer.restart();
        while (!closed && timer.elapsed() < 3000)
            app.processEvents(QEventLoop::AllEvents, 10);
    }

    log.dump(QStringLiteral("终端输出"), shellOut);

    const QString plain = QString::fromUtf8(shellOut);
    log.line(QStringLiteral("校验 hello 回显: %1")
                 .arg(plain.contains(QLatin1String("hello from testsshd")) ? "通过" : "失败"));
    log.line(QStringLiteral("校验 uname 输出: %1")
                 .arg(plain.contains(QLatin1String("Linux testhost")) ? "通过" : "失败"));
    log.line(QStringLiteral("校验 未知命令报错: %1")
                 .arg(plain.contains(QLatin1String("command not found")) ? "通过" : "失败"));
    log.line(QStringLiteral("校验 会话正常收尾: %1").arg(closed ? "通过" : "未收到关闭事件"));

    if (workerThread.isRunning()) {
        worker->requestStop();
        workerThread.quit();
        workerThread.wait(3000);
    }
    delete worker;

    // ---------- 2. SFTP ----------
    if (wantSftp) {
        SftpClient sftp;
        sftp.configure(params);

        QString home;
        bool sftpOpened = false;
        QString sftpError;
        QVector<SftpClient::Entry> entries;
        bool listed = false;
        QString listedPath;
        bool xferDone = false;
        bool xferOk = false;
        QString xferMsg;

        QObject::connect(&sftp, &SftpClient::opened, [&](const QString &h) {
            sftpOpened = true;
            home = h;
            log.line(QStringLiteral("SFTP 已打开 家目录=") + h);
            sftp.listDir(h);
        });
        QObject::connect(&sftp, &SftpClient::failed, [&](const QString &e) {
            sftpError = e;
            log.line(QStringLiteral("SFTP 失败: ") + e);
        });
        QObject::connect(&sftp, &SftpClient::dirListed,
                         [&](const QString &path, const QVector<SftpClient::Entry> &list) {
                             listed = true;
                             listedPath = path;
                             entries = list;
                         });
        QObject::connect(&sftp, &SftpClient::transferFinished,
                         [&](const QString &, bool ok, const QString &msg) {
                             xferDone = true;
                             xferOk = ok;
                             xferMsg = msg;
                         });

        auto waitFor = [&](const std::function<bool()> &cond, int ms) {
            QElapsedTimer t;
            t.start();
            while (!cond() && t.elapsed() < ms)
                app.processEvents(QEventLoop::AllEvents, 10);
            return cond();
        };

        auto joinRemote = [&](const QString &base, const QString &name) {
            QString b = base;
            while (b.endsWith(QLatin1Char('/')))
                b.chop(1);
            return b + QLatin1Char('/') + name;
        };

        sftp.open();
        waitFor([&] { return sftpOpened || !sftpError.isEmpty(); }, 8000);
        waitFor([&] { return listed || !sftpError.isEmpty(); }, 5000);

        if (listed) {
            log.line(QStringLiteral("目录 %1 共 %2 项").arg(listedPath).arg(entries.size()));
            for (const auto &e : entries) {
                log.line(QStringLiteral("    %1 %2 %3 %4")
                             .arg(e.isDir ? "d" : "-")
                             .arg(e.size)
                             .arg(e.mtime.toString("yyyy-MM-dd HH:mm"))
                             .arg(e.name));
            }
        }

        // 上传 / 下载往返校验
        if (sftpOpened) {
            const QString srcPath = QStringLiteral("D:/tmp/xfer-src.txt");
            QString payload;
            for (int i = 0; i < 2000; ++i)
                payload += QStringLiteral("第 %1 行 upload payload 0123456789\n").arg(i);
            QFile src(srcPath);
            if (src.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                src.write(payload.toUtf8());
                src.close();
            }

            const QString remotePath = joinRemote(home, QStringLiteral("uploaded.txt"));
            const QString dstPath = QStringLiteral("D:/tmp/xfer-dst.txt");
            QFile::remove(dstPath);

            xferDone = false;
            sftp.uploadFile(srcPath, remotePath);
            const bool upDone = waitFor([&] { return xferDone; }, 20000);
            log.line(QStringLiteral("上传 %1 -> %2 : %3 %4")
                         .arg(srcPath, remotePath)
                         .arg(upDone ? (xferOk ? "成功" : "失败") : "超时", xferMsg));

            xferDone = false;
            sftp.downloadFile(remotePath, dstPath);
            const bool downDone = waitFor([&] { return xferDone; }, 20000);
            log.line(QStringLiteral("下载 %1 -> %2 : %3 %4")
                         .arg(remotePath, dstPath)
                         .arg(downDone ? (xferOk ? "成功" : "失败") : "超时", xferMsg));

            QFile dst(dstPath);
            if (dst.open(QIODevice::ReadOnly)) {
                const QByteArray back = dst.readAll();
                dst.close();
                log.line(QStringLiteral("往返内容一致: %1（源 %2 字节，回 %3 字节）")
                             .arg(back == payload.toUtf8() ? "是" : "否")
                             .arg(payload.toUtf8().size())
                             .arg(back.size()));
            } else {
                log.line(QStringLiteral("下载文件不存在，无法比对"));
            }
        }

        sftp.close();
    }

    // ---------- 3. 隧道 ----------
    if (wantTunnel) {
        auto waitFor = [&](const std::function<bool()> &cond, int ms) {
            QElapsedTimer t;
            t.start();
            while (!cond() && t.elapsed() < ms)
                app.processEvents(QEventLoop::AllEvents, 10);
            return cond();
        };

        // 本地起一个回显服务，作为隧道链路的真实目标端
        constexpr int kEchoPort = 2225;
        QTcpServer echoServer;
        QList<QTcpSocket *> echoClients;
        QObject::connect(&echoServer, &QTcpServer::newConnection, [&]() {
            while (echoServer.hasPendingConnections()) {
                QTcpSocket *s = echoServer.nextPendingConnection();
                echoClients.append(s);
                QObject::connect(s, &QTcpSocket::readyRead, s, [s]() {
                    const QByteArray d = s->readAll();
                    s->write(QByteArray("ECHO:") + d);
                });
            }
        });
        const bool echoOk = echoServer.listen(QHostAddress::LocalHost, kEchoPort);
        log.line(QStringLiteral("回显服务监听 127.0.0.1:%1 : %2")
                     .arg(kEchoPort)
                     .arg(echoOk ? "成功" : "失败 " + echoServer.errorString()));

        // 3.1 本地转发：本地端口 -> 远端目标
        {
            TunnelRule r;
            r.type = TunnelRule::Local;
            r.bindHost = QStringLiteral("127.0.0.1");
            r.bindPort = 2223;
            r.targetHost = QStringLiteral("127.0.0.1");
            r.targetPort = kEchoPort;
            r.enabled = true;

            TunnelRunner runner(params, r);
            bool running = false;
            QObject::connect(&runner, &TunnelRunner::stateChanged,
                             [&](bool ok, const QString &m) {
                                 running = ok;
                                 log.line(QStringLiteral("隧道[本地转发] 状态: %1 %2")
                                              .arg(ok ? "已启动" : "已停止", m));
                             });
            runner.start();
            waitFor([&] { return running; }, 10000);

            if (running) {
                QTcpSocket sock;
                sock.connectToHost(QStringLiteral("127.0.0.1"), 2223);
                if (sock.waitForConnected(3000)) {
                    sock.write(QByteArray("PING-LOCAL"));
                    QByteArray got;
                    QElapsedTimer t;
                    t.start();
                    while (!got.contains("ECHO:PING-LOCAL") && t.elapsed() < 5000) {
                        if (sock.waitForReadyRead(200))
                            got += sock.readAll();
                        app.processEvents(QEventLoop::AllEvents, 5);
                    }
                    log.line(QStringLiteral("隧道[本地转发] 回显: %1").arg(QString::fromUtf8(got)));
                    log.line(QStringLiteral("隧道[本地转发] 穿透校验: %1")
                                 .arg(got.contains("ECHO:PING-LOCAL") ? "通过" : "失败"));
                } else {
                    log.line(QStringLiteral("隧道[本地转发] 连接本地端口失败: ") + sock.errorString());
                }
                sock.abort();
            }
            runner.stop();
            waitFor([&] { return false; }, 600);
        }

        // 3.2 动态转发：SOCKS5 代理
        {
            TunnelRule r;
            r.type = TunnelRule::Dynamic;
            r.bindHost = QStringLiteral("127.0.0.1");
            r.bindPort = 2224;
            r.enabled = true;

            TunnelRunner runner(params, r);
            bool running = false;
            QObject::connect(&runner, &TunnelRunner::stateChanged,
                             [&](bool ok, const QString &m) {
                                 running = ok;
                                 log.line(QStringLiteral("隧道[动态] 状态: %1 %2")
                                              .arg(ok ? "已启动" : "已停止", m));
                             });
            runner.start();
            waitFor([&] { return running; }, 10000);

            if (running) {
                QTcpSocket sock;
                sock.connectToHost(QStringLiteral("127.0.0.1"), 2224);
                if (sock.waitForConnected(3000)) {
                    sock.write(QByteArray::fromHex("050100"));
                    QByteArray resp;
                    if (sock.waitForReadyRead(3000))
                        resp = sock.read(16);
                    log.line(QStringLiteral("隧道[动态] SOCKS5 协商: %1")
                                 .arg(QString::fromLatin1(resp.toHex())));
                    log.line(QStringLiteral("隧道[动态] 协商校验: %1")
                                 .arg(resp == QByteArray::fromHex("0500") ? "通过" : "失败"));

                    QByteArray req;
                    req.append(char(0x05));
                    req.append(char(0x01));
                    req.append(char(0x00));
                    req.append(char(0x01));
                    req.append(char(127));
                    req.append(char(0));
                    req.append(char(0));
                    req.append(char(1));
                    req.append(char((kEchoPort >> 8) & 0xFF));
                    req.append(char(kEchoPort & 0xFF));
                    sock.write(req);

                    QByteArray resp2;
                    if (sock.waitForReadyRead(3000))
                        resp2 = sock.read(64);
                    const bool connectOk = resp2.size() >= 2
                                           && static_cast<unsigned char>(resp2.at(1)) == 0x00;
                    log.line(QStringLiteral("隧道[动态] CONNECT 应答: %1，校验: %2")
                                 .arg(QString::fromLatin1(resp2.left(10).toHex()),
                                      connectOk ? "通过" : "失败"));

                    if (connectOk) {
                        sock.write(QByteArray("PING-SOCKS"));
                        QByteArray got;
                        QElapsedTimer t;
                        t.start();
                        while (!got.contains("ECHO:PING-SOCKS") && t.elapsed() < 5000) {
                            if (sock.waitForReadyRead(200))
                                got += sock.readAll();
                            app.processEvents(QEventLoop::AllEvents, 5);
                        }
                        log.line(QStringLiteral("隧道[动态] 回显: %1").arg(QString::fromUtf8(got)));
                        log.line(QStringLiteral("隧道[动态] 穿透校验: %1")
                                     .arg(got.contains("ECHO:PING-SOCKS") ? "通过" : "失败"));
                    }
                } else {
                    log.line(QStringLiteral("隧道[动态] 连接本地端口失败: ") + sock.errorString());
                }
                sock.abort();
            }
            runner.stop();
            waitFor([&] { return false; }, 600);
        }

        for (auto *s : echoClients)
            s->deleteLater();
        echoServer.close();
    }

    log.line(QStringLiteral("=== 诊断结束 ==="));
    log.flush();
    return 0;
}

// ---------------------------------------------------------------------------
// --storecheck <address> <port> <user> <password> <outfile>
// 验证主机库闭环：加密落盘 → 重新从磁盘读取 → DPAPI 解密 → 用解密出的密码登录。
// 结束后删除这条测试主机，不污染用户配置。
// ---------------------------------------------------------------------------
int runStoreCheck(QApplication &app, const QStringList &args)
{
    const int idx = args.indexOf(QStringLiteral("--storecheck"));
    const QString address = args.value(idx + 1);
    const QString portText = args.value(idx + 2);
    const QString user = args.value(idx + 3);
    const QString pass = args.value(idx + 4);
    const QString outPath = args.value(idx + 5);

    Logger log(outPath);
    log.line(QStringLiteral("=== 主机库闭环检查 ==="));
    log.line(QStringLiteral("配置目录 %1").arg(Store::instance().dataDir()));
    log.line(QStringLiteral("配置文件 %1").arg(Store::instance().configPath()));

    // ---------- 1. 加密并落盘 ----------
    Host h;
    h.id = QStringLiteral("e2e-") + QString::number(QDateTime::currentMSecsSinceEpoch());
    h.name = QStringLiteral("闭环测试主机");
    h.group = QStringLiteral("临时");
    h.address = address;
    h.port = static_cast<quint16>(portText.toInt());
    h.user = user;
    h.passwordEnc = Secret::protect(pass);
    h.note = QStringLiteral("自动化验证用，结束后自动删除");

    log.line(QStringLiteral("1) DPAPI 加密: %1")
                 .arg(h.passwordEnc.isEmpty() ? QStringLiteral("失败（返回空）")
                                              : QStringLiteral("成功，密文 %1 字符")
                                                    .arg(h.passwordEnc.size())));
    log.line(QStringLiteral("   密文片段: %1...").arg(h.passwordEnc.left(24)));
    log.line(QStringLiteral("   明文是否出现在密文中: %1")
                 .arg(h.passwordEnc.contains(pass) ? QStringLiteral("是（危险）")
                                                   : QStringLiteral("否")));

    Store::instance().upsert(h);
    const bool saved = Store::instance().save();
    log.line(QStringLiteral("2) 写入 hosts.json: %1").arg(saved ? "成功" : "失败"));

    QFile raw(Store::instance().configPath());
    if (raw.open(QIODevice::ReadOnly)) {
        const QByteArray disk = raw.readAll();
        raw.close();
        log.line(QStringLiteral("3) 磁盘文件 %1 字节，明文密码出现在文件中: %2")
                     .arg(disk.size())
                     .arg(disk.contains(pass.toUtf8()) ? QStringLiteral("是（危险）")
                                                       : QStringLiteral("否")));
    }

    // ---------- 2. 重新载入（等价于重启程序） ----------
    Store::instance().hostsMutable().clear();
    const bool reloaded = Store::instance().load();
    const Host *loaded = Store::instance().find(h.id);
    log.line(QStringLiteral("4) 清空内存后重新加载: %1，找回主机: %2")
                 .arg(reloaded ? "成功" : "失败", loaded ? "是" : "否"));

    if (!loaded) {
        log.line(QStringLiteral("=== 结果：失败（主机未能从磁盘读回）==="));
        log.flush();
        return 1;
    }

    const QString plain = Secret::unprotect(loaded->passwordEnc);
    const bool passOk = (plain == pass);
    log.line(QStringLiteral("5) DPAPI 解密: %1，与原始密码一致: %2")
                 .arg(plain.isEmpty() ? QStringLiteral("失败") : QStringLiteral("成功"),
                      passOk ? QStringLiteral("是") : QStringLiteral("否")));

    // ---------- 3. 用解密出的密码真实登录 ----------
    SshWorker::Params params;
    params.hostId = loaded->id;
    params.address = loaded->address;
    params.port = loaded->port;
    params.user = loaded->user;
    params.password = plain;
    params.cols = 90;
    params.rows = 24;

    QThread workerThread;
    SshWorker *worker = new SshWorker;
    worker->setParams(params);
    worker->moveToThread(&workerThread);

    bool ready = false;
    bool failed = false;
    QString errorText;
    QObject::connect(worker, &SshWorker::ready, [&](const QString &fp, bool) {
        ready = true;
        log.line(QStringLiteral("6) 用解密后的密码登录成功，主机指纹 %1").arg(fp));
    });
    QObject::connect(worker, &SshWorker::failed, [&](const QString &e) {
        failed = true;
        errorText = e;
    });

    workerThread.start();
    QMetaObject::invokeMethod(worker, "start", Qt::QueuedConnection);

    QElapsedTimer timer;
    timer.start();
    while (!ready && !failed && timer.elapsed() < 10000)
        app.processEvents(QEventLoop::AllEvents, 10);

    if (!ready && failed)
        log.line(QStringLiteral("6) 登录失败: ") + errorText);

    worker->requestStop();
    workerThread.quit();
    if (!workerThread.wait(3000))
        workerThread.terminate();
    delete worker;

    // ---------- 4. 清理 ----------
    Store::instance().remove(h.id);
    Store::instance().save();
    log.line(QStringLiteral("7) 已删除测试主机并回写配置"));

    const bool ok = saved && passOk && ready;
    log.line(QStringLiteral("=== 结果：%1 ===").arg(ok ? QStringLiteral("全部通过")
                                                      : QStringLiteral("存在失败项")));
    log.flush();
    return ok ? 0 : 1;
}
