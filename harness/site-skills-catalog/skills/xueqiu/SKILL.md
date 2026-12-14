---
name: xueqiu
description: "雪球股票行情讨论与财经热帖浏览（含安全风控检查交接）。"
domains: ["xueqiu.com"]
permissions: ["read"]
auth: "none"
antiBot: "none"
lastVerifiedAt: "2026-12-14"
whenToUse: "当用户打开、引用或请求搜索、读取、总结或操作 雪球（xueqiu.com）时使用。"
---

# 雪球 (xueqiu.com)

- **行业 / 分类**: 设计与金融加密 (Design & Finance) (CN)
- **登录与风控**: `auth=none` · `antiBot=none` · 实测入口 `https://www.xueqiu.com/` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- 若遇到偶发登录弹窗或验证码校验，立即调用 `await task.handOff()` 交给用户完成，切勿绕过。

## 2. 推荐浏览与提取模式

### Fast Path 脚本（已实测通过）

```bash
browseokay nodejs --file "scripts/extract.mjs" --arg limit=10
```

- 验证选择器: `article a[href]`（实测首页提取 11 条记录）。
- 若页面动态改版或脚本返回 `gated: true`，自动退回 `browseokay read` / `page.snapshot()` + `task.handOff()`。

## 3. 实测页面锚点与快捷入口

- **URL 直达搜索**: `https://xueqiu.com/k?q={{query}}`
- **页面搜索框**: `input[name="q"]`（占位符: `搜索`）
- **常用入口链接**:
  - [股票](https://xueqiu.com/k?q=#/stock)
  - [用户](https://xueqiu.com/k?q=#/people)
  - [组合](https://xueqiu.com/k?q=#/portfolio)
  - [查看「」全部搜索结果](https://xueqiu.com/k?q=)
  - [关于雪球](https://xueqiu.com/about)
