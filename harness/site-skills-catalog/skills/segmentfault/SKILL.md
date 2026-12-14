---
name: segmentfault
description: "思否技术问答与专栏社区，支持问题列表浏览、检索与技术讨论读取。"
domains: ["segmentfault.com"]
permissions: ["read"]
auth: "none"
antiBot: "none"
lastVerifiedAt: "2026-12-14"
whenToUse: "当用户打开、引用或请求搜索、读取、总结或操作 SegmentFault 思否（segmentfault.com）时使用。"
---

# SegmentFault 思否 (segmentfault.com)

- **行业 / 分类**: 开发者与开源托管 (Developer & Open Source) (CN)
- **登录与风控**: `auth=none` · `antiBot=none` · 实测入口 `https://segmentfault.com/questions` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- 若遇到偶发登录弹窗或验证码校验，立即调用 `await task.handOff()` 交给用户完成，切勿绕过。

## 2. 推荐浏览与提取模式

### Fast Path 脚本（已实测通过）

```bash
browseokay nodejs --file "scripts/extract.mjs" --arg limit=10
```

- 验证选择器: `h3 a[href]`（实测首页提取 12 条记录）。
- 若页面动态改版或脚本返回 `gated: true`，自动退回 `browseokay read` / `page.snapshot()` + `task.handOff()`。

## 3. 实测页面锚点与快捷入口

- **URL 直达搜索**: `https://segmentfault.com/search?q={{query}}`
- **页面搜索框**: `input[name="q"]`（占位符: `搜索关键字`）
- **常用入口链接**:
  - [注册登录](https://segmentfault.com/user/login)
  - [产品](https://segmentfault.com/questions#)
  - [社群](https://segmentfault.com/questions#)
  - [使用“Bing”搜本站](https://www.bing.com/search?q=site:segmentfault.com%20)
  - [使用“Google”搜本站](https://cse.google.com/cse?cx=007438528117617975633:unedhtbhte0&q=)
