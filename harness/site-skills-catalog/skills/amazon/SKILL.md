---
name: amazon
description: "Amazon product search, pricing, and review inspection with bot-check handoff."
domains: ["amazon.com","www.amazon.com"]
permissions: ["read","write"]
auth: "optional"
antiBot: "strict"
lastVerifiedAt: "2026-12-14"
whenToUse: "Use whenever the user opens, references, or asks to read, search, or operate Amazon (amazon.com)."
---

# Amazon (amazon.com)

- **行业 / 分类**: 电商消费与本地生活 (E-commerce & Local Life) (GLOBAL)
- **登录与风控**: `auth=optional` · `antiBot=strict` · 实测入口 `https://www.amazon.com/` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- **写操作与风控边界**: 涉及发布、评论、收藏、下单、发消息等写操作，必须确认用户明确授权；若出现登录墙、滑块或人机校验，立即调用 `await task.handOff()` 交给用户处理。

## 2. 推荐浏览与提取模式

### Fast Path 脚本（已实测通过）

```bash
browseokay nodejs --file "scripts/extract.mjs" --arg limit=10
```

- 验证选择器: `[role="listitem"] a[href]`（实测首页提取 12 条记录）。
- 若页面动态改版或脚本返回 `gated: true`，自动退回 `browseokay read` / `page.snapshot()` + `task.handOff()`。

## 3. 实测页面锚点与快捷入口

- **URL 直达搜索**: `https://www.amazon.com/s?k={{query}}`
- **页面搜索框**: `#twotabsearchtextbox`（占位符: `Search Amazon`）
- **常用入口链接**:
  - [Main content](https://www.amazon.com/#skippedLink)
  - [.us](https://www.amazon.com/ref=nav_logo)
  - [EN](https://www.amazon.com/customer-preferences/edit?ie=UTF8&preferencesReturnUrl=%2F&ref_=topnav_lang)
  - [Hello, sign in Account & Lists](https://www.amazon.com/ap/signin?openid.return_to=https%3A%2F%2Fwww.amazon.com%2F%3Fref_%3Dnav_ya_signin&openid.identity=http%3A%2F%2Fspecs.openid.net%2Fauth%2F2.0%2Fidentifier_select&openid.assoc_handle=usflex&openid.mode=checkid_setup&openid.claimed_id=http%3A%2F%2Fspecs.openid.net%2Fauth%2F2.0%2Fidentifier_select&openid.ns=http%3A%2F%2Fspecs.openid.net%2Fauth%2F2.0)
  - [Returns & Orders](https://www.amazon.com/gp/css/order-history?ref_=nav_orders_first)
