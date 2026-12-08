# FloatClock 悬浮时钟

半透明、始终置顶的桌面悬浮时钟。提供两条完全独立的技术路线，功能一致、体积相差三个数量级，按需取用。

| 版本 | 技术栈 | 体积 | 启动 | 内存 | 依赖 |
|---|---|---|---|---|---|
| **Win32 原生版** | C++ / Win32 / Direct2D | **246 KB** | 95 ms | 35 MB (Private) | 无，仅系统 DLL |
| **Electron 版** | Electron 45 + HTML/CSS | 115.9 MB（安装包）<br>105.3 MB（便携版） | 约 700 ms | 约 120 MB | 无，内置 Chromium |

两者菜单项、配色、不透明度档位完全一致，可以随时互换。追求体积和内存选 Win32 版，需要快速改样式或做复杂动效选 Electron 版。

## 直接使用

不想编译，去 Releases 下载成品：

**https://gitee.com/shuyouliu/aiinfo/releases**

| 下载文件 | 说明 |
|---|---|
| `FloatClock-Portable-1.0.0.exe` | 免安装，双击即用，配置存在 exe 同目录 |
| `FloatClock-Setup-1.0.0.exe` | 安装版，可自定义安装路径，生成桌面与开始菜单快捷方式 |
| `FloatClock.exe`（仓库内 `win32/bin/`） | Win32 原生版，246 KB，无需任何下载步骤 |

> 安装包体积超过 Gitee 单文件 100 MB 限制，因此不放仓库，只挂在 Releases 附件里。Git 仓库内的 `win32/bin/FloatClock.exe` 是可直接运行的原生版成品。

## 使用方法

启动后右上角出现半透明时钟卡片。

| 操作 | 效果 |
|---|---|
| 左键拖动卡片 | 移动位置，松手自动记忆 |
| 右键卡片 / 右键托盘图标 | 打开功能菜单 |
| 双击托盘图标 | 唤醒并置顶窗口 |

不透明度、字号等调节统一走右键菜单（未做滚轮快捷键）。

菜单项（两版一致）：

- 始终置顶
- 鼠标穿透（不挡点击，开启后只能从托盘菜单关闭）
- 显示秒 / 显示日期
- 配色：深色 / 浅色
- 不透明度：25% / 40% / 55% / 70% / 85% / 100%
- 字号：小 / 中 / 大 / 超大
- 回到右上角
- 开机自动启动（写入 `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`，不需要管理员权限）
- 退出

配置文件位置：

| 版本 | 路径 |
|---|---|
| Win32 原生版 | exe 同目录 `floatclock.ini`（不可写时回退 `%APPDATA%\FloatClock\`） |
| Electron 安装版 | `%APPDATA%\FloatClock\config.json` |
| Electron 便携版 | exe 同目录 `FloatClock-data\config.json` |

## Win32 原生版构建

**环境要求**：MinGW-w64（g++ 13+，实测 GCC 16.2.0）+ windres。

`win32\build.ps1` 按以下顺序自动查找编译器，命中即用：

1. 仓库内 `toolchain\mingw\mingw64\bin\g++.exe`（便携工具链，推荐）
2. winget 安装的 WinLibs 包目录
3. 系统 `PATH` 里的 `g++`

**安装 MinGW**（二选一）：

```powershell
# 方式一：winget（需能访问 GitHub Releases）
winget install BrechtSanders.WinLibs.POSIX.UCRT
```

```powershell
# 方式二：便携解压到仓库内，国内网络推荐（走 GitHub 加速镜像）
# 下载 winlibs-x86_64-posix-seh-gcc-*.zip 后解压，使路径为：
#   toolchain\mingw\mingw64\bin\g++.exe
```

**编译**：

```powershell
powershell -ExecutionPolicy Bypass -File .\win32\build.ps1
```

产物：`win32\bin\FloatClock.exe`（约 246 KB，静态链接 libgcc/libstdc++，`-mwindows` 无控制台窗口）。

**验证脚本**（`win32\tools\`，均需在同一 PowerShell 会话内完成启动与截图，否则进程会被回收）：

| 脚本 | 用途 |
|---|---|
| `verify.ps1` | 启动 + 读窗口位置/内存 + 全屏、1:1、2 倍放大截图 |
| `test.ps1` | 右键菜单截图、开灯主题、配置持久化验证 |
| `test-drag.ps1` | 模拟鼠标拖动，校验位移与 ini 回写 |
| `bench.ps1` | 启动耗时、空闲 CPU、内存采集 |
| `diag.ps1` | 按 PID 枚举窗口，用于排查"进程活着但看不到窗口" |

## Electron 版构建

**环境要求**：Node.js 18+（实测 24.18.0）。

```powershell
npm install        # 安装依赖
npm start          # 开发运行（electron .）
npm run dist       # 打包，产物在 release\
```

打包配置在 `package.json` 的 `build` 字段，同时产出 NSIS 安装包与 portable 便携版，`asar: true`。

自绘部分在 `renderer\`（`index.html` / `style.css` / `app.js`），窗口与托盘逻辑在 `electron\main.js`，IPC 白名单在 `electron\preload.js`。

## 目录结构

```
electron/          Electron 版主进程、preload
renderer/          Electron 版渲染层（HTML / CSS / JS）
assets/            两版共用的图标（ico / tray png）
win32/
  src/main.cpp     Win32 原生版全部代码（约 800 行）
  res/             图标与版本信息资源
  build.ps1        原生版构建脚本
  bin/             编译产物（FloatClock.exe 已入库）
  tools/           验证与测试脚本
  verify-*.png     实测截图
tools/             图标生成、Electron 版验证脚本
release/           打包产物（.gitignore 排除，走 Releases）
toolchain/         MinGW 便携工具链（.gitignore 排除）
```

## 常见问题

**1. `npm install` 后 `npm start` 报找不到 Electron**

npm 12 起默认禁用依赖的 postinstall 脚本，Electron 的二进制不会被下载。手动补下载：

```powershell
$env:ELECTRON_MIRROR='https://npmmirror.com/mirrors/electron/'
node .\node_modules\electron\install.js
```

**2. PowerShell 提示"无法加载文件 npm.ps1，因为在此系统上禁止运行脚本"**

执行策略限制。用 `npm.cmd` 代替 `npm`，或 `powershell -ExecutionPolicy Bypass -File 脚本.ps1`。

**3. 自己改 `.ps1` 脚本后中文变乱码或语法报错**

PowerShell 5.1 按 GBK 解析无 BOM 的 UTF-8 文件。保存脚本时必须带 UTF-8 BOM：

```powershell
$enc = New-Object System.Text.UTF8Encoding $true
[IO.File]::WriteAllText($path, [IO.File]::ReadAllText($path, [Text.Encoding]::UTF8), $enc)
```

**4. Win32 版托盘图标在 Windows 11 上看不到**

Windows 11 默认把新托盘图标收进折叠区（任务栏上的 `^`）。拖出来即可常驻。

**5. 全屏游戏时时钟被盖住**

独占全屏（Exclusive Fullscreen）下任何 TopMost 窗口都盖不住，这是系统行为。把游戏改成"无边框窗口"模式即可正常悬浮。

## 已知限制

- Win32 版字体优先 `Cascadia Mono`，未安装时回退 `Consolas`；中文回退 `Microsoft YaHei UI`
- 透明窗口必须关闭 ClearType 使用灰度抗锯齿，否则文字边缘会出现彩色描边
- Electron 版透明窗口在各平台表现差异较大（Linux 需合成器支持），当前仅针对 Windows 打包

## 许可证

MIT
