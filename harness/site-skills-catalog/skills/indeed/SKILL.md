---
name: indeed
description: "Indeed job search and listings with Cloudflare/bot-gate awareness."
domains: ["indeed.com","www.indeed.com"]
permissions: ["read"]
auth: "none"
antiBot: "strict"
lastVerifiedAt: "2026-12-14"
whenToUse: "Use whenever the user opens, references, or asks to read, search, or operate Indeed (indeed.com)."
---

# Indeed (indeed.com)

- **行业 / 分类**: 职场招聘与企业查询 (Jobs & Corporate) (GLOBAL)
- **登录与风控**: `auth=none` · `antiBot=strict` · 实测入口 `https://www.indeed.com/` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- 若遇到偶发登录弹窗或验证码校验，立即调用 `await task.handOff()` 交给用户完成，切勿绕过。

## 2. 推荐浏览与提取模式

### 交互与快照模式

> 若 `<browser_context>` 显示当前标签页已在本网站（`id=<spaceId>`）且用户未指定，请先用 `ask_user_question` 确认在当前页（`claimTaskSpace(<spaceId>)`）还是新开空间（`taskSpace(...)`）。

```bash
browseokay nodejs <<'EOF'
// 若在当前页继续操作，改用: const task = await claimTaskSpace(<spaceId>); const page = task.userPage();
const task = await taskSpace("indeed-browse");
const page = task.page("p1");
await page.goto("https://www.indeed.com/");
console.log(await page.snapshot());
EOF
```

## 3. 实测页面锚点与快捷入口

- **页面搜索框**: `#text-input-what`（占位符: `Job title, keywords, or company`）
- **常用入口链接**:
  - [Home](https://www.indeed.com/)
  - [Company reviews](https://www.indeed.com/companies)
  - [Find salaries](https://www.indeed.com/career/salaries)
  - [Sign in](https://secure.indeed.com/auth?hl=en_US&co=US&continue=https%3A%2F%2Fwww.indeed.com%2F&tmpl=desktop&from=gnav-util-homepage&jsContinue=https%3A%2F%2Fwww.indeed.com%2Fonboarding%3Fhl%3Den_US%26co%3DUS%26from%3Dgnav-homepage&empContinue=https%3A%2F%2Faccount.indeed.com%2Fmyaccess)
  - [🇺🇸En](https://www.indeed.com/countries)
