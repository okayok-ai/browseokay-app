---
name: stackoverflow
description: "Programming Q&A threads, top questions, accepted answers, and tag search."
domains: ["stackoverflow.com"]
permissions: ["read"]
auth: "none"
antiBot: "none"
lastVerifiedAt: "2026-12-14"
whenToUse: "Use whenever the user opens, references, or asks to read, search, or operate Stack Overflow (stackoverflow.com)."
---

# Stack Overflow (stackoverflow.com)

- **行业 / 分类**: 开发者与开源托管 (Developer & Open Source) (GLOBAL)
- **登录与风控**: `auth=none` · `antiBot=none` · 实测入口 `https://stackoverflow.com/questions` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- 若遇到偶发登录弹窗或验证码校验，立即调用 `await task.handOff()` 交给用户完成，切勿绕过。

## 2. 推荐浏览与提取模式

### Fast Path 脚本（已实测通过）

```bash
browseokay nodejs --file "scripts/extract.mjs" --arg limit=10
```

- 验证选择器: `h3 a[href]`（实测首页提取 12 条记录）。
- 若页面动态改版或脚本返回 `gated: true`，自动退回 `browseokay read` / `page.snapshot()` + `task.handOff()`。

## 3. 实测页面锚点与快捷入口

- **URL 直达搜索**: `https://stackoverflow.com/search?q={{query}}`
- **页面搜索框**: `input[name="q"]`（占位符: `Search…`）
- **常用入口链接**:
  - [Skip to main content](https://stackoverflow.com/questions#content)
  - [About](https://stackoverflow.co/)
  - [Stack Internal](https://stackoverflow.co/internal/?utm_medium=referral&utm_source=stackoverflow-community&utm_content=top-nav)
  - [About the company](https://stackoverflow.co/?utm_medium=referral&utm_source=stackoverflow-community&utm_campaign=top-nav&utm_content=about-the-company)
  - [Visit the blog](https://stackoverflow.blog/?utm_medium=referral&utm_source=stackoverflow-community&utm_campaign=top-nav&utm_content=blog)
