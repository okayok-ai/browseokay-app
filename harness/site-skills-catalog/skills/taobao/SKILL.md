---
name: taobao
description: "淘宝商品浏览与购物车/订单查看辅助，遇到登录与风控滑块自动交接用户。"
domains: ["taobao.com","www.taobao.com","s.taobao.com","item.taobao.com"]
permissions: ["read","write"]
auth: "required"
antiBot: "strict"
lastVerifiedAt: "2026-12-14"
whenToUse: "当用户打开、引用或请求搜索、读取、总结或操作 淘宝（taobao.com）时使用。"
---

# 淘宝 (taobao.com)

- **行业 / 分类**: 电商消费与本地生活 (E-commerce & Local Life) (CN)
- **登录与风控**: `auth=required` · `antiBot=strict` · 实测入口 `https://www.taobao.com/` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- **写操作与风控边界**: 涉及发布、评论、收藏、下单、发消息等写操作，必须确认用户明确授权；若出现登录墙、滑块或人机校验，立即调用 `await task.handOff()` 交给用户处理。

## 2. 推荐浏览与提取模式

### 交互与快照模式

> 若 `<browser_context>` 显示当前标签页已在本网站（`id=<spaceId>`）且用户未指定，请先用 `ask_user_question` 确认在当前页（`claimTaskSpace(<spaceId>)`）还是新开空间（`taskSpace(...)`）。

```bash
browseokay nodejs <<'EOF'
// 若在当前页继续操作，改用: const task = await claimTaskSpace(<spaceId>); const page = task.userPage();
const task = await taskSpace("taobao-browse");
const page = task.page("p1");
await page.goto("https://www.taobao.com/");
console.log(await page.snapshot());
EOF
```

## 3. 实测页面锚点与快捷入口

- **URL 直达搜索**: `https://s.taobao.com/search?q={{query}}`
- **页面搜索框**: `#q`
