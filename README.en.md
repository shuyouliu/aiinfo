# AsanInfo

[中文](README.md) | **English**

[![build](https://github.com/shuyouliu/aiinfo/actions/workflows/build.yml/badge.svg?branch=main)](https://github.com/shuyouliu/aiinfo/actions/workflows/build.yml)

![cover](screenshots/cover.png)

> A always-on-top floating note panel for your projects: URLs, credentials, deploy paths and JVM flags,
> all one glance away. **A single 555 KB executable, hand-drawn with Win32 + Direct2D** —
> no Electron, no .NET, no WebView, no runtime DLLs.

Left column lists your projects, right side is that project's notes. Look up a staging URL, copy a
`-Xmx` flag, find the DB account you wrote down last week — no browser tab, no doc to scroll through.
When you don't need it, it collapses into a tiny pill that barely occupies screen space; click to expand.

![demo](screenshots/demo.gif)

- **555 KB single exe**, native Win32/Direct2D, zero dependencies, just double-click
- Autosaves as you type; every page keeps a revision history you can restore from
- Always-on-top, click-through, light/dark theme, opacity, collapsed pill, run-at-login, tray icon
- Per-project account vault: import/export, sold-status history, quick-exec into external tools
- **Phone sync** (HarmonyOS app in `phone/`): scan the QR shown on the PC, merge item by item in both
  directions, nothing is overwritten — conflicts can be kept as `name (phone copy)`, and both sides
  snapshot their store before writing

## Why

I switch between a dozen projects a day, and each one carries a pile of URLs, accounts, JVM flags and
deploy paths scattered across docs, chat logs and bookmarks. Jotting something down used to mean waiting
for an Electron note app to boot, then hunting for its window among a few hundred MB of RSS.

So I wrote my own: C++ straight against Win32 and Direct2D. The result compiles to a 555 KB exe — drop it
anywhere, double-click, done. The only goal: **one glance gives you the line you need, without breaking
your flow**.

## Download

**Option 1**: grab `AsanInfo-v3.3.0-win64.zip` from [Releases](https://github.com/shuyouliu/aiinfo/releases), unzip, run `AsanInfo.exe`.

**Option 2**: download the single exe directly —

- GitHub: [AsanInfo.exe](https://github.com/shuyouliu/aiinfo/raw/main/win32/bin/AsanInfo.exe)
- Gitee: [AsanInfo.exe](https://gitee.com/shuyouliu/aiinfo/raw/master/win32/bin/AsanInfo.exe)

> Windows 10 / 11, 64-bit. Portable: data lives in a `data\` folder next to the exe, so moving the folder
> moves everything. SmartScreen may warn on first run because the exe is not code-signed — choose
> "More info → Run anyway", or build it yourself from source.

## Features

### Panel

- Multiple projects in the left column; `+` to add, right-click to rename / duplicate / delete
- Drag project rows to reorder; the order is persisted
- Each project holds several pages (tab bar under the project name)
- Drag the title bar to move; wheel over the title bar adjusts opacity; `☰` opens the window menu
- All four edges and corners resize the card; the sidebar width is draggable; geometry is saved to the ini
- `—` collapses the window into a tiny pill (92×48 px) that can be dragged anywhere and clicked to expand
- Anti-burn-in for the collapsed pill: **micro-drift** (moves 2–4 px every ~45 s, invisible to the eye, keeps
  the stored position untouched) and **idle fade** (dims to ~27% after 30 s idle, restores on hover)

### Editing

- Notepad-style direct editing; saves 120 ms after you stop typing (write `.tmp`, then atomic rename)
- Undo/redo (Ctrl+Z / Ctrl+Y), cross-line selection, word wrap, line numbers
- Always-visible thin scrollbar: drag the thumb, click the track to page, widens on hover
- Click the line-number gutter to copy the whole line; double-click `user/pass` to select the pair
- IME candidate window follows the caret

### Search

- Ctrl+F focuses the search box; Enter / Shift+Enter jumps between hits; Esc clears
- Hits highlighted, current hit in yellow, auto-scrolled into view
- Scope switch: current project / all projects (left column shows per-project hit counts)
- Ctrl+C / Ctrl+X / Ctrl+V work in the search box; right-click gives Paste / Copy / Cut / Clear.
  Multi-line clipboard content is flattened into one line (newlines and tabs become spaces)

### Revision history

- One entry per minute per page, content-hashed so nothing is recorded when nothing changed
- `☰ → Revision history…` opens a window: timestamps on the left, read-only text on the right, restore or copy
- Stored as `history\<projectId>_<pageId>.jsonl`

### Syntax coloring

| Kind | Example | Color |
|---|---|---|
| URL | `http://172.20.72.2:3000/doc.html` | blue |
| Path | `/usr/local/app`, `e:\222` | purple |
| Startup flags | lines starting with `-D` / `--` | orange |
| Credentials | `admin/p@ss123` | green |

### Screenshot

- F10 captures every monitor, saves to `data\shots\shot-YYYYMMDD-HHmmss.png` and puts it on the clipboard
- The panel hides itself before capture, so it never ends up in the shot
- Global hotkey; can be disabled in `☰` (`ShotKey=0`)

### Export

- Status bar: copy all / export current / export all
- UTF-8 with BOM `.txt`, opens cleanly in Excel and Notepad
- Editor context menu: copy selection / line / paragraph, open link, select line / paragraph / all

### Account vault (per project)

Accounts belong to a project, not to a separate window: the first tab is always "账号 N", and switching
projects switches the vault.

- One row per account: **account + note + sold badge (Y red / N gray)**; click to expand password and the
  full status history (newest first)
- Sold accounts automatically sink to the bottom and keep their relative order; drag rows to reorder
  (6 px threshold so a click still means expand/collapse)
- Changing sold status asks for a note (buyer, price, settlement) and records **time + note** in history
  only when the status actually changes
- Import is a **merge, not an overwrite**: comma / tab / semicolon, with or without header, `Y/N`, `已卖/未卖`,
  `是/否`, `1/0`, UTF-8 / UTF-16 / GBK. Existing accounts keep non-empty values; passwords and notes are
  only filled in when empty
- Export as tab-separated `.txt` with header `账号 / 密码 / 备注 / 状态 / 创建时间`, selected rows or all
- Quick-exec: send the selected account's credentials to an external command template
  (`{account}` `{password}` `{note}` `{id}` placeholders, stored as `ExecCmd` in the ini). Example:

  ```
  "D:\tools\my-login.exe" --user "{account}" --pass "{password}"
  ```

  Note: passwords are stored in plain text in `projects.json` and passed on the command line — this is a
  personal ledger, not an encrypted password manager.

## External tools (separate processes)

Two small companions are launched **as their own processes**. AsanInfo only calls `CreateProcess` and
loads none of their code, so its collapsed-to-a-pill footprint and startup time stay exactly the same
with or without them installed.

- **AsanCast (screen share, PC side)** — the phone side is the "阿三投屏" app on Huawei AppGallery;
  the PC shows a QR code, the phone scans it and connects
- **SSH terminal (asanshell)** — `--connect <host> <port> --user <name> --password <pw>` connects
  straight away instead of retyping credentials; with only user/password it opens the "new host"
  dialog prefilled
- Entry: `☰` menu → "工具（独立进程）"; the SSH item shows the currently selected account
- "Pin to this project" turns both into shortcut chips next to the page tabs
- Source lives in `tools\` in this repo; `build-all.ps1` builds all three into `out\`

## Footprint

| | measured |
|---|---|
| Executable size | 555 KB (568,832 bytes), no DLL dependencies |
| Startup | ~0.5 s first run, under 0.2 s afterwards |
| Memory | ~72 MB working set expanded (47 MB private), ~47 MB collapsed (30 MB private) |
| With tools running | panel memory unchanged; AsanCast and asanshell are separate processes (~60–70 MB each) |
| Dependencies | only what ships with Windows 10/11 — no VC++ runtime, no .NET, no WebView |

## Build

Only MinGW-w64 (g++ 16+, UCRT) is needed:

```powershell
winget install BrechtSanders.WinLibs.POSIX.UCRT
powershell -ExecutionPolicy Bypass -File .\win32\build.ps1
```

- Output: `win32\bin\AsanInfo.exe` (single file, no DLL imports beyond system ones)
- The repo's bundled `toolchain\mingw` is preferred, then a WinLibs install, then `g++` on PATH
- Key flags: `-Os -s -static -fno-rtti -fno-exceptions -Wl,--gc-sections`

## Data and configuration

| File | Location | Purpose |
|---|---|---|
| `projects.json` | data dir | projects, pages, per-project shortcuts and account vault |
| `history\*.jsonl` | data dir `history\` | revision history, one file per page |
| `datadir.txt` | next to the exe | one line: custom data directory |
| `asaninfo.ini` | next to the exe (falls back to `%APPDATA%\AsanInfo\`) | theme, opacity, geometry, topmost, collapsed state, anti-burn-in |

- Data defaults to `data\` next to the exe; `☰ → Data directory → Change…` moves projects and history together
- Running from a read-only location (e.g. `Program Files`) falls back to `%APPDATA%\AsanInfo\`

## FAQ

**Why not Electron or Tauri?**

There is nothing to render here but text, a few rectangles and a few lines. Electron ships a full
Chromium plus Node; Tauri is much lighter but still needs WebView2 on the target machine. I wanted
"copy the exe anywhere and double-click", so it is plain Win32 + Direct2D — both ship with Windows.
The flip side: if you need rich text, images or tables, this is the wrong approach, use a WebView.

**Is there a macOS or Linux build?**

No. The UI talks to Win32 messages, Direct2D and the IME directly; another platform means a rewrite.
If you need cross-platform from day one, pick Flutter or Tauri instead.

**Passwords are stored in plain text in `projects.json`. Is that safe?**

No — please don't store anything important. This is a personal ledger with no encryption: passwords sit
in cleartext in the data folder, and the "execute" feature passes them to a child process on the command
line, where other processes running as the same user can see them.

**Why no cloud sync?**

Deliberately none. Data is a `data\` folder; copying it is the migration. No accounts, no server,
no sync conflicts. If you want multi-machine sync, put the folder in your own cloud drive or a Git repo.

**"Unknown publisher" warning — is this malware?**

No. There is no code-signing certificate (they cost a few hundred dollars a year, which doesn't make
sense for a free tool). Choose "More info → Run anyway". All sources are in the repo and you can build
it yourself; GitHub Actions rebuilds it on Windows on every push.

## License

[Apache-2.0](LICENSE)