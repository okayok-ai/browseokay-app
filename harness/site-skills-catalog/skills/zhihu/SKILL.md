---
name: zhihu
description: "知乎问答与专栏社区，支持发现页、热榜阅读及登录态交互。"
domains: ["zhihu.com","www.zhihu.com","zhuanlan.zhihu.com"]
permissions: ["read","write"]
auth: "optional"
antiBot: "none"
lastVerifiedAt: "2026-12-14"
whenToUse: "当用户打开、引用或请求搜索、读取、总结或操作 知乎（zhihu.com）时使用。"
---

# 知乎 (zhihu.com)

- **行业 / 分类**: 搜索与百科知识 (Search & Knowledge) (CN)
- **登录与风控**: `auth=optional` · `antiBot=none` · 实测入口 `https://www.zhihu.com/explore` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- **写操作与风控边界**: 涉及发布、评论、收藏、下单、发消息等写操作，必须确认用户明确授权；若出现登录墙、滑块或人机校验，立即调用 `await task.handOff()` 交给用户处理。

## 2. 推荐浏览与提取模式

### 交互与快照模式

> 若 `<browser_context>` 显示当前标签页已在本网站（`id=<spaceId>`）且用户未指定，请先用 `ask_user_question` 确认在当前页（`claimTaskSpace(<spaceId>)`）还是新开空间（`taskSpace(...)`）。

```bash
browseokay nodejs <<'EOF'
// 若在当前页继续操作，改用: const task = await claimTaskSpace(<spaceId>); const page = task.userPage();
const task = await taskSpace("zhihu-browse");
const page = task.page("p1");
await page.goto("https://www.zhihu.com/explore");
console.log(await page.snapshot());
EOF
```

## 3. 实测页面锚点与快捷入口

- **URL 直达搜索**: `https://www.zhihu.com/search?type=content&q={{query}}`
- **页面搜索框**: `#Popover1-toggle`（占位符: `国乒男单总决赛2战2负`）
- **常用入口链接**:
  - [关注](https://www.zhihu.com/signin?next=%2Ffollow)
  - [推荐](https://www.zhihu.com/signin?next=%2F)
  - [热榜](https://www.zhihu.com/signin?next=%2Fhot)
  - [专栏](https://www.zhihu.com/signin?next=%2Fcolumn-square)
  - [圈子](https://www.zhihu.com/signin?next=%2Fring-feeds)
