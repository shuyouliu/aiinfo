# FloatClock 项目信息底座

一个常驻桌面、半透明悬浮的项目信息面板。把散落在聊天记录、记事本、浏览器书签里的项目信息（地址、账号、部署路径、启动参数、版本号……）统一存起来，**切项目、查内容、点一下行号就复制**，随时导出 txt 备份。

编辑区就像记事本：整块纯文本，随时可改，空行自己分段。区别是它认得你贴进去的东西——链接、账号、路径、启动参数各自上色，点行号复制整行，双击把 `账号/密码` 整对选中。

定位是"底座"：数据结构从第一天就留了扩展位（版本号、项目归属），后续加功能不用重做存储层。

提供两条独立技术路线，按需取用：

| 版本 | 定位 | 技术栈 | 体积 | 启动 | 内存 |
|---|---|---|---|---|---|
| **Electron 版**（功能主版本） | 多项目管理、搜索、导出 | Electron 45 + CodeMirror 6 + HTML/CSS/JS | 116 MB（安装包） | 约 700 ms | 约 120 MB |
| **Win32 原生版**（轻量时钟） | 只要一个能悬浮的时钟 | C++ / Win32 / Direct2D | **246 KB** | 95 ms | 35 MB |

两版共用图标与配色思路，但功能已经分叉：**需要管理项目信息就用 Electron 版，只要极致轻量的悬浮时钟就用 Win32 版。**

## 直接使用

不想编译，去 Releases 下载成品：

**https://gitee.com/shuyouliu/aiinfo/releases**

| 下载文件 | 说明 |
|---|---|
| `FloatClock-Portable-1.2.0.exe` | 免安装，双击即用，数据存在 exe 同目录 `FloatClock-data\` |
| `FloatClock-Setup-1.2.0.exe` | 安装版，可自定义路径，生成桌面与开始菜单快捷方式 |
| `FloatClock.exe`（仓库内 `win32/bin/`） | Win32 原生时钟，246 KB，无需下载步骤 |

> 安装包超过 Gitee 单文件 100 MB 限制，因此不入库，只挂在 Releases 附件里。

## 快速上手

启动后右上角出现一个半透明面板，左栏是项目，右边就是当前项目的一整块文本——**像记事本一样，随时可以改**。

### 内容怎么写

不用管格式，整段粘进去就行。**用空行把"会一起用的一组"分开**，这样右键"复制本段"刚好拿到你要的那一组：

```
原型：http://10.0.0.10:8080/doc.html
需求文档：http://10.0.0.10:8080/device.pdf

/opt/app/deploy

10.0.0.10
http://10.0.0.10:8080/login  demo/demo123

-Dspring.cloud.nacos.discovery.service=demo-local
-Dxxl-job.enable=false
-Dspring.kafka.consumer.group-id=testdemo-local

v1.0.0.0

10.0.0.10  3306  demo_user  1.0.0
mysql 10.0.0.10
```

空行不占内容，纯为分组。不想要分段也行，直接连着写，只是"复制本段"会连成一大段。

编辑器会顺手给你上色，不影响原文：

| 颜色 | 识别到的东西 | 例子 |
|---|---|---|
| 蓝 | 链接 | `http://…`、`原型：http://…` 混合行 |
| 绿 | 账号密码 | `demo/demo123`、`dev/123456` |
| 紫 | 路径 | `/opt/app/deploy`、`D:\work\logs` |
| 橙 | 启动参数 | `-Dspring.cloud.nacos…`、`--server.port=8080` |

### 怎么取内容

| 操作 | 效果 |
|---|---|
| 拖选任意文字 | 想选几个字就选几个字，`Ctrl+C` 照常 |
| 单击左侧行号 | 复制整行（最顺手的一招，行号会亮一下） |
| 双击 `账号/密码` | **整对一起选中**，不用小心翼翼地对齐 |
| 右键 | 复制选中 / 复制本行 / 复制本段 / 打开链接 / 选中整行 / 选中整段 / 全选 |
| 底部"复制全部" | 整个项目一次性复制走 |

"打开链接"会从 `原型：http://…` 这种混排行里自动抠出 URL，不会把"原型："带进浏览器。

### 项目操作

| 操作 | 效果 |
|---|---|
| 点击左栏项目 | 切换，右侧立即换成该项目的文本 |
| 左栏 `＋` | 新建项目 |
| 点击顶部项目名 | 直接改名，回车生效 |
| 右键左栏项目 | 删除（会二次确认，提示先导出） |

### 搜索

搜索框输入即高亮，右侧显示命中情况：

- 还没翻的时候显示 `7 处`
- 回车往下跳，`Shift+回车` 往上跳，显示 `3/7`，当前这条底色更亮
- 点右侧按钮切到 **全部项目**，搜索范围变成所有项目，**左栏每个项目后面直接显示命中数**（0 处会变暗），点进去自动跳到第一条命中

`Ctrl+F` 聚焦搜索框，`Esc` 清空。

### 导出备份

| 入口 | 产物 |
|---|---|
| 底部"导出当前" | 单个项目的 txt，文件名取项目名 |
| 底部"导出全部" / 右键菜单 | 全部项目合并成一个带分隔线的 txt |

导出就是原始文本，空行分段也原样保留，方便塞进网盘、邮件或另一台电脑。

### 悬浮与外观

| 操作 | 效果 |
|---|---|
| 拖动标题栏 | 移动窗口，松手记忆位置 |
| 标题栏 `—` | 折叠成 300×60 的小条（只显示项目名、条数、时间） |
| 点小条 | 展开回完整面板 |
| 标题栏 `☰` / 右键托盘图标 | 功能菜单 |

菜单项（Electron 版）：

- 始终置顶
- 鼠标穿透（不挡点击，开了只能从托盘菜单关掉）
- 折叠为小条
- 配色：深色 / 浅色
- 不透明度：35% / 50% / 65% / 80% / 90% / 100%
- 导出当前项目为 txt
- 导出全部项目
- 回到右上角
- 开机自动启动（写 `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`，不需要管理员权限）
- 退出

`双击托盘图标` 可随时把窗口唤回最前。

## 数据存在哪

| 版本 | 数据文件 |
|---|---|
| Electron 安装版 | `%APPDATA%\FloatClock\projects.json`（全部项目文本）+ `config.json`（外观与位置） |
| Electron 便携版 | exe 同目录 `FloatClock-data\projects.json` |
| Win32 原生版 | exe 同目录 `floatclock.ini` |

`projects.json` 是唯一的真实数据源，结构简单——每个项目就是一个字符串，`\n` 换行，空行即分段：

```json
{
  "version": 2,
  "activeProjectId": "p_xxx",
  "projects": [
    {
      "id": "p_xxx",
      "name": "设备管理平台",
      "text": "原型：http://10.0.0.10:8080/doc.html\n\n/opt/app/deploy\n\n10.0.0.10",
      "updatedAt": 1700000000000
    }
  ]
}
```

早期版本是"一行一条"的 `items` 数组（`version: 1`），启动时自动迁移成 `text`，迁移规则是在类型跳变处补一个空行还原分段，原文一行不丢。目标文件带 BOM 也能读（用记事本手改过就不会白改）。

**备份方式**：拷走 `projects.json` 即可；或者用"导出全部"生成 txt。文件夹层面整个 `FloatClock-data` 拷走也能在别的机器直接恢复。

## 构建

### Electron 版（功能主版本）

**环境**：Node.js 18+（实测 24.18.0）

```powershell
npm install        # 安装依赖
npm run build:cm   # 重新打包 CodeMirror 6（改了 tools/cm-entry.js 才需要）
npm start          # 开发运行
npm run dist       # 打包，产物在 release\
```

`renderer/vendor/codemirror.bundle.js` 已入库（约 287 KB），**拉下代码不跑 `build:cm` 也能直接启动**。只有要增删 CodeMirror 的扩展时，才改 `tools/cm-entry.js` 再重新打包——用 esbuild 打成 IIFE，全局名 `CM6`。

打包配置在 `package.json` 的 `build` 字段，同时产出 NSIS 安装包与 portable 便携版。

代码分工：

```
electron/main.js      主进程：窗口、托盘、菜单、数据落盘与迁移、导出、剪贴板
electron/preload.js   IPC 白名单（contextIsolation 开启，渲染层拿不到 Node）
renderer/index.html   界面结构
renderer/style.css    双主题 + 透明度 + 编辑器主题（CodeMirror 部分提高一级特异性）
renderer/app.js       项目/编辑器/搜索/右键菜单/导出的全部交互
renderer/vendor/      CodeMirror 6 的打包产物（esbuild 生成，勿手改）
tools/cm-entry.js     CodeMirror 6 打包入口，决定最终打进 bundle 的 API
```

### Win32 原生版（轻量时钟）

**环境**：MinGW-w64（g++ 13+，实测 16.2.0）+ windres。

`win32\build.ps1` 按以下顺序查找编译器，命中即用：

1. 仓库内 `toolchain\mingw\mingw64\bin\g++.exe`（便携工具链，推荐）
2. winget 安装的 WinLibs 包目录
3. 系统 `PATH` 里的 `g++`

```powershell
# 安装 MinGW（二选一）
winget install BrechtSanders.WinLibs.POSIX.UCRT

# 或者下载 winlibs-x86_64-posix-seh-gcc-*.zip 解压，使路径为：
#   toolchain\mingw\mingw64\bin\g++.exe
```

```powershell
powershell -ExecutionPolicy Bypass -File .\win32\build.ps1
```

产物：`win32\bin\FloatClock.exe`（约 246 KB，静态链接，`-mwindows` 无控制台窗口）。

验证脚本在 `win32\tools\`，都必须在**同一个 PowerShell 会话内**完成启动与截图，否则进程会被回收：

| 脚本 | 用途 |
|---|---|
| `verify.ps1` | 启动 + 读窗口位置/内存 + 截图 |
| `test.ps1` | 右键菜单、浅色主题、配置持久化 |
| `test-drag.ps1` | 模拟拖动，校验位移与 ini 回写 |
| `bench.ps1` | 启动耗时、空闲 CPU、内存采集 |
| `diag.ps1` | 按 PID 枚举窗口，排查"进程活着但看不到窗口" |

## 目录结构

```
electron/            Electron 版主进程与 preload
renderer/            Electron 版渲染层（HTML / CSS / JS）
  vendor/            CodeMirror 6 打包产物（esbuild 生成，勿手改）
assets/              两版共用图标（ico / tray png）
tools/cm-entry.js    CodeMirror 6 打包入口
win32/
  src/main.cpp       Win32 原生时钟全部代码（约 800 行）
  res/               图标与版本信息资源
  build.ps1          原生版构建脚本
  bin/               编译产物（FloatClock.exe 已入库）
  tools/             验证与测试脚本
release/             打包产物（.gitignore 排除，走 Releases）
toolchain/           MinGW 便携工具链（.gitignore 排除）
```

## 常见问题

**1. `npm start` 报找不到 Electron**

npm 12 起默认禁用依赖的 postinstall 脚本，二进制不会自动下载。手动补：

```powershell
$env:ELECTRON_MIRROR='https://npmmirror.com/mirrors/electron/'
node .\node_modules\electron\install.js
```

**2. PowerShell 提示"无法加载文件 npm.ps1，因为在此系统上禁止运行脚本"**

执行策略限制。用 `npm.cmd` 代替 `npm`，或 `powershell -ExecutionPolicy Bypass -File 脚本.ps1`。也可以直接调用 `.\node_modules\electron\dist\electron.exe .`。

**3. 改了 `.ps1` 脚本后中文变乱码或语法报错**

PowerShell 5.1 按 GBK 解析无 BOM 的 UTF-8 文件，保存脚本必须带 UTF-8 BOM。

顺带一条：**不要用 `Get-Content` / `Set-Content` 批量改含中文的源码文件**，它们会按 ANSI 转码，把换行和引号一起破坏。改代码用编辑器。

**4. `npm run build:cm` 报 esbuild 没装好 / `npm.ps1` 无法运行**

npm 12 会拦下依赖的 postinstall，但 esbuild 的二进制通常已经解压好了，可以直接绕过 npm 调用：

```powershell
node node_modules\esbuild\bin\esbuild tools/cm-entry.js --bundle --format=iife `
  --global-name=CM6 --minify --outfile=renderer\vendor\codemirror.bundle.js
```

注意全局名必须是 `CM6`：bundle 里的 `var CM` 会和 `app.js` 顶部的 `const CM` 撞名，直接白屏。

**5. 改编辑器样式不生效**

CodeMirror 的默认主题是运行时注入 `<style>` 的，和本项目的规则同优先级但更晚生效。所以 CM 相关的选择器统一写成 `.cm-editor .cm-xxx`（高一级特异性），改样式时照这个来。

**6. 面板太透明，背景文字看不清**

右键菜单 → 不透明度调到 90% 或 100%。

**7. 托盘图标在 Windows 11 上看不到**

Windows 11 默认把新图标收进折叠区（任务栏的 `^`），拖出来即可常驻。

**8. 全屏游戏时窗口被盖住**

独占全屏（Exclusive Fullscreen）下任何 TopMost 窗口都盖不住，这是系统行为。把游戏改成"无边框窗口"模式即可。

**9. 数据会丢吗**

每次修改都会在 300 ms 内写入 `projects.json`，退出前还会再落盘一次。真正会丢的情况只有手动删文件或磁盘故障——所以建议定期"导出全部"留一份 txt。

## 已知限制

- 目前只针对 Windows 打包；Electron 版代码本身跨平台，macOS/Linux 需另行补透明窗口与托盘适配
- Win32 版仍是纯时钟，不包含项目管理功能
- 内容就是纯文本（有意为之，保证导出即所见），没有富文本、表格、附件
- 没有多份快照/版本历史，改错了靠 `Ctrl+Z`，再不行就靠导出过的 txt
- 长行会软换行，窗口宽度固定 540×660（暂时不能拖拽缩放）
- 透明窗口必须关闭 ClearType 使用灰度抗锯齿（仅 Win32 版涉及），否则文字边缘有彩色描边

## 后续可以加什么

存储层已经留好结构，下面这些都不用改数据格式：

- 按项目收藏常用片段，一键复制多行组合（如整套启动参数）
- 项目模板，新建时自动带一批固定字段
- 导入 txt 反向恢复，或从旧版 items 有损还原
- 全局快捷键唤出并直接进入搜索
- 窗口可拖拽缩放，记住每个显示器下的尺寸

## 许可证

MIT
