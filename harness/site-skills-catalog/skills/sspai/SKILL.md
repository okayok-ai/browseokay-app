---
name: sspai
description: "少数派效率工具评测、数字生活指南与首页精选文章提取。"
domains: ["sspai.com"]
permissions: ["read"]
auth: "none"
antiBot: "none"
lastVerifiedAt: "2026-12-14"
whenToUse: "当用户打开、引用或请求搜索、读取、总结或操作 少数派 sspai（sspai.com）时使用。"
---

# 少数派 sspai (sspai.com)

- **行业 / 分类**: 科技、财经与新闻阅读 (Tech & News Media) (CN)
- **登录与风控**: `auth=none` · `antiBot=none` · 实测入口 `https://sspai.com/` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- 若遇到偶发登录弹窗或验证码校验，立即调用 `await task.handOff()` 交给用户完成，切勿绕过。

## 2. 推荐浏览与提取模式

### Fast Path 脚本（已实测通过）

```bash
browseokay nodejs --file "scripts/extract.mjs" --arg limit=10
```

- 验证选择器: `article a[href]`（实测首页提取 12 条记录）。
- 若页面动态改版或脚本返回 `gated: true`，自动退回 `browseokay read` / `page.snapshot()` + `task.handOff()`。

## 3. 实测页面锚点与快捷入口

- **URL 直达搜索**: `https://sspai.com/search/post/{{query}}`
- **常用入口链接**:
  - [共创](https://sspai.com/create)
  - [PRIME](https://sspai.com/prime)
  - [Matrix](https://sspai.com/matrix)
  - [栏目](https://sspai.com/series)
  - [了解更多](https://manual.sspai.com/guides/quickstart/)
