#pragma once

#include <QStringList>

class QApplication;

// 无界面诊断模式：--sshcheck <host> <port> <user> <password> <outfile> [--sftp]
// 走与界面完全相同的 SshWorker / SftpClient 代码路径，把结果写入文本文件。
// 用于在没有可交互桌面的环境里做端到端验证。
int runSshCheck(QApplication &app, const QStringList &args);

// 主机库闭环诊断：--storecheck <host> <port> <user> <password> <outfile>
// 加密落盘 → 重新读盘 → 解密 → 用解密出的密码登录，最后清理测试数据。
int runStoreCheck(QApplication &app, const QStringList &args);
