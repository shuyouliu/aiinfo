# tools/ —— 挂在面板旁边的两个独立工具

这两个小工具**不是嵌进 AsanInfo 的**，而是各自独立的 exe。「独立」是有意为之：

- 主程序（491 KB）一个字节都不加载它们，`☰ → 工具（独立进程）` 只是 `CreateProcess`
- 所以面板折叠成小胶囊时的内存、启动时间，跟没装这两个工具完全一样
- 工具崩了 / 卡死 / 关掉，面板都不受影响
- 想换工具的实现，只要 exe 名对得上，面板不用重编

## 目录

```
tools/
  asanshell/        SSH 终端（C++/Qt6 + libssh），源自 asanshell 主项目
    src/  CMakeLists.txt  build.ps1
  asancast/         投屏电脑端（C++ Win32 + Direct2D，静态链接，326 KB）
    src/  res/  build.ps1
```

## 编译

```powershell
# 三个一起编，产物汇总到 out\
powershell -ExecutionPolicy Bypass -File ..\build-all.ps1

# 只编投屏（用仓库自带的 mingw，跟主体同一套）
cd asancast; powershell -ExecutionPolicy Bypass -File .\build.ps1

# 只编终端（需要 MSYS2 UCRT64 + qt6-base + qt6-tools + libssh）
cd asanshell; powershell -ExecutionPolicy Bypass -File .\build.ps1
```

`asanshell` 是 Qt6 程序，整个运行目录约 88 MB（Qt 的 DLL 和 ICU 是大头）。
所以它永远单独打包，不进主体那份压缩包。

## 主程序怎么调用

| 工具 | exe | 主程序传的参数 |
|---|---|---|
| 投屏 | `tools\asancast\阿三投屏.exe` | 无 |
| 终端 | `tools\asanshell\asanshell.exe` | `--connect <host> <port> --user <账号> --password <密码>` |

- 找不到 exe 时不会假装成功：面板会提示「没找到，放到 tools 目录就行」
- 路径可以在 `asaninfo.ini` 用 `ToolsDir` / `CastExe` / `ShellExe` 改
- 主机来源优先级：账号备注里认出来的（`10.0.0.5` / `10.0.0.5:22`）→ ini 的 `SshHost` → 让用户补
- 终端的命令行参数（只想单独测，不经过面板）：

  ```powershell
  .\asanshell.exe --connect 10.0.0.5 22 --user root --password "p@ss word"
  .\asanshell.exe --user root --password "p@ss word"      # 没有主机：弹新建主机对话框，账号密码已填好
  ```

## 同步关系

`tools/asanshell` 是从 asanshell 主项目搬过来的源码副本，改完记得同步回去；
`tools/asancast` 是投屏项目 `pc/` 的源码副本，同理。两份都只搬源码，`build/`、`dist/`、
`bin/` 都不入库。
