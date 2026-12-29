# asanShell

**0.9 MB 的 Windows 开源 SSH 终端。C++17 / Qt6 自己画，不套 WebView。**

主程序 `asanshell.exe` 约 0.9 MB（900 KB），整个 `dist` 目录 88 MB（大头是 Qt 的 ICU 数据和四个核心库），
打成的绿色包 `release\asanShell-1.0.0-win64.zip` 是 35.5 MB。

![asanShell 主界面](screenshots/main.png)

## 它解决什么问题

Windows 上的 SSH 客户端基本是两派：

- **套壳派**：XTerminal / Tabby / electerm，界面漂亮，但装完 100~200 MB，背后是一个 Chromium，开三个窗口吃掉 500 MB 内存
- **老派**：原生控件拼出来的界面，中文对齐错、输入法乱跳、滚轮方向反着

asanShell 走第三条：**C++ 直接画字符网格**。

- 双击 200 毫秒内出光标，没有启动画面
- 中文双宽对齐、emoji 宽度、组合字符都按 Unicode East Asian Width 算过
- 输入法三层摘除，敲 `ls` 不会弹"临时/历史/类似"
- 滚轮按场景分三路：主屏翻历史、vim/less 里发方向键、开了鼠标上报的按 SGR 上报
- 密码用 Windows DPAPI 加密，绑定当前 Windows 账户，换机器解不开

## 功能

**SSH 终端**
- 自绘字符网格 + 自写 VT100/ANSI 解析器，不用 QPlainTextEdit 套转义序列
- 16 色 / 256 色 / 真彩色、粗体、下划线、反显、光标闪烁
- 5000 行回滚缓冲，鼠标选区 + `Ctrl+Shift+C` / `Ctrl+Shift+V`
- 窗口缩放自动 `resize_pty`，`Ctrl+加/减/0` 调字号
- 每会话独立线程，4 ms 轮询非阻塞 IO，45 秒 keepalive

**主机库**
- 分组、名称、备注、标签
- 密码认证与私钥认证
- 密码用 Windows DPAPI（`CryptProtectData`）加密后写入 `hosts.json`，绑定当前 Windows 账户
- 首次连接记录主机指纹（TOFU），指纹变化时拒绝连接并给出两段指纹对比

**SFTP 文件传输**
- 左右双栏：本地磁盘 / 远程目录
- 上传、下载、新建目录、删除、重命名，64 KB 分块，带进度条
- 进入面板时**自动定位到终端当前所在目录**（抓 `OSC 7`，抓不到就跟踪 `cd` 命令）
- 远程 ↔ 本地目录配对记忆：上次从 `/var/www` 传到 `D:/work/www`，下次进 `/var/www/html` 本地自动跟到 `D:\work\www\html`
- 独立 SSH 连接 + 独立线程，不占用终端连接

**端口转发**
- 本地转发 `-L`、远程转发 `-R`、动态代理 `-D`（内置 SOCKS5 服务端）

![SSH 隧道](screenshots/tunnel.png)

- 每条规则一条独立 SSH 连接、一个独立线程，断开终端不影响隧道
- 规则随主机保存，下次打开自动带出

## 下载 / 运行

直接下发行包，解压双击就能用，不用装 Qt 也不用装 Git：

**https://gitee.com/shuyouliu/asanshell/releases/latest**

```
asanShell-1.0.0-win64.zip   35.5 MB
SHA256  53d62536e2fc05818d70e3e2f315ceae6a5ae8a599f282cf6185dfa978ddabd8
```

也可以克隆仓库直接跑：

```
git clone https://gitee.com/shuyouliu/asanshell.git
cd asanshell\dist
asanshell.exe
```

`dist\` 里已经是完整可运行目录（exe + Qt 运行库），拷到任意机器双击即可，不需要安装。

配置和日志在：

```
%APPDATA%\asanShell\hosts.json     主机库（密码为 DPAPI 密文）
%APPDATA%\asanShell\asanshell.log  运行日志
```

想自己编见下面「构建」一节。

## 发行版

`release.ps1` 负责把 `dist\` 打成可直接分发的绿色包：

```powershell
.\release.ps1              # 构建 + 部署 + 打包
.\release.ps1 -NoBuild     # 只把当前 dist\ 打包
.\release.ps1 -Version 1.0.1
```

产物在 `release\`：

```
asanShell-1.0.0-win64.zip          约 35 MB
asanShell-1.0.0-win64.zip.sha256   SHA256 校验值
RELEASE-NOTES.md                   版本、体积、校验值、升级说明
```

版本号只有一个来源：`CMakeLists.txt` 里的 `project(asanShell VERSION 1.0.0 ...)`，
它同时喂给文件名、程序内的 `ASANSHELL_VERSION` 宏（「帮助 → 关于」里显示）和发行说明。

zip 内是 `dist\` 的全部内容（exe + Qt/libssh 运行库 + 平台插件），解压即可运行；
`README.md` 会一并打进去。升级时覆盖安装目录即可，`%APPDATA%\asanShell\hosts.json` 不受影响。

## 快捷键

| 按键 | 行为 |
|---|---|
| `Ctrl+Shift+C` / `Ctrl+C`（有选区） | 复制选中文本 |
| `Ctrl+C`（无选区） | 发送 `0x03`，即 SIGINT |
| `Ctrl+V` / `Ctrl+Shift+V` | 粘贴 |
| `Ctrl+Shift+A` | 全选 |
| `Ctrl++` / `Ctrl+-` / `Ctrl+0` | 放大 / 缩小 / 还原字号 |
| `Shift+PageUp` / `Shift+PageDown` | 向上 / 向下翻页 |
| `Shift+Home` / `Shift+End` | 跳到回滚顶部 / 底部 |
| `Tab` | 透传给服务器，由 bash/readline 补全 |

## 目录结构

```
asanshell/
├─ src/
│  ├─ main.cpp              入口、主题、日志、命令行模式
│  ├─ core/
│  │  ├─ Host.*             主机数据结构与 JSON 序列化
│  │  ├─ Secret.*           DPAPI 加解密
│  │  ├─ Store.*            hosts.json 持久化、指纹仓库、UI 状态
│  │  ├─ SshSession.*       libssh 连接/认证/PTY/读写封装
│  │  ├─ SshWorker.*        会话线程与定时轮询
│  │  ├─ SftpClient.*       SFTP 客户端线程
│  │  ├─ Tunnel.*           端口转发与 SOCKS5
│  │  └─ SshCheck.*         无界面诊断模式
│  └─ ui/
│     ├─ AnsiParser.*       VT100/ANSI 状态机与终端缓冲
│     ├─ TerminalView.*     终端自绘控件
│     ├─ MainWindow.*       主机树、标签页、工具栏
│     ├─ HostDialog.*       主机编辑
│     ├─ FilePanel.*        双栏文件传输
│     └─ TunnelPanel.*      隧道规则管理
├─ tools/testsshd/          测试用 SSH 服务器（libssh server，支持密码认证/shell/SFTP/direct-tcpip）
├─ build/                   CMake 构建目录
├─ dist/                    可直接运行的发布目录
└─ build.ps1                一键构建 + 打包
```

## 构建

需要 MSYS2 UCRT64 工具链（本机已装在 `D:\msys64`）：

```powershell
pacman -S mingw-w64-ucrt-x86_64-gcc cmake ninja qt6-base qt6-tools qt6-translations libssh
```

然后：

```powershell
cd D:\mywork\asanshell
.\build.ps1
```

产物在 `build\asanshell.exe`，打包结果在 `dist\`。

## 命令行诊断（无界面）

```
asanshell.exe --sshcheck <地址> <端口> <用户> <密码> <日志文件> [--sftp] [--tunnel]
asanshell.exe --storecheck <地址> <端口> <用户> <密码> <日志文件>
```

`--sshcheck` 走与界面完全相同的会话 / SFTP / 隧道代码路径，用于端到端回归。
`--storecheck` 验证主机库闭环：加密落盘 → 重新读盘 → 解密 → 用解密出的密码登录。

自检截图模式：`--selftest <png>`、`--live <地址> <端口> <用户> <密码> <png>`、
`--file-shot <地址> <端口> <用户> <密码> <png>`、`--tunnel-shot <png>`、`--host-shot <png>`。
ANSI 渲染回归：`--ansi-shot <原始字节流bin> <png>`，同时把终端缓冲区按行导出到 `<png>.txt`。
输入法自检：`--imecheck <txt>`，确认窗口的输入法上下文已被摘除。
按键链路自检：`--keytest <txt>`，验证按键 → 发往服务器的字节，以及终端对 cd 的目录跟踪。

## 几个实现上的坑

### 文件传输的起始目录

点「文件传输」时面板默认进入**终端当前所在目录**，不是一律回 home。

目录来源有两条：

1. 优先用 shell 报告的 `OSC 7` 序列（`ESC ] 7 ; file://host/path BEL`），完全精确。
   RHEL 默认的 bash 不发这个序列，需要 `PROMPT_COMMAND` 里自己加；
2. 兜底靠跟踪用户输入的 `cd` 命令，支持绝对路径、`..`、`.`、带引号的路径。
   含 `$变量`、通配符、`;`、`|`、`&&` 的复合命令推不出来，宁可不更新。

两条都拿不到时（刚登录、没 cd 过）就用登录 home。

### 本地目录的记忆与配对

1. **记住上次的本地目录**：写入配置的 `ui / sftp.localDir`，下次打开直接停在上次的位置
2. **远程 ↔ 本地配对记忆**：每到一个远程目录 `R`，把当前本地目录 `L` 记成一对（`ui / sftp.pair:R = L`）。
   下次远程切到 `R`，本地自动跳到 `L`。
   没有精确配对时按**最近的祖先目录**推导，把剩余层级拼到本地路径后面——
   例如只记过 `/var/www` → `D:/work/www`，进到 `/var/www/html/css` 就自动是 `D:\work\www\html\css`。
   推导出的目录必须真实存在才切，否则保持现状。
3. 本地路径行右侧的**「跟随远程目录」**复选框（默认勾选）控制第 2 条是否生效。

写盘是延迟的：面板里切目录只改内存，关面板时统一 `Store::save()` 一次。

### 鼠标滚轮

| 场景 | 行为 |
|---|---|
| 普通命令行（主屏） | 翻本地回滚缓冲，每格 3 行 |
| `vim` / `less` / `man` 等备用屏，未开鼠标上报 | 发方向键 `ESC[A` / `ESC[B`（开了 DECCKM 时发 `ESC OA` / `ESC OB`） |
| 应用开了鼠标上报（`vim` 里 `:set mouse=a`、`htop` 等） | 按它要求的编码上报滚轮键 64/65：SGR（`?1006`）为 `ESC[<64;列;行M`，urxvt（`?1015`）与默认 X10 编码也支持 |

备用屏里本地回滚本来就是空的，所以后两条必须走按键 / 鼠标上报，否则滚轮完全没反应。

### 输入法

终端是逐字符输入的，输入法停在中文模式会把命令字母当拼音吃掉，还会弹出候选框遮挡内容。

只把输入法切到英文模式不够——搜狗这类 TSF 输入法不响应 `ImmSetConversionStatus`，
状态会被它自己的状态机立刻改回去。所以做法是三层：

1. Qt 层 `WA_InputMethodEnabled = false`，终端不参与输入法；
2. Win32 层 `ImmAssociateContext(hwnd, NULL)` 把窗口的 IME 上下文整个摘掉；
3. 消息层在 `nativeEvent` 里吞掉 `WM_IME_STARTCOMPOSITION / COMPOSITION / ENDCOMPOSITION` 兜底。

代价是终端默认不能输入中文。需要时用「工具 → 终端允许中文输入」打开，会把上下文装回去。

## 已知限制

- 远程转发 `-R` 代码已实现，但测试服务器未实现 `tcpip-forward` 全局请求，未做端到端验证
- 私钥认证路径已实现，测试服务器只接受密码认证，未做端到端验证
- 跳板机（ProxyJump）字段已预留，尚未接线
- 只有 Windows，没有 macOS / Linux 版
- 当前为动态链接 Qt 分发（86 MB）。想压到 20–30 MB 单文件需要自建静态 Qt（`-static -no-icu`），涉及 LGPL 静态链接合规问题，暂未做
- 没有内置代码编辑器、没有批量同步、没有团队协作与审计日志

## 许可证

MIT，见 [LICENSE](LICENSE)。

## 同一作者的其他开源项目

- **[AsanInfo 阿三信息](https://gitee.com/shuyouliu/aiinfo)** — 482 KB 的 Windows 悬浮便签，纯 Win32 + Direct2D 自绘。把各项目的地址、账号、JVM 参数贴在桌面上，带多页、修改历史、截屏和账号台账
- **[阿三记账本](https://gitee.com/shuyouliu/ledger)** — HarmonyOS NEXT 上的记账 + 开单 App。手机开完单直接打到针式打印机，按纸质的二联单版式套打，已上架华为应用市场（搜「阿三记账本」）