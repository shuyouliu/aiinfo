# FloatClock

一个常驻桌面右上角的**悬浮项目信息面板**：把项目地址、账号、启动参数、本地路径这些随时要查的东西贴在屏幕上，
背景半透、文字实心，不挡视线也不吃内存。

- **单文件 305 KB**，纯 Win32 + Direct2D/DirectWrite，静态链接，无运行时、无 Electron、无 Web 引擎
- 首次出窗口约 50 ms；空闲约 71 MB 工作集（50 MB 私有），每秒重绘一次 CPU 约 2%
- 滚动一帧约 9 ms（200% DPI、1184×1424 整窗重绘）

## 为什么不用 Electron

上一版是 Electron + CodeMirror 6。体积账很直白：

| | Electron 版（1.2.0） | 现在（2.0.0） |
|---|---|---|
| 安装包 | 116 MB | — |
| 解包后 | 239 MB 主 exe + 49 MB locales + 24 MB dxcompiler… ≈ 360 MB | 305 KB |
| 空载内存 | 约 120 MB | 约 71 MB 工作集 |
| 冷启动 | 约 700 ms | 约 50 ms |

100 MB 不是 CodeMirror 的问题——CodeMirror 打进的 bundle 只有 287 KB，占 0.08%。
成本全在 Chromium 运行时本身。只要还留着 Electron，体积就不可能低于 100 MB，
所以 2.0 换成了纯 Win32 自绘：文本编辑、折行、光标、输入法、着色、搜索全部自己实现。

剩下的 68 MB 主要是 Direct2D 软件栅格化和 6.7 MB 的位图缓冲（1184×1424×4，
200% DPI 下的整窗画布），不是代码本身的开销。

## 功能

**面板**

- 多项目：左栏列表切换，`+` 新建，右键项目行重命名/删除
- 标题栏可拖动；滚轮直接调透明度；`☰` 打开窗口菜单
- 折叠成 300×60 小条（`—` 收起、`›` 展开），小条上显示项目名、行数、时间
- 置顶、鼠标穿透、深/浅色主题、不透明度、开机自启，全部可在菜单里切换并持久化
- 系统托盘常驻，双击唤回

**编辑**

- 记事本式直接编辑，自动落盘（停止输入 300 ms 后保存，退出前再存一次）
- 撤销/重做（Ctrl+Z / Ctrl+Y），跨行选择，Shift+方向键、Home/End、PgUp/PgDn
- 折行：CJK 全角/半角分别测量，超出宽度自动换行，行号只在逻辑行首显示
- 右侧常驻 6 px 细滚动条：滑块高度按视口占比，可拖动、可点槽翻页，悬停自动加宽
- 滚轮一格 3 行；连发的滚轮消息合并成一帧，滚到顶/底不再空转重绘
- 点行号槽**直接复制整行**
- 双击账号 `user/pass` 选中整对；双击链接只选单词
- 输入法（IME）候选窗跟随光标，组合串自己画，不用系统那个灰框

**着色（四类）**

| 类型 | 例子 | 颜色 |
|---|---|---|
| 链接 | `http://172.20.72.2:3000/doc.html` | 蓝 |
| 路径 | `/usr/local/app`、`e:\222` | 紫 |
| 启动参数 | 整行以 `-D` / `--` 开头 | 橙 |
| 账号 | `admin/p@ss123` | 绿 |

**搜索**

- Ctrl+F 聚焦搜索框，回车下一个、Shift+回车上一个，Esc 清空
- 命中高亮 + 黄色当前命中；自动滚动到命中并选中，可直接 Ctrl+C
- 范围按钮切「本项目 / 全部」：全部模式下左栏显示每个项目的命中数

**导出**

- 状态栏：复制全部 / 导出当前 / 导出全部
- 导出为 UTF-8（带 BOM，Excel/记事本不乱码）的 `.txt`
- 编辑器右键菜单：复制选中 / 复制本行 / 复制本段 / 打开链接 / 选中整行 / 选中整段 / 全选

## 编译

只需要 MinGW-w64（g++ 16 及以上，UCRT 版）：

```powershell
winget install BrechtSanders.WinLibs.POSIX.UCRT
.\win32\build.ps1
```

- 产物：`win32\bin\FloatClock.exe`（单文件，无 DLL 依赖）
- 仓库内自带 `toolchain\mingw` 时优先用它，其次找 WinLibs 安装目录，最后找 PATH 里的 `g++`
- 关键编译选项：`-Os -s -static -fno-rtti -fno-exceptions -Wl,--gc-sections`
  （`-fno-exceptions` 需要源码里不含 `std::regex`，着色扫描因此是手写的）

## 数据与配置

| 文件 | 位置 | 说明 |
|---|---|---|
| `projects.json` | `%APPDATA%\FloatClock\projects.json` | 全部项目（v2 格式，与 Electron 版同路径同格式，可直读） |
| `floatclock.ini` | exe 同目录（不可写时退到 `%APPDATA%\FloatClock\`） | 主题/透明度/位置/置顶/折叠/自启 |

- 从 1.2.0 升级：`projects.json` 直接复用，无需转换
- 首次运行会尝试读 `%APPDATA%\FloatClock\config.json`（Electron 版配置），把主题、透明度、窗口位置搬进 ini
- v1 旧数据（只有 `items[]`）会自动迁移成 v2 的项目结构

## 源码结构

```
win32/
  build.ps1        构建脚本（定位工具链 → windres → g++ 多文件编译）
  res/app.rc       图标 + 版本信息
  res/app.ico
  src/common.h     尺寸常量、配色、数据结构、全局状态、跨文件函数声明
  src/main.cpp     入口、窗口过程、DIB/Direct2D 渲染管线、UpdateLayeredWindow
  src/paint.cpp    布局计算 + 外框绘制（背景层：阴影/卡片/分隔线；前景层：标题栏/搜索栏/侧栏/状态栏/小条/提示条）
  src/editor.cpp   编辑区绘制（文字、选区、光标、行号、搜索高亮、着色、滚动条）+ 行级 TextLayout 缓存
  src/text.cpp     文本模型：折行、偏移↔行列、光标定位、撤销栈、着色扫描（手写，不用 regex）
  src/input.cpp    鼠标 / 键盘 / 输入法
  src/shell.cpp    ini 读写、托盘、窗口菜单、编辑器右键菜单、导出、折叠
  src/store.cpp    projects.json 读写、v1 迁移、导出文本
  src/json.cpp     手写递归下降 JSON（不引第三方）
  src/ui.cpp       命中测试、搜索、提示条状态
```

## 渲染管线要点

窗口是 `WS_EX_LAYERED` + `UpdateLayeredWindow(ULW_ALPHA)`，每帧画到一张 32 位 DIBSection 上：

1. **背景层**（阴影、卡片底、各条分隔线、搜索框底）画一次后缓存成像素快照，
   只在主题/透明度/尺寸/DPI 变化时重建（用 FNV 签名 `BackdropSignature()` 判定失效）。
   下次重绘只需一次 `memcpy` 把快照搬回来——整帧最贵的 5 层近似高斯阴影就被摊平了。
2. 前景层（文字、选区、光标、高亮、滚动条）直接叠在快照上，因此这一步**不能再 Clear**。
3. `ID2D1DCRenderTarget->BindDC` → BeginDraw → 按 DIP 坐标绘制（RT 的 DPI 设为系统 DPI，DIP 自动映射到物理像素）
4. EndDraw → `UpdateLayeredWindow` 整体提交

另外两处关键优化：

- **行级 `IDWriteTextLayout` 缓存**：滚动只改 y 偏移、不改内容，成型结果可复用；
  因为 layout 的 drawing effect 存的是画刷指针，画刷必须持久（每帧只 `SetColor`，不重建）。
- **合并重绘**：`RepaintAsync()` 用 `PostMessage` 排队，队列里最多一个重绘请求，
  所以一次滚 60 格只画最后一帧（实测 60 条消息耗 16 ms）。

代价是 layered window **不能承载任何子窗口控件**——EDIT、RichEdit、Scintilla 都画不出来，
所以编辑器（含 IME 组合串）是纯自绘的。好处是"背景透出 + 文字实心"这种效果反而只有自绘能做到。

## 已验证

- 数据往返：863 字节 `projects.json` 读入后原样写回（中文、项目 id、activeProjectId、换行全部一致）
- 200% DPI（192 dpi）：布局按 DIP 等比放大，1 像素细线不发虚
- 折叠/展开、透明度、主题切换、托盘、导出命名
- 滚动：400 行文档滚轮、滑块拖动、点槽翻页、滚到顶/底边界都正确，滑块位置与文档位置同步；
  部分可见的行被裁在正文区内，不会溢到标题栏/状态栏
- 背景层缓存在主题切换、折叠↔展开时正确失效重建
