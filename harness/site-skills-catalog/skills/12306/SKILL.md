---
name: 12306
description: "铁路 12306 余票车次查询与购票入口（登录核验与下单交接用户完成）。"
domains: ["12306.cn","www.12306.cn","kyfw.12306.cn"]
permissions: ["read","write"]
auth: "required"
antiBot: "strict"
lastVerifiedAt: "2026-12-14"
whenToUse: "当用户打开、引用或请求搜索、读取、总结或操作 铁路 12306（12306.cn）时使用。"
---

# 铁路 12306 (12306.cn)

- **行业 / 分类**: 出行、地图与旅游 (Travel & Maps) (CN)
- **登录与风控**: `auth=required` · `antiBot=strict` · 实测入口 `https://www.12306.cn/index/` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- **写操作与风控边界**: 涉及发布、评论、收藏、下单、发消息等写操作，必须确认用户明确授权；若出现登录墙、滑块或人机校验，立即调用 `await task.handOff()` 交给用户处理。

## 2. 推荐浏览与提取模式

### 交互与快照模式

> 若 `<browser_context>` 显示当前标签页已在本网站（`id=<spaceId>`）且用户未指定，请先用 `ask_user_question` 确认在当前页（`claimTaskSpace(<spaceId>)`）还是新开空间（`taskSpace(...)`）。

```bash
browseokay nodejs <<'EOF'
// 若在当前页继续操作，改用: const task = await claimTaskSpace(<spaceId>); const page = task.userPage();
const task = await taskSpace("12306-browse");
const page = task.page("p1");
await page.goto("https://www.12306.cn/index/");
console.log(await page.snapshot());
EOF
```

## 3. 实测页面锚点与快捷入口

- **页面搜索框**: `#search-input`（占位符: `搜索车票、餐饮、常旅客、相关规章`）
