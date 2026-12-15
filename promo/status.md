# 发布记录

最后更新：2026-12-15

| 渠道 | 状态 | 链接 | 日期 | 备注 |
|---|---|---|---|---|
| 掘金 | 已发布 | https://juejin.cn/post/7719161776451469312 | 2026-12-15 | 06-juejin.md，分类「客户端」，标签 C++ / Windows，已配封面 |
| 小众软件 | 未发 | — | — | 01-appinn.md，投稿需注册 |
| 吾爱破解 | 未发 | — | — | 02-52pojie.md，注册门槛高 |
| V2EX | 未发 | — | — | 03-v2ex.md，Cloudflare 人工验证会拦自动化，需在真实浏览器里发 |
| Hacker News | 未发 | — | — | 04-show-hn.md |
| 知乎 | 未发 | — | — | 07-zhihu.md |
| 酷安 / 少数派 | 未发 | — | — | 08-coolapk.md |
| Reddit / Product Hunt | 未发 | — | — | 09-reddit-ph.md |
| Scoop Extras | 未提 PR | — | — | manifest 见 scoop/asaninfo.json；Extras 偏知名应用，star 量不足时容易被拒 |

## 掘金这篇是怎么发出去的（可复用）

1. 浏览器打开 https://juejin.cn/login，切「扫码登录」，用掘金 APP 扫一次
2. 打开 https://juejin.cn/editor/drafts/new
3. 标题：取 `input[placeholder*="标题"]`，用 `Object.getOwnPropertyDescriptor(HTMLInputElement.prototype,'value').set` 写值，再 `dispatchEvent(new Event('input',{bubbles:true}))`；直接 `type` 会漏字
4. 正文：掘金用 ByteMD + CodeMirror 5，普通 input 事件和 CDP 插入都不生效；可行做法是构造 `ClipboardEvent('paste')`（自带 `DataTransfer`）派发到 `.CodeMirror textarea`
5. 分类选「客户端」；标签在 `.byte-select__input` 里输入关键词，再点 `[class*=option]` 里匹配的项
6. 封面：页面上有两个隐藏 `input[type=file]`，第一个才是封面，直接喂 `screenshots/cover.png`
7. 点「确定并发布」，成功后会跳到 `/published`

## 待观察

- 24~48 小时看阅读量、收藏、评论；有人质疑数据就让他跑 `build.ps1`
- 文章页：https://juejin.cn/post/7719161776451469312