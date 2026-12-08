# FloatClock 项目信息底座

一个常驻桌面、半透明悬浮的项目信息面板。把散落在聊天记录、记事本、浏览器书签里的项目信息（地址、账号、部署路径、启动参数、版本号……）统一存起来，**切项目、查条目、点一下就复制**，随时导出 txt 备份。

定位是"底座"：数据结构从第一天就留了扩展位（版本号、置顶、项目归属），后续加功能不用重做存储层。

提供两条独立技术路线，按需取用：

| 版本 | 定位 | 技术栈 | 体积 | 启动 | 内存 |
|---|---|---|---|---|---|
| **Electron 版**（功能主版本） | 多项目管理、搜索、导出 | Electron 45 + HTML/CSS/JS | 116 MB（安装包） | 约 700 ms | 约 120 MB |
| **Win32 原生版**（轻量时钟） | 只要一个能悬浮的时钟 | C++ / Win32 / Direct2D | **246 KB** | 95 ms | 35 MB |

两版共用图标与配色思路，但功能已经分叉：**需要管理项目信息就用 Electron 版，只要极致轻量的悬浮时钟就用 Win32 版。**

## 直接使用

不想编译，去 Releases 下载成品：

**https://gitee.com/shuyouliu/aiinfo/releases**

| 下载文件 | 说明 |
|---|---|
| `FloatClock-Portable-1.1.0.exe` | 免安装，双击即用，数据存在 exe 同目录 `FloatClock-data\` |
| `FloatClock-Setup-1.1.0.exe` | 安装版，可自定义路径，生成桌面与开始菜单快捷方式 |
| `FloatClock.exe`（仓库内 `win32/bin/`） | Win32 原生时钟，246 KB，无需下载步骤 |

> 安装包超过 Gitee 单文件 100 MB 限制，因此不入库，只挂在 Releases 附件里。

## 快速上手

启动后右上角出现一个半透明面板，左栏是项目，右栏是这个项目的全部信息条目。

### 第一条信息怎么加

在底部输入框里**整段粘贴**，回车即可。多行文本会按行自动拆成多条：

```
原型：http://10.0.0.10:8080/doc.html
需求文档：http://10.0.0.10:8080/device.pdf
/opt/app/deploy
10.0.0.10
http://10.0.0.10:8080/login  demo/demo123
-Dspring.cloud.nacos.discovery.service=demo-local
v1.0.0.0
```

不需要写任何格式。原文怎么存就怎么存，显示时自动识别类型并用颜色区分：

| 色点 | 类型 | 例子 |
|---|---|---|
| 蓝 | 链接 | `http://…`、`原型：http://…` 混合行 |
| 绿 | IP | `10.0.0.10`、`10.0.0.10:3306` |
| 紫 | 路径 | `/opt/app/deploy`、`D:\work` |
| 橙 | 启动参数 | `-Dxxl-job.enable=false` |
| 粉 | 账号密码 | `demo/demo123` |
| 灰 | 纯数字 / 普通文本 | `10000001`、`v2.0.0.0` |

### 条目操作

| 操作 | 效果 |
|---|---|
| 单击条目 | 复制整行，右下角提示"已复制" |
| 双击条目 | 行内编辑，回车保存，Esc 取消 |
| 右键条目 | 复制整行 / 只复制链接 / 打开链接 / 编辑 / 置顶显示 / 删除 |

"只复制链接"会从 `原型：http://10.0.0.10:8080/doc.html` 里只抠出 URL，粘贴到浏览器地址栏直接能用。

置顶的条目会排在最上面，适合放常用入口。

### 项目操作

| 操作 | 效果 |
|---|---|
| 点击左栏项目 | 切换，右侧立即换成该项目的条目 |
| 左栏 `＋` | 新建项目 |
| 点击顶部项目名 | 直接改名，回车生效 |
| 右键左栏项目 | 删除（会二次确认，提示先导出） |

### 搜索

搜索框输入即过滤，右侧实时高亮命中部分。

点搜索框右侧的按钮可在 **当前项目 / 全部项目** 之间切换——切到"全部项目"就是跨项目全局搜索，结果里会带来源项目名。

`Ctrl+F` 聚焦搜索框，`Esc` 清空。

### 导出备份

| 入口 | 产物 |
|---|---|
| 底部"导出当前" | 单个项目的 txt，文件名取项目名 |
| 底部"导出全部" / 右键菜单 | 全部项目合并成一个带分隔线的 txt |

导出格式就是纯文本，方便塞进网盘、邮件或另一个电脑。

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
| Electron 安装版 | `%APPDATA%\FloatClock\projects.json`（条目）+ `config.json`（外观与位置） |
| Electron 便携版 | exe 同目录 `FloatClock-data\projects.json` |
| Win32 原生版 | exe 同目录 `floatclock.ini` |

`projects.json` 是唯一的真实数据源，结构简单：

```json
{
  "version": 1,
  "activeProjectId": "p_xxx",
  "projects": [
    {
      "id": "p_xxx",
      "name": "设备管理平台",
      "items": [
        { "id": "i_xxx", "text": "10.0.0.10", "pinned": false }
      ],
      "updatedAt": 1700000000000
    }
  ]
}
```

**备份方式**：拷走 `projects.json` 即可；或者用"导出全部"生成 txt。文件夹层面整个 `FloatClock-data` 拷走也能在别的机器直接恢复。

## 构建

### Electron 版（功能主版本）

**环境**：Node.js 18+（实测 24.18.0）

```powershell
npm install        # 安装依赖
npm start          # 开发运行
npm run dist       # 打包，产物在 release\
```

打包配置在 `package.json` 的 `build` 字段，同时产出 NSIS 安装包与 portable 便携版。

代码分工：

```
electron/main.js      主进程：窗口、托盘、菜单、数据落盘、导出、剪贴板
electron/preload.js   IPC 白名单（contextIsolation 开启，渲染层拿不到 Node）
renderer/index.html   界面结构
renderer/style.css    双主题 + 透明度 + 类型配色
renderer/app.js       项目/条目/搜索/编辑/导出的全部交互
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
assets/              两版共用图标（ico / tray png）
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

**4. 面板太透明，背景文字看不清**

右键菜单 → 不透明度调到 90% 或 100%。

**5. 托盘图标在 Windows 11 上看不到**

Windows 11 默认把新图标收进折叠区（任务栏的 `^`），拖出来即可常驻。

**6. 全屏游戏时窗口被盖住**

独占全屏（Exclusive Fullscreen）下任何 TopMost 窗口都盖不住，这是系统行为。把游戏改成"无边框窗口"模式即可。

**7. 数据会丢吗**

每次修改都会在 300 ms 内写入 `projects.json`，退出前还会再落盘一次。真正会丢的情况只有手动删文件或磁盘故障——所以建议定期"导出全部"留一份 txt。

## 已知限制

- 目前只针对 Windows 打包；Electron 版代码本身跨平台，macOS/Linux 需另行补透明窗口与托盘适配
- Win32 版仍是纯时钟，不包含项目管理功能
- 条目没有富文本，就是纯文本一行一条（有意为之，保证导出即所见）
- 单个项目条目数没有硬上限，但几千条以上时列表渲染会开始变慢
- 透明窗口必须关闭 ClearType 使用灰度抗锯齿（仅 Win32 版涉及），否则文字边缘有彩色描边

## 后续可以加什么

存储层已经留好结构，下面这些都不用改数据格式：

- 条目分组 / 标签
- 一键复制"部署命令"这类多行组合片段
- 项目模板，新建时自动带一批固定字段
- 导入 txt 反向恢复
- 全局快捷键唤出并直接进入搜索

## 许可证

MIT
