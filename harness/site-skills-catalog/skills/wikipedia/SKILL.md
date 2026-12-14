---
name: wikipedia
description: "Wikipedia encyclopedia articles, featured content, and structured section reading."
domains: ["wikipedia.org","en.wikipedia.org","zh.wikipedia.org"]
permissions: ["read"]
auth: "none"
antiBot: "none"
lastVerifiedAt: "2026-12-14"
whenToUse: "Use whenever the user opens, references, or asks to read, search, or operate Wikipedia (wikipedia.org)."
---

# Wikipedia (wikipedia.org)

- **行业 / 分类**: 搜索与百科知识 (Search & Knowledge) (GLOBAL)
- **登录与风控**: `auth=none` · `antiBot=none` · 实测入口 `https://en.wikipedia.org/wiki/Main_Page` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- 若遇到偶发登录弹窗或验证码校验，立即调用 `await task.handOff()` 交给用户完成，切勿绕过。

## 2. 推荐浏览与提取模式

### Fast Path 脚本（已实测通过）

```bash
browseokay nodejs --file "scripts/extract.mjs" --arg limit=10
```

- 验证选择器: `main ul li a[href]`（实测首页提取 12 条记录）。
- 若页面动态改版或脚本返回 `gated: true`，自动退回 `browseokay read` / `page.snapshot()` + `task.handOff()`。

## 3. 实测页面锚点与快捷入口

- **URL 直达搜索**: `https://en.wikipedia.org/wiki/Special:Search?search={{query}}`
- **页面搜索框**: `#searchInput`（占位符: `Search Wikipedia`）
- **常用入口链接**:
  - [Main page](https://en.wikipedia.org/wiki/Main_Page)
  - [Contents](https://en.wikipedia.org/wiki/Wikipedia:Contents)
  - [Current events](https://en.wikipedia.org/wiki/Portal:Current_events)
  - [Random article](https://en.wikipedia.org/wiki/Special:Random)
  - [About Wikipedia](https://en.wikipedia.org/wiki/Wikipedia:About)
