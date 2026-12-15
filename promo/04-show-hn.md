# Show HN 文案

**标题**（直接用这一行，Show HN 的标题格式是固定的）：

```
Show HN: AsanInfo – a 482 KB native Win32 note panel (no Electron)
```

**正文**（可选，HN 里可以只发链接；补一段短的自我介绍更容易有讨论）：

---

Hi HN,

I keep switching between a dozen projects a day, and each one has a pile of URLs, DB accounts, JVM flags and deploy paths scattered across docs, chat logs and bookmarks. Every note app I tried wanted an Electron runtime and a few hundred MB of RAM to show me five lines of text.

So I wrote one in C++ straight against Win32, with the UI drawn in Direct2D. No framework, no WebView, no runtime DLLs. The build flags are `-Os -s -static -fno-rtti -fno-exceptions -Wl,--gc-sections`, and the result is a single 482 KB exe.

What it does:

- left column = projects, right side = that project's notes, several pages each
- collapses into a 92x48 px pill that can be parked anywhere; click to expand
- autosave 120 ms after you stop typing (tmp file + atomic rename)
- Ctrl+F search across the current project or all of them, hits highlighted
- cheap syntax coloring: URLs blue, paths purple, `-D`/`--` flags orange, `user/pass` green
- per-page revision history (one entry per minute, content-hashed)
- F10 full-screen capture that hides the panel first, so it never shoots itself
- per-project credential ledger with a sold/unsold status timeline and merge-on-import
- anti-burn-in for the collapsed pill: micro-drift of 2-4 px every ~45 s and idle fade

Measured: 482 KB on disk, ~72 MB working set expanded, ~47 MB collapsed, under 0.2 s to show the window.

Things I deliberately did not do: cloud sync, accounts, encryption. It's a personal ledger stored as plain JSON next to the exe — move the folder, and it moves with you.

Source (Apache-2.0): https://github.com/shuyouliu/aiinfo

I'd be curious about two things:

1. For tools like this, is "small enough to forget about" actually a selling point, or do people just want features?
2. If you wanted this on macOS/Linux, would you rather see three native implementations or one portable one? I lean native, but that's three codebases.

Happy to answer anything about the Direct2D side — text layout, IME handling and the custom scrollbar took most of the time.

---

## 发之前注意

- **时间**：太平洋时间工作日早上 6–9 点（北京时间 22:00–01:00 左右）最容易上首页。
- **只发一次**。发完 6 小时内盯着评论逐条回，前两小时的评论速度决定能不能进首页。
- 别在标题里加感叹号或营销词，HN 对此非常敏感。
- 如果第一次没起来，不要重发同一个链接；等下一个有实质更新的版本再发一次，标题换成新的卖点（比如 "…now with revision history"）。
- 评论区有人问 "why not Tauri / Flutter"，正面回答体积和启动差异，别吵架。