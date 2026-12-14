---
name: notion
description: "Notion workspace pages, public Notion sites reading, and authenticated page editing."
domains: ["notion.so","www.notion.so","notion.com","www.notion.com","notion.site"]
permissions: ["read","write"]
auth: "required"
antiBot: "none"
lastVerifiedAt: "2026-12-14"
whenToUse: "Use whenever the user opens, references, or asks to read, search, or operate Notion (notion.so)."
---

# Notion (notion.so)

- **行业 / 分类**: 文档、办公与协作 (Docs & Collaboration) (GLOBAL)
- **登录与风控**: `auth=required` · `antiBot=none` · 实测入口 `https://www.notion.com/` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- **写操作与风控边界**: 涉及发布、评论、收藏、下单、发消息等写操作，必须确认用户明确授权；若出现登录墙、滑块或人机校验，立即调用 `await task.handOff()` 交给用户处理。

## 2. 推荐浏览与提取模式

### 交互与快照模式

> 若 `<browser_context>` 显示当前标签页已在本网站（`id=<spaceId>`）且用户未指定，请先用 `ask_user_question` 确认在当前页（`claimTaskSpace(<spaceId>)`）还是新开空间（`taskSpace(...)`）。

```bash
browseokay nodejs <<'EOF'
// 若在当前页继续操作，改用: const task = await claimTaskSpace(<spaceId>); const page = task.userPage();
const task = await taskSpace("notion-browse");
const page = task.page("p1");
await page.goto("https://www.notion.com/");
console.log(await page.snapshot());
EOF
```

## 3. 实测页面锚点与快捷入口

- **页面搜索框**: `#_r_f_`（占位符: `Type to search`）
- **常用入口链接**:
  - [Product](https://www.notion.com/product/all-features)
  - [How to](https://www.notion.com/a-new-shape-for-work)
  - [Enterprise](https://www.notion.com/enterprise)
  - [Small businesses](https://www.notion.com/teams)
  - [Startups](https://www.notion.com/startups)
