# Reddit / Product Hunt（英文）

英文渠道的作用和中文不一样：**Reddit 带来的是国际用户和 issue，Product Hunt 带来的是当天的一波
曝光和反向链接**。两边都不追求转化，追求的是"被看见一次"。

发之前先做一件事：确认 GitHub 仓库首页的英文 README 渲染正常（`README.en.md` 已经在，
`main` 分支上能直接打开）。老外点进来只会看仓库，不会去看 Gitee。

---

## Reddit

### 选版块

| 版块 | 合适度 | 说明 |
|---|---|---|
| `r/coolgithubprojects` | 高 | 专门收 GitHub 开源项目，自我推广是常态，最省事 |
| `r/SideProject` | 高 | 自己做的项目，欢迎分享，容忍度高 |
| `r/software` | 中 | 流量大，但对自我推广有比例要求，先看看侧栏和置顶规则 |
| `r/opensource` | 中 | 偏讨论，纯推广帖容易被当成广告 |
| `r/Windows10` / `r/Windows11` | 低 | 版规普遍严格禁止自我推广，不建议 |
| `r/programming` | 低 | 只认技术内容，发项目链接基本会被删 |

**推荐顺序**：`r/coolgithubprojects` → `r/SideProject` → （有反馈后再考虑 `r/software`）。
每发一个之间隔几天，别同一天铺三个版块。

### r/coolgithubprojects 帖

**标题**

`AsanInfo - a 482 KB native Win32 note panel for project URLs and accounts (no Electron, no .NET)`

**正文**

> I keep switching between a dozen projects, and each one has a handful of things I need constantly:
> a staging URL, a test DB account, a JVM flag string, a deploy path. They were scattered across
> docs, chat history and bookmarks.
>
> So I wrote a small always-on-top panel that sits in a corner of the desktop: a list of projects on
> the left, the notes for the selected project on the right. Collapse it into a tiny pill when you
> don't need it.
>
> The part I care about: **494 KB, single exe, zero dependencies.** No Electron, no .NET, no bundled
> browser. C++ with Win32 + Direct2D, 10,167 lines across 12 files. Cold start ~0.2 s, ~72 MB working set.
>
> A few things that turned out to matter more than I expected:
>
> - Per-line color rules: URLs blue, filesystem paths purple, `-D`/`--` flags orange, `user/pass` green
> - Autosave 120 ms after you stop typing, written to a `.tmp` file first and atomically renamed
> - Revision history, one snapshot per minute per page
> - Anti burn-in for the collapsed pill: nudges itself 2-4 px every 45 s, dims after 30 s idle
> - F10 grabs a screenshot of the whole virtual desktop, hiding itself first
>
> Data lives in a `data\` folder next to the exe — copy the folder, that's the migration.
>
> Windows 10/11 x64, Apache-2.0. Build needs nothing but MinGW:
> `winget install BrechtSanders.WinLibs.POSIX.UCRT` then `build.ps1`.
>
> Repo: https://github.com/shuyouliu/aiinfo (English README inside)
>
> Happy to answer anything about the Win32/Direct2D side — borderless windows, custom scrollbars,
> IME candidate positioning, or how to get a GUI down to half a megabyte.

### r/SideProject 帖

标题和正文同上，但开头换成更个人化的：

> Spent a few weekends on this: a floating note panel for Windows that I actually use every day at work.
> Not a startup, not monetized — it's Apache-2.0 and the whole thing compiles to a single 494 KB exe.

### 发帖注意

- **当天守着评论**。有人问"为什么不直接用 Tauri"，正面答："Tauri 是好选择，但需要 WebView2 运行时，
  而我要的是拷到任何一台机器双击就跑。"
- **不要说 "please star"**，Reddit 对这句极度反感
- 有人在评论里报 bug，回复里认下来，然后 24 小时内推一个 fix，并在 commit message 里带上对方用户名
- 标题里别用感叹号，非常容易被当成 spam

---

## Product Hunt

### 什么时候上

选一个**周二到周四**（美西时间 00:01 上线）。周一周五流量差，周末基本没人看。

上线前需要准备：一个 GitHub 仓库（已有）、几张图（`screenshots/cover.png` 可以用，但 PH 要求
**正方形或 16:9 的缩略图**，最好单独做一张 1200×630 的）、以及一段 60 词以内的 tagline。

### Tagline（60 词内）

`A 482 KB floating note panel for Windows. Native Win32, no Electron, no .NET — projects, URLs and accounts one glance away.`

### Description

> AsanInfo is a lightweight always-on-top panel for people who juggle many projects.
>
> Left column: your projects. Right side: the notes for the selected one — staging URLs, test accounts,
> JVM flags, deploy paths. Color rules highlight URLs, paths, CLI flags and credentials so you can find
> the line you need without reading everything.
>
> It compiles to a single 494 KB executable with zero runtime dependencies. Cold start is about 0.2 seconds
> and the working set is roughly 72 MB.
>
> Collapse it into a small pill when you're not using it, with anti burn-in nudging. Autosave with atomic
> writes, and a per-minute revision history so a bad edit is never fatal.
>
> Windows 10/11 x64 · Apache-2.0 · Source on GitHub.

### First comment（上线后自己补一条）

> Maker here. The interesting constraint for me was size: no Electron, no .NET, no bundled browser —
> just C++ with Win32 and Direct2D, 10,167 lines. Happy to talk about borderless windows, custom-drawn
> scrollbars, or IME handling if anyone's into that.
>
> It's a tool I built for my own workflow, so feedback on what's missing is genuinely useful.

### 注意

- PH 上线只有 24 小时窗口，当天要在自己的社交账号上带链接发一次
- 不要买 upvote，被发现会直接沉底
- 结果不重要——**大量用户会从 PH 的归档页长期搜到它**，这才是主要价值
- 上线后把 PH 徽章挂到 README 里（`![Product Hunt](...)`），是个长期的反向链接