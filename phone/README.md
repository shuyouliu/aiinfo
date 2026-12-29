# 阿三信息 · 手机端（HarmonyOS）

电脑端 AsanInfo 的随身版：同一套项目、页、快捷方式、账号，手机上看、改、查。
真正让它有用的是**扫电脑上的二维码，双向同步**——不是把电脑的资料导出来一份快照，
而是两边各自改动以后合到一起，谁的内容都不丢。

- 包名：`com.shuyouliu.aiinfo`
- 版本：1.0.2（versionCode 1000002）
- 设备：phone（HarmonyOS 5.0+）
- 权限：INTERNET、GET_NETWORK_INFO、CAMERA（只为扫那个配对码）
- 不联网到任何服务器，不注册账号，不埋点；同步只走同一局域网
- 首页给出电脑版下载链接（可长按或点「复制」拿走，不做跳转）：
  `https://gitee.com/shuyouliu/aiinfo/releases`

## 三段界面

| 界面 | 干什么 |
|---|---|
| 项目列表 | 项目卡片（几页、几个账号），右上「扫一扫同步」，下方「新建项目」；中间是电脑版下载入口 |
| 项目内页 | 页签横向滚动切换，正文直接编辑，改完点「保存」；「＋新页」新建一页 |
| 手机同步 | 扫码或粘贴配对码 → 连电脑 → 列差异 → 逐项选 → 开始同步 |

数据落在 App 沙箱的 `files/store.json`，字段与电脑端 `projects.json` **逐字段一致**
（`version / activeProjectId / activePageId / projects[pages,shortcuts,accounts] / common`），
所以两端互换不会掉字段、不会把不认识的键清掉。

## 同步是怎么回事

1. 电脑端 `☰ → 手机同步（二维码）…`，弹出二维码：`ASANINFO1|http://<局域网IP>:<端口>|<token>`
   端口在 18523–18532 里挑空的，关窗即停；只接受内网来源 + 正确 token，否则 403
2. 手机扫码 → `GET /ping` 确认对面是哪台电脑（会显示主机名）→ `POST /diff`
   （把手机整份 store 发过去，电脑按条目比对）→ 每条形如
   `same / conflict / onlyPhone / onlyPc`
3. 每条你选：**用电脑的 / 用手机的 / 两份都留 / 跳过**
   - 两份都留：电脑保留原版，另外追加 `名字（手机副本）`，两边内容都在
   - 跳过：这一项两端都不动，手机端在写盘前按本地版本还原回来
4. `POST /apply` 后，电脑把合并结果整份回给手机 → 手机先备份 → 写入 → 两端一致
5. 多台电脑各自开自己的二维码，手机可以轮流同步；另一个机器上「只在电脑上」的条目，
   勾「用电脑的」就并进手机

比对的粒度：项目按 id、页按 id（比名字+正文）、快捷方式按名字、账号按 id（比账号/密码/备注/卖状态）、
公共快捷方式按名字。默认建议是「冲突→两份都留、只在手机→用手机的、只在电脑→用电脑的」，
也就是默认不丢数据，你再逐条改。

## 备份

- 手机端：每次同步写盘前落一份 `files/backup/before-sync-<时间>.json`，留最近 30 份
- 电脑端：`data\backup\projects-<时间戳>.json`，同样留 30 份
- 回退办法：把备份文件复制成 `store.json` / `projects.json` 覆盖回去，重启 App / 面板即可

## 图标

自己画的，没走 AI 生图（图标要在 40 px 的桌面尺寸下还认得出来，生图容易糊字、错位）。

- 构成：深蓝竖向渐变底（`#10254D` → `#2F6FED`）＋两张白色圆角文档卡（卡内三道浅蓝细条）＋中间琥珀色双向箭头，表达「两份信息互相同步」
- 交付用分层资源（HarmonyOS 分层图标规范）：
  - `AppScope\resources\base\media\background.png` 1024×1024 RGB（背景层，不透明）
  - `AppScope\resources\base\media\foreground.png` 1024×1024 RGBA（前景层，透明，内容压在安全区内）
  - `app_icon.png` 1024（合成图，给商店页和宣传用）、`startIcon.png` 216（启动页 / 应用列表）
  - `entry\src\main\resources\base\media\` 下同名文件保持一致（entry 侧也引用）
- 生成脚本：`phone\icon\make_icon.py`（主方案）；`make_icon_alt.py` 是「阿」字标备选，未采用
- 产物与多尺寸对照：`phone\icon\build\`（`preview_sheet.png` 是 256/128/64/48 四种桌面尺寸的明暗底预览）
- 上架用图：`dist\icon\aiinfo-icon-1024.png`、`dist\icon\aiinfo-icon-216.png`

改图标只需改脚本里的 `CARD_W/H/R`、`LEFT_CX/RIGHT_CX/CY`、配色与箭头参数后重跑，再复制进上面两个 media 目录。

## 编译

需要 DevEco Studio（SDK 里带 hvigor 6.x、node）。先在 `phone\local.properties` 里写一行指向本机 SDK：

```
sdk.dir=D:/Program Files/Huawei/DevEco Studio/sdk
```

命令行：

```powershell
$env:DEVECO_SDK_HOME='D:\Program Files\Huawei\DevEco Studio\sdk'
$node='D:\Program Files\Huawei\DevEco Studio\tools\node\node.exe'
$hw='D:\Program Files\Huawei\DevEco Studio\tools\hvigor\bin\hvigorw.js'
& $node $hw assembleHap --mode module -p product=default -p buildMode=debug --no-daemon --accept-license
```

产物：`entry\build\default\outputs\default\entry-default-unsigned.hap`（约 174 KB）。

## 上架前要做的事（需要本人操作）

1. DevEco Studio → Project Structure → Signing Configs，勾「Automatically generate signature」，
   用华为账号登录生成调试签名（或在 AGC 里建应用的正式 profile + p12 + cer）
2. AGC 新建应用：包名 `com.shuyouliu.aiinfo`，名称「阿三信息」，分类选工具/效率
3. 填必填项：应用图标（用 `dist\icon\aiinfo-icon-216.png`，AGC 要 216×216）、简介、隐私政策（说明只申请网络与相机权限、不采集资料上传）、
   内容分级问卷、联系方式
4. 上传签名后的 `.hap`（或 `.app`），提审
5. 首次上架后，这个包名就固定了，以后只改 versionCode/versionName

> 本仓库里不带签名材料：签名证书必须跟 AGC 里那个应用绑定，别人签的装了也升不了级。

## 与电脑端的关系

电脑端仍是主：项目、账号台账、快捷方式以它为准；手机端适合随手记一条、临时改个字、
在外面查账号。两边冲突时由你逐条拍板，程序不会替你猜哪个「更新」。
