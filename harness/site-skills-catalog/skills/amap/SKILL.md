---
name: amap
description: "高德地图网页版 POI 地点搜索、路线规划与位置快照查看。"
domains: ["amap.com","www.amap.com","ditu.amap.com"]
permissions: ["read"]
auth: "none"
antiBot: "none"
lastVerifiedAt: "2026-12-14"
whenToUse: "当用户打开、引用或请求搜索、读取、总结或操作 高德地图（amap.com）时使用。"
---

# 高德地图 (amap.com)

- **行业 / 分类**: 出行、地图与旅游 (Travel & Maps) (CN)
- **登录与风控**: `auth=none` · `antiBot=none` · 实测入口 `https://www.amap.com/ssr/search` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- 若遇到偶发登录弹窗或验证码校验，立即调用 `await task.handOff()` 交给用户完成，切勿绕过。

## 2. 推荐浏览与提取模式

### 交互与快照模式

> 若 `<browser_context>` 显示当前标签页已在本网站（`id=<spaceId>`）且用户未指定，请先用 `ask_user_question` 确认在当前页（`claimTaskSpace(<spaceId>)`）还是新开空间（`taskSpace(...)`）。

```bash
browseokay nodejs <<'EOF'
// 若在当前页继续操作，改用: const task = await claimTaskSpace(<spaceId>); const page = task.userPage();
const task = await taskSpace("amap-browse");
const page = task.page("p1");
await page.goto("https://www.amap.com/ssr/search");
console.log(await page.snapshot());
EOF
```

## 3. 实测页面锚点与快捷入口

- **页面搜索框**: `input`（占位符: `搜索地点、公交、地铁`）
