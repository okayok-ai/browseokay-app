---
name: weibo
description: "微博热搜、实时动态检索与登录态内容读取。"
domains: ["weibo.com","s.weibo.com","m.weibo.cn"]
permissions: ["read","write"]
auth: "optional"
antiBot: "strict"
lastVerifiedAt: "2026-12-14"
whenToUse: "当用户打开、引用或请求搜索、读取、总结或操作 微博（weibo.com）时使用。"
---

# 微博 (weibo.com)

- **行业 / 分类**: 社交媒体与社区 (Social & Communities) (CN)
- **登录与风控**: `auth=optional` · `antiBot=strict` · 实测入口 `https://weibo.com/newlogin?tabtype=weibo&gid=102803&openLoginLayer=0&url=https://weibo.com/hot/search` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- **写操作与风控边界**: 涉及发布、评论、收藏、下单、发消息等写操作，必须确认用户明确授权；若出现登录墙、滑块或人机校验，立即调用 `await task.handOff()` 交给用户处理。

## 2. 推荐浏览与提取模式

### Fast Path 脚本（已实测通过）

```bash
browseokay nodejs --file "scripts/extract.mjs" --arg limit=10
```

- 验证选择器: `article a[href]`（实测首页提取 11 条记录）。
- 若页面动态改版或脚本返回 `gated: true`，自动退回 `browseokay read` / `page.snapshot()` + `task.handOff()`。

## 3. 实测页面锚点与快捷入口

- **URL 直达搜索**: `https://s.weibo.com/weibo?q={{query}}`
- **页面搜索框**: `input[type="text"]`（占位符: `搜索微博`）
- **常用入口链接**:
  - [看看新闻Knews](https://weibo.com/u/1845864154)
  - [5小时前](https://weibo.com/1845864154/RvO0oCkPl)
  - [#纽约华人对梁杰财遭袭感同身受#](https://s.weibo.com/weibo?q=%23%E7%BA%BD%E7%BA%A6%E5%8D%8E%E4%BA%BA%E5%AF%B9%E6%A2%81%E6%9D%B0%E8%B4%A2%E9%81%AD%E8%A2%AD%E6%84%9F%E5%90%8C%E8%BA%AB%E5%8F%97%23&from=1FFFF96039&weiboauthoruid=1845864154)
  - [#梁杰财声援者曾被非裔小孩霸凌#](https://s.weibo.com/weibo?q=%23%E6%A2%81%E6%9D%B0%E8%B4%A2%E5%A3%B0%E6%8F%B4%E8%80%85%E6%9B%BE%E8%A2%AB%E9%9D%9E%E8%A3%94%E5%B0%8F%E5%AD%A9%E9%9C%B8%E5%87%8C%23&from=1FFFF96039&weiboauthoruid=1845864154)
  - [芒果捞小萌主](https://weibo.com/u/5705021476)
