---
name: bbc
description: "BBC News world headlines, technology/business sections, and article reading."
domains: ["bbc.com","www.bbc.com","bbc.co.uk"]
permissions: ["read"]
auth: "none"
antiBot: "none"
lastVerifiedAt: "2026-12-14"
whenToUse: "Use whenever the user opens, references, or asks to read, search, or operate BBC News (bbc.com)."
---

# BBC News (bbc.com)

- **行业 / 分类**: 科技、财经与新闻阅读 (Tech & News Media) (GLOBAL)
- **登录与风控**: `auth=none` · `antiBot=none` · 实测入口 `https://www.bbc.co.uk/news` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- 若遇到偶发登录弹窗或验证码校验，立即调用 `await task.handOff()` 交给用户完成，切勿绕过。

## 2. 推荐浏览与提取模式

### Fast Path 脚本（已实测通过）

```bash
browseokay nodejs --file "scripts/extract.mjs" --arg limit=10
```

- 验证选择器: `main h3 a[href]`（实测首页提取 12 条记录）。
- 若页面动态改版或脚本返回 `gated: true`，自动退回 `browseokay read` / `page.snapshot()` + `task.handOff()`。

## 3. 实测页面锚点与快捷入口

- **URL 直达搜索**: `https://www.bbc.co.uk/search?q={{query}}`
- **常用入口链接**:
  - [BBC Homepage](https://www.bbc.co.uk/)
  - [Skip to content](https://www.bbc.co.uk/news#main-heading)
  - [Accessibility Help](https://www.bbc.co.uk/accessibility/)
  - [Your account](https://account.bbc.com/account?lang=en-GB&ptrt=https%3A%2F%2Fwww.bbc.co.uk%2Fnews)
  - [Home](https://www.bbc.co.uk/)
