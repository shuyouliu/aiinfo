# 发布记录

最后更新：2026-12-16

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