---
name: gitee
description: "Gitee 开源代码托管平台，支持开源推荐、仓库搜索与 Issue/PR 浏览。"
domains: ["gitee.com"]
permissions: ["read","write"]
auth: "optional"
antiBot: "none"
lastVerifiedAt: "2026-12-14"
whenToUse: "当用户打开、引用或请求搜索、读取、总结或操作 Gitee 码云（gitee.com）时使用。"
---

# Gitee 码云 (gitee.com)

- **行业 / 分类**: 开发者与开源托管 (Developer & Open Source) (CN)
- **登录与风控**: `auth=optional` · `antiBot=none` · 实测入口 `https://gitee.com/explore` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- **写操作与风控边界**: 涉及发布、评论、收藏、下单、发消息等写操作，必须确认用户明确授权；若出现登录墙、滑块或人机校验，立即调用 `await task.handOff()` 交给用户处理。

## 2. 推荐浏览与提取模式

### Fast Path 脚本（已实测通过）

```bash
browseokay nodejs --file "scripts/extract.mjs" --arg limit=10
```

- 验证选择器: `h3 a[href]`（实测首页提取 12 条记录）。
- 若页面动态改版或脚本返回 `gated: true`，自动退回 `browseokay read` / `page.snapshot()` + `task.handOff()`。

## 3. 实测页面锚点与快捷入口

- **URL 直达搜索**: `https://search.gitee.com/?q={{query}}`
- **页面搜索框**: `#navbar-search-input`（占位符: `搜开源`）
- **常用入口链接**:
  - [开源](https://gitee.com/explore)
  - [Gitee 企业版 在线企业级一站式研发效能平台](https://gitee.com/enterprises)
  - [Gitee 专业版 可定制的企业版私有化部署版本](https://gitee.com/professional)
  - [Gitee 旗舰版 千人以上大型 DevOps 解决方案](https://gitee.cn/ultimate)
  - [模力方舟（Gitee AI） 开发 AI 应用从此简单](https://moark.com/serverless-api/?utm_sources=site_nav)
