---
name: maimai
description: "脉脉职场社区、公司点评与职位动态读取与登录接管。"
domains: ["maimai.cn"]
permissions: ["read","write"]
auth: "required"
antiBot: "strict"
lastVerifiedAt: "2026-12-14"
whenToUse: "当用户打开、引用或请求搜索、读取、总结或操作 脉脉（maimai.cn）时使用。"
---

# 脉脉 (maimai.cn)

- **行业 / 分类**: 职场招聘与企业查询 (Jobs & Corporate) (CN)
- **登录与风控**: `auth=required` · `antiBot=strict` · 实测入口 `https://maimai.cn/` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- **写操作与风控边界**: 涉及发布、评论、收藏、下单、发消息等写操作，必须确认用户明确授权；若出现登录墙、滑块或人机校验，立即调用 `await task.handOff()` 交给用户处理。

## 2. 推荐浏览与提取模式

### 交互与快照模式

> 若 `<browser_context>` 显示当前标签页已在本网站（`id=<spaceId>`）且用户未指定，请先用 `ask_user_question` 确认在当前页（`claimTaskSpace(<spaceId>)`）还是新开空间（`taskSpace(...)`）。

```bash
browseokay nodejs <<'EOF'
// 若在当前页继续操作，改用: const task = await claimTaskSpace(<spaceId>); const page = task.userPage();
const task = await taskSpace("maimai-browse");
const page = task.page("p1");
await page.goto("https://maimai.cn/");
console.log(await page.snapshot());
EOF
```

## 3. 实测页面锚点与快捷入口

- **页面搜索框**: `input[name="query"]`（占位符: `搜索`）
- **常用入口链接**:
  - [首页](https://maimai.cn/n/platform/homepage)
  - [找工作](https://maimai.cn/n/platform/homepage/jobs)
  - [招人才](https://maimai.cn/ent)
  - [看社区](https://maimai.cn/community)
  - [企业号](https://maimai.cn/platform/login?to=https%3A%2F%2Fmaimai.cn%2Fent%2Fv2%2Fcompany%2Fhome)
