---
name: yuque
description: "语雀知识库、探索频道与技术文档全文读取及笔记整理。"
domains: ["yuque.com","www.yuque.com"]
permissions: ["read","write"]
auth: "optional"
antiBot: "strict"
lastVerifiedAt: "2026-12-14"
whenToUse: "当用户打开、引用或请求搜索、读取、总结或操作 语雀（yuque.com）时使用。"
---

# 语雀 (yuque.com)

- **行业 / 分类**: 文档、办公与协作 (Docs & Collaboration) (CN)
- **登录与风控**: `auth=optional` · `antiBot=strict` · 实测入口 `https://www.yuque.com/login?goto=https%3A%2F%2Fwww.yuque.com%2Fdashboard%2Fexplore` (`waf_or_captcha`)

## 1. 认证与合规边界

- **探测实况 (`waf_or_captcha`)**: 该站对无状态自动化访问触发了风控/人机校验（`登录 · 语雀`）。
- **严格禁止绕过**: 不得尝试点击滑块、破解 Turnstile/CAPTCHA 或模拟验证。
- 若用户浏览器当前已打开并通过验证的标签页：优先直接运行 `browseokay read` 读取当前页面内容；否则打开入口页并调用 `await task.handOff()` 请用户手动完成验证后再继续。

## 2. 推荐浏览与提取模式

### 交互与快照模式

> 若 `<browser_context>` 显示当前标签页已在本网站（`id=<spaceId>`）且用户未指定，请先用 `ask_user_question` 确认在当前页（`claimTaskSpace(<spaceId>)`）还是新开空间（`taskSpace(...)`）。

```bash
browseokay nodejs <<'EOF'
// 若在当前页继续操作，改用: const task = await claimTaskSpace(<spaceId>); const page = task.userPage();
const task = await taskSpace("yuque-browse");
const page = task.page("p1");
await page.goto("https://www.yuque.com/login?goto=https%3A%2F%2Fwww.yuque.com%2Fdashboard%2Fexplore");
console.log(await page.snapshot());
EOF
```

## 3. 实测页面锚点与快捷入口

- **URL 直达搜索**: `https://www.yuque.com/search?q={{query}}`
