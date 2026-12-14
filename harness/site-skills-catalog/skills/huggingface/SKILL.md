---
name: huggingface
description: "Browse open-weight AI models, datasets, Spaces, and model cards on Hugging Face."
domains: ["huggingface.co"]
permissions: ["read","write"]
auth: "optional"
antiBot: "none"
lastVerifiedAt: "2026-12-14"
whenToUse: "Use whenever the user opens, references, or asks to read, search, or operate Hugging Face (huggingface.co)."
---

# Hugging Face (huggingface.co)

- **行业 / 分类**: AI 模型与智能体 (AI Platforms) (GLOBAL)
- **登录与风控**: `auth=optional` · `antiBot=none` · 实测入口 `https://huggingface.co/models` (`none`)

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

- **URL 直达搜索**: `https://huggingface.co/models?search={{query}}`
- **页面搜索框**: `input[type="search"]`（占位符: `Filter by name`）
- **常用入口链接**:
  - [Hugging Face](https://huggingface.co/)
  - [Models](https://huggingface.co/models)
  - [Datasets](https://huggingface.co/datasets)
  - [Spaces](https://huggingface.co/spaces)
  - [Buckets](https://huggingface.co/storage)
