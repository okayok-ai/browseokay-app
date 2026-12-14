---
name: duckduckgo
description: "Privacy-focused web search engine with clean SERP navigation and query links."
domains: ["duckduckgo.com","html.duckduckgo.com"]
permissions: ["read"]
auth: "none"
antiBot: "none"
lastVerifiedAt: "2026-12-14"
whenToUse: "Use whenever the user opens, references, or asks to read, search, or operate DuckDuckGo (duckduckgo.com)."
---

# DuckDuckGo (duckduckgo.com)

- **行业 / 分类**: 搜索与百科知识 (Search & Knowledge) (GLOBAL)
- **登录与风控**: `auth=none` · `antiBot=none` · 实测入口 `https://duckduckgo.com/` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- 若遇到偶发登录弹窗或验证码校验，立即调用 `await task.handOff()` 交给用户完成，切勿绕过。

## 2. 推荐浏览与提取模式

### Fast Path 脚本（已实测通过）

```bash
browseokay nodejs --file "scripts/extract.mjs" --arg limit=10
```

- 验证选择器: `main ul li a[href]`（实测首页提取 8 条记录）。
- 若页面动态改版或脚本返回 `gated: true`，自动退回 `browseokay read` / `page.snapshot()` + `task.handOff()`。

## 3. 实测页面锚点与快捷入口

- **URL 直达搜索**: `https://duckduckgo.com/?q={{query}}`
- **常用入口链接**:
  - [Duck.ai](https://duck.ai/?origin=funnel_home_website)
  - [主页](https://start.duckduckgo.com/)
  - [配色](https://duckduckgo.com/settings#appearance)
  - [设置](https://duckduckgo.com/settings)
  - [iOS 浏览器](https://apps.apple.com/app/duckduckgo-privacy-browser/id663592361?ct=home_website&pt=866401)
