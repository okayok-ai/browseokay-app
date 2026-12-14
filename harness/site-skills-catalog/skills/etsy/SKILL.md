---
name: etsy
description: "Handmade, vintage, and craft product discovery on Etsy."
domains: ["etsy.com","www.etsy.com"]
permissions: ["read"]
auth: "none"
antiBot: "strict"
lastVerifiedAt: "2026-12-14"
whenToUse: "Use whenever the user opens, references, or asks to read, search, or operate Etsy (etsy.com)."
---

# Etsy (etsy.com)

- **行业 / 分类**: 电商消费与本地生活 (E-commerce & Local Life) (GLOBAL)
- **登录与风控**: `auth=none` · `antiBot=strict` · 实测入口 `https://www.etsy.com/` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- 若遇到偶发登录弹窗或验证码校验，立即调用 `await task.handOff()` 交给用户完成，切勿绕过。

## 2. 推荐浏览与提取模式

### Fast Path 脚本（已实测通过）

```bash
browseokay nodejs --file "scripts/extract.mjs" --arg limit=10
```

- 验证选择器: `main ul li a[href]`（实测首页提取 10 条记录）。
- 若页面动态改版或脚本返回 `gated: true`，自动退回 `browseokay read` / `page.snapshot()` + `task.handOff()`。

## 3. 实测页面锚点与快捷入口

- **URL 直达搜索**: `https://www.etsy.com/search?q={{query}}`
- **页面搜索框**: `#global-enhancements-search-query`（占位符: `Search for anything`）
- **常用入口链接**:
  - [Etsy](https://www.etsy.com/?ref=lgo)
  - [Accessories](https://www.etsy.com/c/accessories?ref=catnav-1)
  - [Art & Collectibles](https://www.etsy.com/c/art-and-collectibles?ref=catnav-66)
  - [Bags & Purses](https://www.etsy.com/c/bags-and-purses?ref=catnav-132)
  - [Bath & Beauty](https://www.etsy.com/c/bath-and-beauty?ref=catnav-199)
