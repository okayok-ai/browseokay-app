---
name: devto
description: "Developer blog articles, tags, top posts, and technical tutorials."
domains: ["dev.to"]
permissions: ["read","write"]
auth: "optional"
antiBot: "none"
lastVerifiedAt: "2026-12-14"
whenToUse: "Use whenever the user opens, references, or asks to read, search, or operate DEV Community (dev.to)."
---

# DEV Community (dev.to)

- **行业 / 分类**: 社交媒体与社区 (Social & Communities) (GLOBAL)
- **登录与风控**: `auth=optional` · `antiBot=none` · 实测入口 `https://dev.to/` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- **写操作与风控边界**: 涉及发布、评论、收藏、下单、发消息等写操作，必须确认用户明确授权；若出现登录墙、滑块或人机校验，立即调用 `await task.handOff()` 交给用户处理。

## 2. 推荐浏览与提取模式

### Fast Path 脚本（已实测通过）

```bash
browseokay nodejs --file "scripts/extract.mjs" --arg limit=10
```

- 验证选择器: `main h2 a[href]`（实测首页提取 12 条记录）。
- 若页面动态改版或脚本返回 `gated: true`，自动退回 `browseokay read` / `page.snapshot()` + `task.handOff()`。

## 3. 实测页面锚点与快捷入口

- **URL 直达搜索**: `https://dev.to/search?q={{query}}`
- **页面搜索框**: `#search-input`（占位符: `Search...`）
- **常用入口链接**:
  - [Skip to content](https://dev.to/#main-content)
  - [Powered by Algolia Search](https://www.algolia.com/developers/?utm_source=devto&utm_medium=referral)
  - [Log in](https://dev.to/enter?signup_subforem=1)
  - [Create account](https://dev.to/enter?signup_subforem=1&state=new-user)
  - [Home](https://dev.to/)
