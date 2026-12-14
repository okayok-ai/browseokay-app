---
name: yc-jobs
description: "Y Combinator startup job board browsing and role filtering."
domains: ["workatastartup.com","www.workatastartup.com"]
permissions: ["read","write"]
auth: "optional"
antiBot: "none"
lastVerifiedAt: "2026-12-14"
whenToUse: "Use whenever the user opens, references, or asks to read, search, or operate YC Work at a Startup (workatastartup.com)."
---

# YC Work at a Startup (workatastartup.com)

- **行业 / 分类**: 职场招聘与企业查询 (Jobs & Corporate) (GLOBAL)
- **登录与风控**: `auth=optional` · `antiBot=none` · 实测入口 `https://www.workatastartup.com/` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- **写操作与风控边界**: 涉及发布、评论、收藏、下单、发消息等写操作，必须确认用户明确授权；若出现登录墙、滑块或人机校验，立即调用 `await task.handOff()` 交给用户处理。

## 2. 推荐浏览与提取模式

### 交互与快照模式

> 若 `<browser_context>` 显示当前标签页已在本网站（`id=<spaceId>`）且用户未指定，请先用 `ask_user_question` 确认在当前页（`claimTaskSpace(<spaceId>)`）还是新开空间（`taskSpace(...)`）。

```bash
browseokay nodejs <<'EOF'
// 若在当前页继续操作，改用: const task = await claimTaskSpace(<spaceId>); const page = task.userPage();
const task = await taskSpace("yc-jobs-browse");
const page = task.page("p1");
await page.goto("https://www.workatastartup.com/");
console.log(await page.snapshot());
EOF
```

## 3. 实测页面锚点与快捷入口

- **常用入口链接**:
  - [Home](https://www.workatastartup.com/)
  - [Jobs](https://www.workatastartup.com/jobs)
  - [Learn](https://www.workatastartup.com/learn)
  - [Market](https://www.workatastartup.com/market)
  - [Resume Review](https://www.workatastartup.com/resume)
