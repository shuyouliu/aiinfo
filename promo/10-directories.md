# 目录站 / 月刊 / 包管理器

这一类比论坛帖子重要，但不显眼：**它们不带来当天的流量，带来的是长期的搜索入口和"被收录"的背书。**

顺序建议：先做 Scoop（成本最低、回头客最多），再投 HelloGitHub（一次性触达大量开发者），
其余按需。

---

## 一、Scoop（最值得先做）

Scoop 是 Windows 上的命令行包管理器，专收便携软件。一旦进了 extras 仓库，用户执行
`scoop install asaninfo` 就能装，而且会**自动跟着你的 Release 更新版本**。

对一个 494 KB 的绿色单文件程序来说，这是最合适的分发方式，比任何论坛帖子都长效。

manifest 已经写在 `promo/scoop/asaninfo.json`，hash 取自 GitHub Release 页面显示的 sha256。

### 提交步骤

1. Fork `https://github.com/ScoopInstaller/Extras`
2. 把 `promo/scoop/asaninfo.json` 复制成 fork 里的 `bucket/asaninfo.json`
3. 本地验证（可选但强烈建议）：
   ```powershell
   scoop install scoop-cmd  # 如果没有
   scoop bucket add extras
   # 或用 checkver 工具跑一遍
   ```
4. 提 PR，标题：`asaninfo: Add version 3.1.0`
5. PR 描述里贴一句：`Closes #...`（如果之前有人求过这个软件，搜一下 open issue）

### PR 被接受的几个前提

- 必须是**已发布的 Release 资源**，不能指向 raw 分支文件（仓库里 `win32/bin/AsanInfo.exe` 不算）
- 许可证要在 manifest 里写清楚（Apache-2.0）
- 不能有安装器（我们是 zip 解压，正好符合）
- 首次提交一般一周内会有维护者 review

### 之后每次发版的维护

manifest 里已经写了 `checkver: github` 和 `autoupdate`，Scoop 的 `Excavator` 机器人会自动发现新版本
并提 PR。你只要保证 **Release 的 tag 名是 `v3.1.0` 这种格式、zip 文件名带版本号**就行。

---

## 二、HelloGitHub（国内开源月刊）

国内开发者看开源项目最集中的地方，被收录一次能带来一批真实的 star 和 issue。
入口在他们站内（hellogithub.com）的「项目自荐」，也可以在 GitHub 仓库提 issue。

### 自荐要点

- **一句话说清楚是什么**：`一个 482 KB 的 Windows 桌面悬浮便签，纯 Win32 自绘，把项目地址和账号贴在桌面角落`
- **给一张图**：`screenshots/cover.png` 直接能用
- **强调反常识的点**：494 KB、单文件、不用 Electron、10000 行 C++ 手写 UI——月刊编辑就需要这种"有意思"的项目
- 不要写营销语，他们的选品标准是"有趣、实用、有技术含量"

---

## 三、目录站与榜单

| 站点 | 入口 | 要准备什么 | 预期 |
|---|---|---|---|
| **Portable Freeware Collection**（portablefreeware.com） | 站内 Suggest a program | 名称、简介、下载链接、截图、许可证 | **最匹配的一站**，用户就是来找绿色单文件的 |
| **AlternativeTo** | 站内 Add an app | 定位成 Sticky Notes / Windows 便签的替代品 | 长尾搜索很稳，用户会从"Sticky Notes alternatives"搜到 |
| **Softpedia** | 站内 Submit software | 需要英文描述和截图 | 老牌下载站，SEO 权重高 |
| **OSChina 开源项目** | 通过 Gitee 仓库同步 | 项目简介写清 | 国内开发者会从这里点进来 |
| **Gitee GVP / 推荐项目** | Gitee 站内申请 | star 数和活跃度是门槛 | 目前 star 少，等积累一阵再申请 |

**AlternativeTo 这一条特别值得做**：它本身是个巨大的"软件对比"搜索引擎，
把自己挂在 `Sticky Notes`、`Notepad++`（作为便携替代）这类条目的 alternatives 下，
能吃到大量自然搜索流量，而且完全不需要你持续运营。

---

## 四、awesome 列表（GitHub PR）

这类列表 star 数动辄几万，被收录后有持续的 clone 流量。

| 列表 | 是否适合 | 说明 |
|---|---|---|
| `awesome-windows` | 适合 | 收录 Windows 上的实用工具 |
| `awesome-windows-apps` 类列表 | 看情况 | 每个列表要求不同，先读 CONTRIBUTING |
| `awesome-cpp` | **不适合** | 只收库和框架，不收应用 |
| `awesome-selfhosted` | 不适合 | 要求是服务端 |

### PR 话说清三件事

```
- Name: AsanInfo
- Description: A 482 KB native Win32 floating note panel for project URLs, accounts and CLI flags. No Electron, no .NET — single exe, zero dependencies.
- Link: https://github.com/shuyouliu/aiinfo
- License: Apache-2.0
- Platform: Windows 10/11 x64
```

格式严格照着文件里相邻条目写（字母序、链接形式、description 结尾有没有句号），
这类 PR 被拒基本都是因为格式。

---

## 五、通用素材包（贴任何表单都用这套）

**一句话（中文）**
> 482 KB 单文件 Windows 桌面悬浮便签：项目地址、账号、启动参数贴在桌面角落，一眼可见。

**一句话（英文）**
> A 482 KB single-file floating note panel for Windows — projects, URLs and accounts one glance away. Native Win32, no Electron, no .NET.

**短简介（50 字内）**
> 常驻桌面的半透明便签，按项目分栏，自动给 URL/路径/参数/账号上色。折叠成小胶囊，防烧屏。绿色单文件，数据存在本地。

**标签**
```
windows, win32-api, direct2d, cpp, portable-applications, single-executable,
no-electron, account-manager, desktop-widget, notepad, sticky-notes
```

**截图规格**

| 用途 | 尺寸 | 文件 |
|---|---|---|
| 通用封面 / 社交预览 | 1200×630 | `screenshots/cover.png` |
| 演示动图 | 560 宽 GIF | `screenshots/demo.gif` |
| 主界面 | 原尺寸 PNG | `screenshots/main.png` |
| 折叠态 | 原尺寸 PNG | `screenshots/mini.png` |
| 多页 | 原尺寸 PNG | `screenshots/pages.png` |

缺一张账号页的截图——账号管理是正式版的新卖点，但 README 里那一节没有配图。
补一张（列表 + 展开显示状态历史）会明显提升说服力。

---

## 六、按投入产出排个序

如果时间有限，只做这四件：

1. **Scoop PR**（半天，长期自动更新，最省事）
2. **HelloGitHub 自荐**（半小时，一次触达大量开发者）
3. **AlternativeTo 收录**（一小时，长期吃自然搜索）
4. **一篇掘金技术文**（见 `06-juejin.md`，一天，但可能被转载）

论坛帖子（01~05）是短跑，这四件是长跑。两者不冲突，但别只做短跑。