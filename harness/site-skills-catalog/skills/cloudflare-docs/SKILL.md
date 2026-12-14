---
name: cloudflare-docs
description: "Cloudflare developer docs for Workers, Pages, D1, R2, and Zero Trust, plus dashboard handoff."
domains: ["developers.cloudflare.com","cloudflare.com","dash.cloudflare.com"]
permissions: ["read","write"]
auth: "optional"
antiBot: "strict"
lastVerifiedAt: "2026-12-14"
whenToUse: "Use whenever the user opens, references, or asks to read, search, or operate Cloudflare Docs (developers.cloudflare.com)."
---

# Cloudflare Docs (developers.cloudflare.com)

- **行业 / 分类**: 云计算与技术文档 (Cloud & Tech Docs) (GLOBAL)
- **登录与风控**: `auth=optional` · `antiBot=strict` · 实测入口 `https://developers.cloudflare.com/` (`waf_or_captcha`)

## 1. 认证与合规边界

- **探测实况 (`waf_or_captcha`)**: 该站对无状态自动化访问触发了风控/人机校验（`Cloudflare Developer Docs | Cloudflare Docs`）。
- **严格禁止绕过**: 不得尝试点击滑块、破解 Turnstile/CAPTCHA 或模拟验证。
- 若用户浏览器当前已打开并通过验证的标签页：优先直接运行 `browseokay read` 读取当前页面内容；否则打开入口页并调用 `await task.handOff()` 请用户手动完成验证后再继续。

## 2. 推荐浏览与提取模式

### 交互与快照模式

> 若 `<browser_context>` 显示当前标签页已在本网站（`id=<spaceId>`）且用户未指定，请先用 `ask_user_question` 确认在当前页（`claimTaskSpace(<spaceId>)`）还是新开空间（`taskSpace(...)`）。

```bash
browseokay nodejs <<'EOF'
// 若在当前页继续操作，改用: const task = await claimTaskSpace(<spaceId>); const page = task.userPage();
const task = await taskSpace("cloudflare-docs-browse");
const page = task.page("p1");
await page.goto("https://developers.cloudflare.com/");
console.log(await page.snapshot());
EOF
```

## 3. 实测页面锚点与快捷入口

- **URL 直达搜索**: `https://developers.cloudflare.com/search/?query={{query}}`
- **页面搜索框**: `input[type="search"]`（占位符: `Filter sidebar`）
- **常用入口链接**:
  - [Docs](https://developers.cloudflare.com/)
  - [Directory](https://developers.cloudflare.com/directory/)
  - [API](https://developers.cloudflare.com/api/)
  - [SDKs](https://developers.cloudflare.com/fundamentals/api/reference/sdks/)
  - [Changelog](https://developers.cloudflare.com/changelog/)
