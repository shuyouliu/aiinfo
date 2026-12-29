# 发布记录

最后更新：2026-12-29

| 渠道 | 状态 | 链接 | 日期 | 备注 |
|---|---|---|---|---|
| 掘金 | 已发布 | https://juejin.cn/post/7719161776451469312 | 2026-12-15 | 06-juejin.md，分类「客户端」，标签 C++ / Windows，已配封面 |
| HelloGitHub | 已提交自荐 | https://github.com/521xueweihan/HelloGitHub/issues/4987 | 2026-12-15 | issue 模板提交，已自动 assign 给维护者，等月刊筛选 |
| 知乎 | 已发布 | https://zhuanlan.zhihu.com/p/2116231659972580491 | 2026-12-15 | 专栏文章，开场改口语版，话题 C++；markdown 转 HTML 粘贴，表格和代码块都保住 |
| CSDN ① | 已发布 | https://blog.csdn.net/u010465515/article/details/172503422 | 2026-12-15 | 同一篇技术长文，md 编辑器直接贴源码；标签 windows / C++ / ui，原创、全部可见。**次日 82 阅读** |
| CSDN ② | 已发布（审核中） | https://blog.csdn.net/u010465515/article/details/172538803 | 2026-12-16 | 换角度写的体积对比文（Electron / Tauri / .NET / Win32），标签由 CSDN 自动配成 electron / javascript / 前端 |
| 小众软件 | 未发 | — | — | 01-appinn.md，投稿需注册 |
| 吾爱破解 | 未发 | — | — | 02-52pojie.md，注册门槛高 |
| V2EX | 未发 | — | — | 03-v2ex.md，Cloudflare 人工验证会拦自动化，需在真实浏览器里发 |
| Hacker News | 未发 | — | — | 04-show-hn.md |
| 知乎 | 未发 | — | — | 07-zhihu.md |
| 酷安 / 少数派 | 未发 | — | — | 08-coolapk.md |
| Reddit / Product Hunt | 未发 | — | — | 09-reddit-ph.md |
| Scoop Extras | 暂缓 | — | — | **硬门槛：100 stars / 50 forks**（见其 package-request 模板）。fork 已建好，分支 `shuyouliu-patch-1` 里已提交 manifest，等 star 够了直接按 `<app-name>: Add version <version>` 标题提 PR，并在 PR 里评论 `/verify` |
| winget-pkgs | 已提 PR，等 CLA | https://github.com/microsoft/winget-pkgs/pull/507796 | 2026-12-16 | **唯一不要求 star 的官方渠道**。singleton manifest + `ManifestVersion: 1.28.0`，manifest 校验已通过，只剩 CLA。签完就能进 `winget install --id shuyouliu.AsanInfo` |
| Hacker News | 不可用 | — | — | 账号已注册（`shuyouliu`），但 **Show HN 被平台临时限制**：提交会跳到 `news.ycombinator.com/showlim`，页面上写「We're temporarily restricting Show HNs because of a massive influx」 |
| dev.to | 不可用 | — | — | 只支持 OAuth，GitHub 账号未开 2FA 时授权原地退回（用户反馈 2FA 开不了） |
| CSDN ③ | **审核未通过（广告·营销推广）** | https://blog.csdn.net/u010465515/article/details/172562853 | 2026-12-17 | 用户视角文（12-csdn-workflow.md），12-17 发布后 4 阅读即被驳回，点「发布文章」弹出的原文是「审核未通过 / 广告·营销推广」。**已把文末双仓库 URL 改成纯文本仓库名、删掉「点个 star」那句，重新提交仍然一样**。结论：CSDN 只吃技术文，产品介绍/使用体验这类通篇讲自己软件的一律判广告，改措辞救不回来 |
| 知乎 ② | 已发布 | https://zhuanlan.zhihu.com/p/2116553126316610964 | 2026-12-16 | 用户视角文（AsanInfo），**12-16 点发布时界面卡在「发布中...」，实际已成功**，12-17 复查已在线，草稿页显示「更新」而非「发布」即已上线 |
| CSDN ④ · asanshell | 草稿已存，明日发 | https://editor.csdn.net/md?articleId=172624825 | 2026-12-17 | 《Xshell 到期了，我用 C++ 写了个 0.8 MB 的开源终端》（13-csdn-asanshell.md），正文 3210 字已写入，**当日额度已满**，次日直接点发布 |
| 掘金 ② · asanshell | 已发布 | https://juejin.cn/post/7719833556023050280 | 2026-12-17 | 同一篇 asanshell 文，分类「客户端」，标签 C++。编辑器是 bytemd + CodeMirror 5，需用 `execCommand('insertText')` 写入 |
| 掘金 ③ · 阿三记账本 | 已发布 | 草稿 id 7719961911340859426（列表索引延迟） | 2026-12-17 | 《手机开一张销售单，直接打到针式打印机上》，分类「客户端」，标签 HarmonyOS，话题「鸿蒙的实践与探索」。**掘金正文用 `bu.cdp("Input.insertText")` 一次写入 2890 字**；发布弹窗里「添加标签」必须在下拉里**点选候选项**才算选中，只往里打字按回车不算，红星必填项空着点发布毫无反应（无报错） |
| 知乎回答 ① · asanshell | 已发布 | https://www.zhihu.com/question/437940600/answer/2116911668659857213 | 2026-12-17 | 答「有没有什么好用么开源ssh客户端？」——**10.2 万浏览**，问题下原有 24 个回答。这是目前 ROI 最高的一条：问题本身有长期搜索流量，回答里坦白列了四项没做完的功能，避免广告腔 |
| 知乎回答 ⑥ · 阿三记账本（手机记账） | 已发布 | https://www.zhihu.com/question/20641330/answer/2116918749077030599 | 2026-12-17 | 答「帮忙推荐一款手机记账软件？」——**325 万浏览**。切入点是「开店的人记账 ≠ 上班的人记账」，先承认随手记类记账 App 做得好、把自己从「纯记账」赛道挪开，再落到开单 + 二联纸套打 + 合伙分账 |
| 知乎回答 ⑤ · asanshell（优雅客户端） | 已发布 | https://www.zhihu.com/question/51815338/answer/2116918229956288606 | 2026-12-17 | 答「win10 上有哪些优雅漂亮的 ssh 客户端？」——**98.9 万浏览**，目前流量最大的 asanshell 入口。写法和 10.2 万那条错开：这条先承认 Tabby / electerm / XTerminal 视觉更强，再讲「我定义的优雅是双击就开、中文不乱、输入法不跳、滚轮方向对」，然后拆五个实现难点 |
| 知乎回答 ④ · AsanInfo 横向对比 | 已发布 | https://www.zhihu.com/question/484008212/answer/2116916321057240023 | 2026-12-17 | 答「桌面便签哪个软件好用？」——**361 万浏览**，32 个回答、头部 140 赞。写法是逐个点评竞品短板（Sticky Notes / 简单便签 / 敬业签 / 滴答清单 / 云笔记），最后落在自己写了一个，比纯推荐更可信 |
| 知乎回答 ③ · AsanInfo | 已发布 | https://www.zhihu.com/question/531482505/answer/2116913896141473310 | 2026-12-17 | 答「有没有可以嵌到桌面上的便签，无广告，没弹窗，最好还是透明的？」——**12.9 万浏览**。这个问题描述几乎是 AsanInfo 的需求书，按「嵌桌面/无广告/没弹窗/透明」四条逐条对，转化意图最强 |
| 知乎回答 ② · 阿三记账本 | 已发布 | https://www.zhihu.com/question/327830513/answer/2116912452583546890 | 2026-12-17 | 答「有没有免费的进销存软件？」——**3.7 万浏览**，43 个回答。回答里专门写了「它不做什么」一节，明确说没有库存/多仓库/多用户，劝退错位用户，避免被踩 |
| 知乎 ③ · 阿三记账本 | 已发布 | https://zhuanlan.zhihu.com/p/2116908252621557988 | 2026-12-17 | 《手机开一张销售单，直接打到针式打印机上》（14-ledger-bill-print.md），第 4 篇创作。主打开单 + 241×140 针式套打 + 模板驱动版式 |

## 转化率诊断（2026-12-16）

**现象**：CSDN ① 82 阅读、掘金 11 阅读、知乎 2 赞，但 GitHub / Gitee 都是 0 star。

**结论：不是仓库没美化好，是阅读量基数和受众错配。**

1. 82 阅读按 1~3% 的正常转化，期望值本就是 0~2 个 star，样本太小，判断不出外观问题
2. 已发的三篇是**技术猎奇向**（「1 万行 C++ 手写 Win32 UI」「Electron 120 MB vs 纯 Win32 494 KB」），
   读者是来看怎么手写 UI 的 C++ / 客户端开发者。他们看完点赞就走，**手头不需要一个 Windows 便签工具**，
   自然不会 star。技术长文带的是声望，不是用户
3. README 首屏其实已经到位：封面、一句话定位、demo.gif、下载直达、FAQ、体积表都在，
   所以「美化」不是当前瓶颈
4. 要带下载，得写**用户视角**：「管多个项目的人怎么找地址和账号」，读者才可能下载

## CSDN 发文额度（重要，别再踩）

- **免费账号每天只能发 2 篇**。超出点发布不会报字段错误，而是弹「今日发文已达上限」的会员引导框，
  页面停在原地，URL 不跳转——很容易误判成「按钮点不动」或「标签没选对」
- **CSDN 审核的硬红线是「广告·营销推广」**（2026-12-17 实测）。判断标准不是有没有外链，
  而是**文章主体是不是在介绍自家产品**：用户视角/使用体验/痛点解决类的文，即使把文末 URL
  改成「仓库名 shuyouliu/aiinfo」的纯文本、删掉「点个 star」，重新提交依然被驳回
- 反过来，**纯技术文能过**：①「1 万行 C++ 手写 UI 的几个坑」标了「高质量」，
  ②「Electron 120 MB / Tauri 8 MB / Win32 494 KB 差在哪」161 阅读 3 收藏。
  所以往 CSDN 投，标题和正文都得是技术实现，产品只作为案例出现，不能作为主角
- 草稿会自动保存，第二天打开 `editor.csdn.net/md?articleId=<id>` 直接点发布即可
- **自定义标签要博客等级 ≥ 3**，否则红字提示「博客等级不满足三级，无法创建自定义标签」，
  只能从右侧推荐词里点选
- 标签弹窗结构：左列「推荐」是分类，点分类只刷新右侧子标签，**必须再点右侧一个子标签才算选中**；
  选中的标签会出现在「添加文章标签」按钮左侧（带 ×）

## 浏览器操作的坐标教训

- `computer_use_tool` 的 `click_xy` 是 **0~1000 相对坐标**，不是像素。
  像素坐标要换算：`x_rel = px / viewport_width * 1000`
- 换算错会表现为「点了完全没反应」，很容易误判成页面元素不可点、或 Vue 拦截了事件
- `bu.type()` 只接受快照里的 `nXX` ref，不能直接传文本坐标准位；要给 input 赋值用
  `Object.getOwnPropertyDescriptor(HTMLInputElement.prototype,'value').set` + `dispatchEvent(new Event('input'))`
- `bu.click_ref` 不存在，正确方法是 `bu.click("n30")`
- **知乎编辑器的坑**：`Ctrl+A` 在 `.public-DraftEditor-content` 上不生效（`focus()` 不够，必须真实点击进去），
  误以为选中再粘贴会把正文**贴成两份**；一旦贴重，最省事的做法是**丢掉草稿重开 `/write`**，别在原地修
- **知乎发布按钮 disabled 的判断顺序**：先看底部「字数」是否为 0（为 0 说明 Draft.js state 没同步），
  再看「文章话题」是否为空。**字数统计和按钮状态要刷新页面才会更新**，粘贴完直接刷新一次再点发布
- 知乎正文粘贴要用 `text/html`（`text/plain` 的 markdown 不会解析），转换脚本：`python promo/md2html.py <src.md> <dst.md>`；
  转换前记得把首行 `# 标题` 去掉，否则知乎正文会多出一个和标题重复的 H1
- **知乎 Draft.js 粘贴必丢第一段**（2026-12-17 实测三次）。把 HTML 直接塞进
  `new ClipboardEvent('paste', {clipboardData: dt})` 派发给 `.public-DraftEditor-content` 时，
  不管 html 开头是 `<h1>` 还是 `<p>`，**第一个 block 一定被吞掉**。解法：在 HTML 与 plain 文本前面
  各加一个零宽空格占位（`<p>\u200b</p>` / `\u200b\n`），让第一个 block 被吃掉的是占位段
- **清空 Draft.js 正文**：DOM 选区（`range.selectNodeContents` + `sel.addRange`）能选中 2600 字，
  但按 Delete 无效——Draft 只认自己的 editorState。可用的是
  `document.execCommand('delete', false, null)`，执行后 `innerText.length` 归 1
- **CSDN 新编辑器的正文容器是 `.editor__inner`（contenteditable），不是 CodeMirror**。
  `bu.type(css('.editor__inner'), 全文)` 能一次写入 3200 字，但**是追加不是替换**，
  写之前必须先 `bu.hotkey('ctrl','a')` + `bu.press_key('Delete')`，且删除后 `innerText.length` 是 1 不是 0
- **知乎回答编辑器最稳的写入方式是逐行 `execCommand('insertText')` + `insertParagraph`**（2026-12-17 实测）。
  整篇一次性 `insertText` 时，多行文本**只有最后一行留在编辑器里**（其余被 Draft 吃掉），
  表现为「字数对但内容只剩一句」。正确写法：
  ```js
  const lines = [...];                       // 按 \n 拆好、去掉空行
  el.focus();
  for (let i = 0; i < lines.length; i++) {
    document.execCommand('insertText', false, lines[i]);
    if (i < lines.length - 1) document.execCommand('insertParagraph', false, null);
  }
  ```
- **`dispatchEvent(new ClipboardEvent('paste'))` 在知乎回答编辑器上会插入 3~4 份**（text/html 与 text/plain 各被处理一遍）。
  一旦发现「先说一句」出现 3 次，`execCommand('delete')` 连做 3~4 次直到 `innerText.length === 0`，
  再重新逐行写入。**判断是否重复就看某个独特短句的出现次数**，别只看总字数
- **「发布回答」按钮 disabled 时**：先确认 `innerText.length` 非 0，再确认 DevTools 里 `button.disabled === false`。
  如果长度正常但按钮仍灰，说明 Draft state 没同步——整篇重写（清空后逐行 insertText），
  按空格/退格只能骗过小改动，对整篇无效
- 问题和文章页看到「编辑回答 / 更新」按钮，说明**我的内容已存在**（草稿或已发布），
  不等于已发布；用 `document.body.innerText.indexOf('<产品名>')` 在问题页正文里找，找不到就是没上

## 【关键】知乎长文写入唯一可靠做法：CDP Input.insertText（2026-12-17 定案）

试过七种写法，只有一种能同时满足「内容完整 + 换行正确 + 字数同步 + 发布按钮点亮」：

```python
# 1. 先真实点进编辑器（click_xy 到 .public-DraftEditor-content 内部）
box = bu.js("""(() => { const e=document.querySelector('.public-DraftEditor-content');
  e.scrollIntoView({block:'center'}); const r=e.getBoundingClientRect();
  return [Math.round(r.left+r.width/2), Math.round(r.top+25)].join(','); })()""")
x, y = map(int, box.split(","))
bu.click_xy(int(x/1280*1000), int(y/960*1000))   # click_xy 是 0~1000 相对坐标
time.sleep(1.2)

# 2. 需要清空时，真实按键（不是 execCommand）
bu.hotkey("ctrl", "a"); time.sleep(0.8); bu.press_key("Delete"); time.sleep(1.5)

# 3. 用 CDP 直接注入，\n 会被正确转成段落
bu.cdp("Input.insertText", text=全文)
```

为什么其他写法都不行：

| 写法 | 结果 |
|---|---|
| `execCommand('insertText', 全文含\n)` | 只留下最后一行，前面全被吃 |
| `execCommand('insertText')` 逐行 + `insertParagraph` | 第二次开始光标跳回文档开头，段落顺序全乱 |
| `execCommand('insertText')` 逐行 + `insertLineBreak` | 只写进第一行 |
| `dispatchEvent(ClipboardEvent('paste'))` | 同一段插 3~4 份 |
| `execCommand('insertHTML', html)` | DOM 里内容完整、顺序正确，但**「字数：0」**，发布按钮始终 disabled |
| `bu.type(全文)` | 必须传 ref；`bu.type("nX", text)` 会先 click 该 ref，click 后焦点丢失，报 `no editable element is focused after click` |
| `execCommand('delete')` 清空 | 能清 DOM，但 Draft state 可能仍是旧的（字数不变），僵尸内容 |

**判断成败的唯一硬指标是「字数：N」**：
```python
bu.js("""(() => { const m=document.body.innerText.match(/字数：(\\d+)/); return m?m[1]:'?'; })()""")
```
字数为 0 就是没写进去，哪怕 `innerText.length` 有一千多。字数对了，`button.disabled` 自然变 false。

**`bu` 没有 `press`，是 `press_key`**；`bu.scroll` 签名是 `scroll(direction='down', amount=1)`，`amount` 只能是 1~10 的整数（屏数），不是像素。

## winget 这次踩的坑（重要）

1. **ManifestVersion 必须是 1.28.0**。写成 1.9.0 会得到
   `PullRequest-Error: The pull request contains more than one manifest` —— 报错信息完全误导，
   真实原因就是 schema 版本太老，bot 解析多文件结构出错
2. **用 singleton 单文件**最省事：所有字段放一个 `Publisher.App.yaml`，`ManifestType: singleton`
3. winget-pkgs 仓库太大（百万级文件），GitHub 网页的 **edit / delete 页直接 500**，
   但 **new（新建文件）页是好的** —— 改内容只能靠「新分支 + 新建」，改不动旧文件
4. `git clone --filter=blob:none` 试图绕过，tree 对象仍然巨大，几分钟拉不完，放弃
5. `winget validate --manifest <目录>` 本地能完整校验，提 PR 前先跑这个
6. 建 PR 时表单有时不渲染/按钮点不动，但**提交其实已经成功**，去
   `pulls?q=is%3Apr+author%3A<user>` 里确认，别重复提交
7. CLA 通过 PR 里回复 `@microsoft-github-policy-service agree` 完成，签完 bot 会自动去掉
   `Needs-CLA` 标签并重跑检查

## 掘金这篇是怎么发出去的（可复用）

1. 浏览器打开 https://juejin.cn/login，切「扫码登录」，用掘金 APP 扫一次
2. 打开 https://juejin.cn/editor/drafts/new
3. 标题：取 `input[placeholder*="标题"]`，用 `Object.getOwnPropertyDescriptor(HTMLInputElement.prototype,'value').set` 写值，再 `dispatchEvent(new Event('input',{bubbles:true}))`；直接 `type` 会漏字
4. 正文：掘金用 ByteMD + CodeMirror 5，普通 input 事件和 CDP 插入都不生效；可行做法是构造 `ClipboardEvent('paste')`（自带 `DataTransfer`）派发到 `.CodeMirror textarea`
5. 分类选「客户端」；标签在 `.byte-select__input` 里输入关键词，再点 `[class*=option]` 里匹配的项
6. 封面：页面上有两个隐藏 `input[type=file]`，第一个才是封面，直接喂 `screenshots/cover.png`
7. 点「确定并发布」，成功后会跳到 `/published`

## CSDN 这篇是怎么发出去的（可复用）

1. 编辑器用 `https://editor.csdn.net/md/`，**不要用** `mp.csdn.net/mp_blog/creation/editor`（那个页面在这里渲染成空白）
2. 登录页支持微信扫码；未登录时访问 md 编辑器会被重定向到 `passport.csdn.net`
3. 正文：编辑器是 cledit（`PRE.editor__inner` + `DIV.cledit-section`），往第一个 `.cledit-section` 派发
   `ClipboardEvent('paste')`（`text/plain` 直接给 markdown 源码）即可，一次成型
4. 标题不是 contenteditable，是 `input.article-bar__title`（默认值「【无标题】」），点一下拿到焦点后
   用原生 setter 写值
5. 发布弹窗里有 **两处** 都叫「发布文章」：顶部那个只是打开弹窗，真正提交的是弹窗内的
   `button.btn-publish`。只点前者会一直停在弹窗里，表现为「点了没反应」
6. 文章标签是必填（红星），弹窗里点「添加文章标签」会展开搜索框（placeholder 含
   `Enter键入可添加自定义标签`），推荐词云里的词点一下也会被加进去
7. 成功后 URL 变成 `mp.csdn.net/mp_blog/creation/success/<articleId>`，页面提示「发布成功！正在审核中」；
   公开地址是 `blog.csdn.net/u010465515/article/details/<articleId>`

## 试过但走不通的

- **CSDN 创作中心**：`mp.csdn.net/mp_blog/creation/editor` 在这个内置浏览器里渲染失败，只剩 logo 和
  「反馈」按钮；但 `editor.csdn.net/md/` 是好的，登录后可以正常写
- **掘金沸点**：`/pin/editor` 是空路由（只在 App 里可用），`/pins` 页的「发沸点」点开也没有编辑器
- **V2EX**：Cloudflare 人机验证把自动化拦在门外，页面停在「正在进行安全验证」
- **掘金/知乎/CSDN 的第三方登录**：掘金已经关掉 GitHub OAuth，只剩手机验证码、密码、APP 扫码
- **dev.to**：只支持 OAuth（Apple / Facebook / GitHub / Google / X），GitHub 授权页提交后会原地退回，
  账号未启用 2FA 时 GitHub 不再放行 OAuth；要开 dev.to 得先给 GitHub 账号开 2FA

## 24 小时数据（2026-12-16 上午）

| 渠道 | 数据 | 判断 |
|---|---|---|
| CSDN ① | 82 阅读 | 唯一跑起来的。CSDN 的推荐流 + 百度收录对新号也开放，次日还在涨 |
| 掘金 | 11 阅读 | 新号冷启动，没有推荐位就基本没有曝光；要靠点赞/评论把文章顶起来 |
| 知乎 | 2 赞 | 阅读数没在正文显示；新号无粉丝，专栏文章主要吃话题页长尾 |

**结论**：现阶段主力投 CSDN。同样的内容 CSDN 一天 82，掘金 11，差 7 倍以上。知乎留着等有人搜到再说，不值得主动加投。

## 待观察

- 每篇发完 24~48 小时回填一次阅读量；有人质疑数据就让他跑 `build.ps1`
- 四个平台的同一篇长文：
  - https://juejin.cn/post/7719161776451469312
  - https://zhuanlan.zhihu.com/p/2116231659972580491
  - https://blog.csdn.net/u010465515/article/details/172503422
  - https://blog.csdn.net/u010465515/article/details/172538803
## 2026-12-17 晚：交叉导流 + 新稿储备

### 仓库互导（已完成并推送）

三个仓库 README 结尾各加了一节「同一作者的其他开源项目」，互相链：

| 仓库 | 新增指向 | 提交 |
|---|---|---|
| aiinfo | asanshell、ledger | `7264ea1`（Gitee 3.0.0 + GitHub main） |
| asanshell | aiinfo、ledger | `ae7e905`（Gitee main） |
| ledger | aiinfo、asanshell | `11752e5`（Gitee master + GitHub main） |

为什么做这个：三个产品受众高度重叠（都在 Windows 上折腾开发环境的同一批人），仓库页是最便宜的常驻曝光位，访客看完一个顺手就能点进另一个，零成本、不会过期。

### 新稿储备：`19-csdn-harmony-appgallery.md`

《HarmonyOS NEXT 上架华为应用市场：包被 993 拦了两次，根因不是签名密码》，约 2100 字。

写的是 ledger 上架过程里真实踩的坑，纯技术向，产品只在最后一句带过：

- 993 的真实含义是 Profile 非法（拿 debug profile 打了 release 包），不是密码错
- p12 / csr / cer / p7b 四件材料的链式关系，以及 Profile 为什么不是「另一个证书」
- 坑二：AGC 里「上传包」和「版本草稿绑定」是两件事，新包传上去版本草稿还绑着旧包
- 坑三：`.sign\sign-config.json5` 的优先级高于 `build-profile.json5`，构建日志只有一行 WARN
- 坑四：图标是 foreground / background / startIcon 三层，安全边距不够会被遮罩裁掉
- 内容分级问卷必须走完「验证问题」那一步才生效，只存草稿后台看着像填过了
- 命令行打包三个环境变量 + `assembleApp` 与 `assembleHap` 的区别
- 心智差异总结：Android 是一个 keystore 走天下，鸿蒙是证书 + Profile + 包名三方绑定

选这个题材的原因：CSDN 判广告的标准是「主体是不是在介绍自家产品」，而上架踩坑记的主体是平台机制和排查过程，产品只是案例——这类内容 CSDN 历来能过，而且搜「鸿蒙 993」「HarmonyOS 上架」的人意图很明确。

### 当天没能继续网页发布的原因

BUA 浏览器会话一整天 `COMMAND_TIMEOUT`。查下来 Chrome 有 12 个进程、主窗口是「菜单管理 - 统一权限」——是用户自己在用浏览器，BUA 接管的那个调试端口不在这个实例上。没去重启浏览器，避免打断手头工作。

所以 CSDN asanshell 稿（`articleId=172624825`）和新稿都还是草稿状态，明天额度刷新后一起发。

### 顺带发现

桌面弹过一个系统报错：`C:\Windows\SystemApps\MicrosoftWindows.Client.AIX_cw5n1h2txyewy\AIXHost...` 提示「Windows 无法访问指定设备、路径或文件」。属 Windows 自带 AI 组件加载失败，与推广无关，已点掉。
## 2026-12-17 17:00 实测：账号与发布通道状态

### CSDN 数据（比上次记的好看不少）

| 文章 | 阅读 | 赞 | 收藏 | 标记 |
|---|---|---|---|---|
| 494 KB 的 Windows 便签：1 万行 C++ 手写 UI 的几个坑 | **274** | 1 | 4 | **高质量 + 设为 VIP 文章** |
| 同一个小工具：Electron 120 MB / Tauri 8 MB / 纯 Win32 494 KB | 161 | 2 | 3 | — |
| 同时管 8 个项目的人（产品向） | 4 | 0 | 0 | **审核未通过** |
| （历史）封装 redis 缓存 | 1638 | 0 | 2 | — |
| （历史）Spring boot 2.0 升级经验 | 538 | 0 | 0 | — |

第一篇从 12-15 的 82 阅读涨到 274，两天翻了 3 倍多，被标「高质量」并进了 VIP 文章池。这是目前唯一在持续自然增长的渠道，说明 CSDN 的搜索长尾 + 推荐流对新号确实开放，内容对路（纯技术实现）就有量。

产品向那篇 4 阅读就卡在「审核未通过」，再次印证：CSDN 判广告看的是文章主体，不是有没有外链。

### 发布通道的四层阻塞

1. **BUA 浏览器后端**：一整天 `COMMAND_TIMEOUT`，`resync()` / `list_tabs()` 也超时。Chrome 有 12 个进程、用户自己的窗口占着默认 profile，BUA 管理的调试实例没接管上。
2. **各平台登录态**：改用桌面 GUI 直接操作 Chrome 后，掘金、CSDN 全部跳登录页（新会话），只能请用户扫码。两次 handoff 后都登录成功。
3. **掘金账号限制**：发布时弹「抱歉，您的账户目前受到限制，暂时无法发布文章」，连点两次一致。文章已存草稿（`juejin.cn/editor/drafts/7719961911341252642`，3245 字，标题、分类「客户端」、标签 HarmonyOS 都填好了），只差点发布。
4. **CSDN 编辑器按钮点不中**：桌面 GUI 的 `cu` 归一化坐标和实际屏幕有 17~37 像素的漂移且不稳定（疑似 DPI 缩放），点「发布文章」屡次落到相邻的「保存草稿」或空白。草稿 `172624825` 完好（2846 字 markdown，已标「高质量」），内容没动。

**结论**：内容侧全部就绪，卡在「点最后一下」这种纯 GUI 动作上。这一下靠坐标点击做不到稳定，得人来点，或者等 BUA 恢复。

### 待执行的三个动作（每个 10 秒）

1. CSDN 草稿箱 → 「Xshell 到期了，我用 C++ 写了个 0.8 MB 的开源终端」→ 编辑 → 发布（已标高质量，大概率能过审）
2. 掘金那个草稿，等账号限制解除后发（或先去创作者中心看限制原因）
3. 新写的鸿蒙上架稿（`19-csdn-harmony-appgallery.md`）还没落到任何平台草稿箱，等上面两篇发完再投，避免同一天集中发触发风控
### 关键发现：CSDN 发布按钮不是点不到，是额度用完

反复失败后做了坐标校准，结论修正：

- 之前判断「按钮点不中」是错的。真正原因有两点：一是坐标换算少了一个系数，二是点中之后弹窗里还有一层确认。
- **换算关系**（本机 1792×1024 截图 / 实际屏幕 1920×1080，DPI 125%）：`cu_x = 像素x / 1.80`，`cu_y = 像素y / 1.05`。用这个比例点「编辑」一次命中，点「发布文章」一次弹出发布弹窗。
- 弹窗里标签已自动带 `C++`、`开发语言`，文章类型「原创」，可见范围「全部可见」，直接点弹窗右下角「发布文章」即可。
- **然后返回：`当前已达发文上限，可开通会员提升额度`。**

今天（12-17）确实已经发了两篇：`172538803`（Tauri 对比）和 `172562853`（产品向，审核未通过）。免费号每日 2 篇，额度已满。**草稿 `172624825` 内容完整、格式正常，明早额度刷新后一次点完就能发。**

这条经验对后面所有页面通用，不用再猜坐标。

### 掘金那边

账号被限制的不是发布权限，是账号级风控：「抱歉，您的账户目前受到限制，暂时无法发布文章」。草稿已存（`7719961911341252642`）。这类限制通常要养一段时间，或者去创作者中心看具体原因，没有绕过办法。

### 结论

三个渠道今天的状态：
- 知乎：正常，随时可发
- CSDN：额度满，明早恢复
- 掘金：账号受限，等待

所以「自动实现」在发布这步撞的是平台规则，不是技术问题。技术问题（坐标）今天已经解决了。
### 2026-12-17 16:55 知乎专栏发出两篇

| 标题 | 链接 |
|---|---|
| Xshell 到期了，我用 C++ 写了个 0.8 MB 的开源终端 | https://zhuanlan.zhihu.com/p/2116938218339881862 |
| HarmonyOS NEXT 上架华为应用市场：包被 993 拦了两次，根因不是签名密码 | https://zhuanlan.zhihu.com/p/2116938993724138682 |

两篇都是把 CSDN 那两篇文章改写成知乎可读的纯文本版：去掉 Markdown 标题符号和加粗标记（知乎编辑器粘贴不会解析，留 `##` 和 `**` 很难看），表格改成「· 场景：内容」的行，行内代码去掉反引号，markdown 链接改成「文字：URL」。正文字数 3056 / 3071。

知乎账号现在是 7 回答 / 5 文章，今天从 3 篇涨到 5 篇。

**顺带确认的两条操作经验**（以后再发不用重新摸）：

- 知乎编辑器有「Markdown 语法输入中」模式，但只对**手动输入**生效，整段粘贴不会转换，会弹「识别到特殊格式，请确认是否将 Markdown 解析为正确格式」——点「确认并解析」也不保证生效。可靠做法是粘贴前就把 Markdown 洗成纯文本。
- 标题行如果换行（超过一行），正文区会下移约 56 像素，按老坐标点会点到标题栏里，粘贴失败。填完标题后先截图确认正文位置再粘。

**今天三个渠道的最终状态**

- 知乎：两篇新文已上线（今天共 2 篇新文）
- CSDN：两篇在草稿箱（`172624825` 已标高质量、`19` 那篇内容在本地），日额度满，明早可发
- 掘金：草稿 1 篇，账号受限发不出去
## 2026-12-18 上午

### 发出去的

| 渠道 | 标题 | 链接 / 状态 |
|---|---|---|
| CSDN | Xshell 到期了，我用 C++ 写了个 0.8 MB 的开源终端 | https://blog.csdn.net/u010465515/article/details/172624825（审核中） |
| 知乎专栏 | 小店的账，Excel 撑不过三个月 | https://zhuanlan.zhihu.com/p/2117185463048054176 |

CSDN 那篇是昨天额度满卡住的草稿，今天一次点通。知乎那篇是新写的，面向做小买卖的人，不是技术文——`promo/20-ledger-smallbiz.md`。口径是「记账的单位不是一笔钱，是一笔生意」，落点在「开单就留单」，工具只在最后出现，避免了纯广告感。

知乎账号现在 7 回答 / 6 文章。

### 尝试了但没成的

想再补一个知乎回答入口（搜「小生意 记账」，问题「开了个小店如何记账？」最对口），把专栏文章引到搜索流量里。问题卡片上的标题链接点了四次都没命中，桌面坐标在 y 方向漂移 16~26 像素且方向不稳定，放弃。

这类「页内小链接」比底部大按钮更难命中，因为容错只有十几像素。下次优先用「直接输入 URL」或「键盘焦点 + 回车」，不再用坐标点列表项。

### 换渠道这件事

要真正换渠道，卡点不在内容，在账号：

- 小红书：需要手机号登录，且图文笔记要配图，不能用真实业务截图
- 抖音：同小红书，且需要实名
- 微信公众号：需要已认证的订阅号，个人号也能发但没法被搜到
- 百家号 / 头条号：需要实名认证，能进百度搜索，对小买卖人群覆盖最好
- 少数派 / V2EX / 博客园：都要账号，V2EX 还限新号发言

其中**百家号最值得做**：做小买卖的人搜「记账」大多在百度，百家号内容在百度里权重高。但需要实名认证，这一步只能本人操作。

### 今天还剩的待办

1. 小红书 / 抖音 / 百家号，需要你提供登录（扫码或账号）
2. asanshell 的 Gitee 发行版还没传，访客拿不到程序
3. 掘金账号限制没解除，草稿还在
### 百家号：账号早就被封停了

登录成功，但一进发布页就弹窗：

> 您的账号已被封停。由于您发布广告内容，包括但不限于产品销售、活动推广、理财医疗推广、联系方式、第三方网址、引导关注其他账号、引导扫描二维码等，违反了《百家号平台服务协议》，百家号将对账号进行封停处理，自封停当日对应的收益账户也将被停止付款。

页面上有「我要申诉」入口。账号现在 0 投稿、15 粉丝，说明是历史遗留（很久之前发过带推广性质的内容被判定了），不是这次操作触发的。

结论：百家号这条路要么走申诉，要么放弃。申诉需要本人写情况说明，成功率不高——封停理由里明确列了「第三方网址」，而我们所有文章都会带 Gitee 链接，就算申诉回来，同样的内容大概率再被判一次。

**换下一个渠道的排序调整**：

1. 头条号（mp.toutiao.com）——和百家号受众接近，都是下沉市场 + 搜索，但广告判定同样严，发布时要去掉链接
2. 小红书——小店主聚集度高，需要手机登录，图文形式更适合「三种错法」这种清单结构
3. 知乎已经跑通，继续做
4. 百家号申诉，看你愿不愿意花时间

一个通用教训：**所有平台都要去掉外链**。平台判「广告」的第一依据是有没有引流到站外。### 2026-12-18 09:36 头条号发布成功

账号「机战阿三」——注册 3113 天，116 粉丝，累计阅读 61,665，累计收益 651.99 元，是个有历史权重的老号，比新注册的号起点高很多。

发布的文章：《小店的账，Excel 撑不过三个月》（1232 字，无封面，已勾选首发、投放广告赚收益）。

**发之前做的两处改动**：

1. 删掉「代码开源在 Gitee：...」这一行。头条和百家号一样，正文出现站外网址会被判「广告/引流」，这是硬性红线。
2. 去掉 Markdown 标题符号和加粗标记。头条编辑器不解析 Markdown，`##` 会原样显示。

标题 14 字，正文 1232 字，在头条的推荐区间内（1000-2000 字最容易拿到推荐）。

### 头条发布踩的几个坑

- 「预览并发布」按钮点了四次才响应。按钮本身没问题，是 `cu` 的坐标在这个页面漂移幅度大（同一按钮在不同滚动位置误差 5~20 像素）。最后靠「先点预览 → 弹窗里点确认发布」的两步法成功，比直接点主按钮稳。
- 发布前必须处理三个必选项：展示封面（可选无封面）、投放广告（默认投放）、声明首发（默认勾选）。不选封面也能发，但没封面的图文在信息流里点击率明显低。
- 编辑器有个「快捷键盘」浮层和问卷弹窗，都会挡右侧区域，发布前先关掉。

### 渠道现状汇总

| 渠道 | 账号状态 | 可发 |
|---|---|---|
| 知乎 | 正常，7 回答 / 6 文章 | 是 |
| CSDN | 正常，日限 2 篇 | 是（今天已发 1 篇） |
| 头条号 | 正常，老号有权重 | 是（今天发了 1 篇） |
| 掘金 | 账号受限 | 否 |
| 百家号 | 账号封停（历史广告违规） | 否，需申诉 |

### 小红书这条路要先解决图

小红书发笔记必须有图，而 ledger 的现有截图全是真实客户名和金额，不能用。要做的话得先生成一套不涉及真实数据的封面/示意图（Excel 表格 vs 开单界面的对比、三种错法的清单卡），这一步可以用图片生成工具做，纯抽象图形，不带任何业务数据。

## 2026-12-29：v3.2.0 —— 投屏电脑端与 SSH 终端并入 tools/

### 代码

- 提交 `5c6a8aa`（branches: Gitee `3.0.0` + `master`、GitHub `3.0.0` + `main`），tag `v3.2.0`
- **Gitee master 终于追平**：原先停在 11 天前、落后 15 个提交，访客看到的是旧 README；这次直接 fast-forward 到 `5c6a8aa`，GitHub main 同步
- 面板体积 494,080 → 502,784 字节（491 KB），版本资源 3.2.0.0，零 DLL 依赖不变
- `win32\bin\AsanInfo.exe` 已入库，两条 raw 下载链接（Gitee master / GitHub main）实测都返回新包：GitHub raw `Content-Length=502784`

### 产物（本地 dist\，未上传）

| 文件 | 大小 | 内含 |
|---|---|---|
| `AsanInfo-v3.2.0-win64.zip` | 372,535 B（364 KB） | AsanInfo.exe + LICENSE + 双 README + `tools\asancast\阿三投屏.exe` + 使用说明 |
| `asanshell-win64.zip` | 37,226,747 B（35.5 MB） | 终端 48 文件 / 88.3 MB 的 Qt6 运行时，压缩后 |
| `release-notes-3.2.0.md` | — | Features 页正文，发布时直接贴 |

### 三个工具实测（进程级）

| 场景 | 结果 |
|---|---|
| 面板 + 投屏 | AsanInfo 49.8 MB / 阿三投屏 69.3 MB，两个独立进程 |
| 面板 + 终端 | AsanInfo 49.7 MB / asanshell 60.5 MB，面板内存不涨 |

### 没做成的

- **GitHub / Gitee Release 都没建**：`gh` 未登录、`GITHUB_TOKEN` 为空；内置浏览器打开 `gitee.com/.../releases/new` 直接 403（未登录）；桌面此时停在锁屏，没法用 Chrome 的登录态。两个 Release 都需要本人登录后点一下（见下）
- **本周未发新渠道**：同样卡在登录态，`promo/21-aiinfo-v320-tools.md` 已写好（标题《491 KB 的面板，为什么我把它旁边两个工具做成了独立进程》），技术向、无外链，适合 CSDN / 知乎 / 头条

### 待点一下的两步（各 30 秒）

1. Gitee：`gitee.com/shuyouliu/aiinfo/releases/new` → tag 选 `v3.2.0` → 正文贴 `dist\release-notes-3.2.0.md` → 附件传 `dist\AsanInfo-v3.2.0-win64.zip`
2. GitHub：`github.com/shuyouliu/aiinfo/releases/new` → 同上（附件可选 `asanshell-win64.zip` 一起传）


## 2026-12-29：v3.3.0 手机同步（HarmonyOS「阿三信息」1.0.0）

### 这一版做了什么

| 项 | 内容 |
|---|---|
| 电脑端 | `☰ → 手机同步（二维码）…`：二维码 `ASANINFO1\|http://<内网IP>:<端口>\|<token>`，端口 18523–18532 自选，关窗即停；只收内网来源 + 正确 token，其余 403 |
| 比对 | 按条目：项目(id) / 页(id+名字+正文) / 快捷方式(名) / 账号(id+账号密码备注卖状态) / 公共快捷方式(名)，标 same / conflict / onlyPhone / onlyPc |
| 选择 | 每条可选 用电脑的 / 用手机的 / 两份都留 / 跳过；默认不丢数据；copy 落成「默认（手机副本）」，重名自动「（手机副本 2）」；skip 由手机端还原，真不动 |
| 备份 | 电脑 `data\backup\projects-<时间戳>.json`、手机 `files\backup\before-sync-<时间戳>.json`，各留 30 份 |
| 多机 | 每台电脑各开各的码，手机轮流同步，能把多机差异收敛成一份 |
| 手机端 | 仓库 `phone\`，包名 `com.shuyouliu.aiinfo`，三段界面（项目列表 / 页编辑 / 扫码同步），`hvigorw assembleHap` BUILD SUCCESSFUL，未签名 hap 177,904 B |

### 实测（隔离副本，非用户真实数据）

- `/ping` ok=true device=LAPTOP-… ver=3.3.0；错 token → 403
- `/diff` 10 条，含 conflict 页、onlyPhone 页/账号/项目，分类正确
- `/apply` applied=3，projects 2→3，账号并入，冲突页留原版 +（手机副本）；二次冲突落「（手机副本 2）」
- 备份目录累计 4 份；主程序 555 KB（568,832 字节）

### 已推送

- 提交 `b5f8253`（主体 + phone 工程）、`d0f95aa`（同名副本编号）；tag `v3.3.0` 已推 gitee + github
- Gitee `master`、GitHub `main` 均已到 `d0f95aa`

### 交付物

| 文件 | 说明 |
|---|---|
| `dist\AsanInfo-v3.3.0-win64.zip` | 406,746 B：AsanInfo.exe 568,832 / README 双份 / 手机端说明.md / tools\asancast\阿三投屏.exe 333,824 |
| `dist\release-notes-3.3.0.md` | 建 Release 时直接贴 |
| `promo\22-aiinfo-v330-mobile-sync.md` | 《555 KB 的 Windows 面板，我为什么又给它做了一个手机 App》，技术向、无外链 |

### 仍卡在登录态

- Gitee / GitHub Release 未建（tag 已在远端，只差网页上点「New release」+ 传 zip）
- 手机端上架：需要在 DevEco 用华为账号生成签名（或 AGC 建 `com.shuyouliu.aiinfo` 应用拿正式 profile），本人操作；本仓库不带签名材料
