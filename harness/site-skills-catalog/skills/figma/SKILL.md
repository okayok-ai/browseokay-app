---
name: figma
description: "Figma Community templates, plugins, and workspace files with login handoff."
domains: ["figma.com","www.figma.com"]
permissions: ["read","write"]
auth: "optional"
antiBot: "none"
lastVerifiedAt: "2026-12-14"
whenToUse: "Use whenever the user opens, references, or asks to read, search, or operate Figma (figma.com)."
---

# Figma (figma.com)

- **行业 / 分类**: 设计与金融加密 (Design & Finance) (GLOBAL)
- **登录与风控**: `auth=optional` · `antiBot=none` · 实测入口 `https://www.figma.com/community` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- **写操作与风控边界**: 涉及发布、评论、收藏、下单、发消息等写操作，必须确认用户明确授权；若出现登录墙、滑块或人机校验，立即调用 `await task.handOff()` 交给用户处理。

## 2. 推荐浏览与提取模式

### Fast Path 脚本（已实测通过）

```bash
browseokay nodejs --file "scripts/extract.mjs" --arg limit=10
```

- 验证选择器: `article a[href]`（实测首页提取 12 条记录）。
- 若页面动态改版或脚本返回 `gated: true`，自动退回 `browseokay read` / `page.snapshot()` + `task.handOff()`。

## 3. 实测页面锚点与快捷入口

- **URL 直达搜索**: `https://www.figma.com/community/search?query={{query}}`
- **页面搜索框**: `input[type="text"]`（占位符: `Search for resources like “portfolio”`）
- **常用入口链接**:
  - [Riffs](https://www.figma.com/community/feed)
  - [AI workflowsNew](https://www.figma.com/community/ai-workflows)
  - [Marketing](https://www.figma.com/community/marketing-ai-workflows)
  - [Ideation](https://www.figma.com/community/ideation-ai-workflows)
  - [Character & narrative](https://www.figma.com/community/character-ai-workflows)
