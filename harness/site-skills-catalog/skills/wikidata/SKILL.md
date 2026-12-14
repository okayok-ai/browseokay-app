---
name: wikidata
description: "Free structured knowledge base for entity properties, identifiers, and linked data."
domains: ["wikidata.org","www.wikidata.org"]
permissions: ["read"]
auth: "none"
antiBot: "none"
lastVerifiedAt: "2026-12-14"
whenToUse: "Use whenever the user opens, references, or asks to read, search, or operate Wikidata (wikidata.org)."
---

# Wikidata (wikidata.org)

- **行业 / 分类**: 搜索与百科知识 (Search & Knowledge) (GLOBAL)
- **登录与风控**: `auth=none` · `antiBot=none` · 实测入口 `https://www.wikidata.org/wiki/Wikidata:Main_Page` (`none`)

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

- **URL 直达搜索**: `https://www.wikidata.org/w/index.php?search={{query}}`
- **页面搜索框**: `#searchInput`（占位符: `Search Wikidata`）
- **常用入口链接**:
  - [Main page](https://www.wikidata.org/wiki/Wikidata:Main_Page)
  - [Community portal](https://www.wikidata.org/wiki/Special:MyLanguage/Project:Community_portal)
  - [Project chat](https://www.wikidata.org/wiki/Wikidata:Project_chat)
  - [Create a new Item](https://www.wikidata.org/wiki/Special:NewItem)
  - [Recent changes](https://www.wikidata.org/wiki/Special:RecentChanges)
