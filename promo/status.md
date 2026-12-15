# 发布记录

最后更新：2026-12-15

| 渠道 | 状态 | 链接 | 日期 | 备注 |
|---|---|---|---|---|
| 掘金 | 已发布 | https://juejin.cn/post/7719161776451469312 | 2026-12-15 | 06-juejin.md，分类「客户端」，标签 C++ / Windows，已配封面 |
| HelloGitHub | 已提交自荐 | https://github.com/521xueweihan/HelloGitHub/issues/4987 | 2026-12-15 | issue 模板提交，已自动 assign 给维护者，等月刊筛选 |
| 知乎 | 已发布 | https://zhuanlan.zhihu.com/p/2116231659972580491 | 2026-12-15 | 专栏文章，开场改口语版，话题 C++；markdown 转 HTML 粘贴，表格和代码块都保住 |
| 小众软件 | 未发 | — | — | 01-appinn.md，投稿需注册 |
| 吾爱破解 | 未发 | — | — | 02-52pojie.md，注册门槛高 |
| V2EX | 未发 | — | — | 03-v2ex.md，Cloudflare 人工验证会拦自动化，需在真实浏览器里发 |
| Hacker News | 未发 | — | — | 04-show-hn.md |
| 知乎 | 未发 | — | — | 07-zhihu.md |
| 酷安 / 少数派 | 未发 | — | — | 08-coolapk.md |
| Reddit / Product Hunt | 未发 | — | — | 09-reddit-ph.md |
| Scoop Extras | 暂缓 | — | — | **硬门槛：100 stars / 50 forks**（见其 package-request 模板）。fork 已建好，分支 `shuyouliu-patch-1` 里已提交 manifest，等 star 够了直接按 `<app-name>: Add version <version>` 标题提 PR，并在 PR 里评论 `/verify` |

## 掘金这篇是怎么发出去的（可复用）

1. 浏览器打开 https://juejin.cn/login，切「扫码登录」，用掘金 APP 扫一次
2. 打开 https://juejin.cn/editor/drafts/new
3. 标题：取 `input[placeholder*="标题"]`，用 `Object.getOwnPropertyDescriptor(HTMLInputElement.prototype,'value').set` 写值，再 `dispatchEvent(new Event('input',{bubbles:true}))`；直接 `type` 会漏字
4. 正文：掘金用 ByteMD + CodeMirror 5，普通 input 事件和 CDP 插入都不生效；可行做法是构造 `ClipboardEvent('paste')`（自带 `DataTransfer`）派发到 `.CodeMirror textarea`
5. 分类选「客户端」；标签在 `.byte-select__input` 里输入关键词，再点 `[class*=option]` 里匹配的项
6. 封面：页面上有两个隐藏 `input[type=file]`，第一个才是封面，直接喂 `screenshots/cover.png`
7. 点「确定并发布」，成功后会跳到 `/published`

## 试过但走不通的

- **CSDN**：`mp.csdn.net/mp_blog/creation/editor` 在这个内置浏览器里渲染失败，只剩 logo 和「反馈」按钮，编辑器不加载
- **掘金沸点**：`/pin/editor` 是空路由（只在 App 里可用），`/pins` 页的「发沸点」点开也没有编辑器
- **V2EX**：Cloudflare 人机验证把自动化拦在门外，页面停在「正在进行安全验证」
- **掘金/知乎/CSDN 的第三方登录**：掘金已经关掉 GitHub OAuth，只剩手机验证码、密码、APP 扫码

## 待观察

- 24~48 小时看阅读量、收藏、评论；有人质疑数据就让他跑 `build.ps1`
- 文章页：https://juejin.cn/post/7719161776451469312