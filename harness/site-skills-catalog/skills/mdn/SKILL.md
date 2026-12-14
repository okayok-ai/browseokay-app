---
name: mdn
description: "MDN Web APIs, HTML, CSS, and JavaScript documentation lookup and compatibility reading."
domains: ["developer.mozilla.org"]
permissions: ["read"]
auth: "none"
antiBot: "none"
lastVerifiedAt: "2026-12-14"
whenToUse: "Use whenever the user opens, references, or asks to read, search, or operate MDN Web Docs (developer.mozilla.org)."
---

# MDN Web Docs (developer.mozilla.org)

- **行业 / 分类**: 云计算与技术文档 (Cloud & Tech Docs) (GLOBAL)
- **登录与风控**: `auth=none` · `antiBot=none` · 实测入口 `https://developer.mozilla.org/en-US/` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- 若遇到偶发登录弹窗或验证码校验，立即调用 `await task.handOff()` 交给用户完成，切勿绕过。

## 2. 推荐浏览与提取模式

### Fast Path 脚本（已实测通过）

```bash
browseokay nodejs --file "scripts/extract.mjs" --arg limit=10
```

- 验证选择器: `article a[href]`（实测首页提取 10 条记录）。
- 若页面动态改版或脚本返回 `gated: true`，自动退回 `browseokay read` / `page.snapshot()` + `task.handOff()`。

## 3. 实测页面锚点与快捷入口

- **URL 直达搜索**: `https://developer.mozilla.org/en-US/search?q={{query}}`
- **常用入口链接**:
  - [MDN](https://developer.mozilla.org/en-US/)
  - [HTML: Markup language](https://developer.mozilla.org/en-US/docs/Web/HTML)
  - [Elements](https://developer.mozilla.org/en-US/docs/Web/HTML/Reference/Elements)
  - [Global attributes](https://developer.mozilla.org/en-US/docs/Web/HTML/Reference/Global_attributes)
  - [Attributes](https://developer.mozilla.org/en-US/docs/Web/HTML/Reference/Attributes)
