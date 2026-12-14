---
name: pypi
description: "Python Package Index for searching packages, releases, dependencies, and project links."
domains: ["pypi.org"]
permissions: ["read"]
auth: "none"
antiBot: "none"
lastVerifiedAt: "2026-12-14"
whenToUse: "Use whenever the user opens, references, or asks to read, search, or operate PyPI (pypi.org)."
---

# PyPI (pypi.org)

- **行业 / 分类**: 开发者与开源托管 (Developer & Open Source) (GLOBAL)
- **登录与风控**: `auth=none` · `antiBot=none` · 实测入口 `https://pypi.org/` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- 若遇到偶发登录弹窗或验证码校验，立即调用 `await task.handOff()` 交给用户完成，切勿绕过。

## 2. 推荐浏览与提取模式

### 交互与快照模式

> 若 `<browser_context>` 显示当前标签页已在本网站（`id=<spaceId>`）且用户未指定，请先用 `ask_user_question` 确认在当前页（`claimTaskSpace(<spaceId>)`）还是新开空间（`taskSpace(...)`）。

```bash
browseokay nodejs <<'EOF'
// 若在当前页继续操作，改用: const task = await claimTaskSpace(<spaceId>); const page = task.userPage();
const task = await taskSpace("pypi-browse");
const page = task.page("p1");
await page.goto("https://pypi.org/");
console.log(await page.snapshot());
EOF
```

## 3. 实测页面锚点与快捷入口

- **URL 直达搜索**: `https://pypi.org/search/?q={{query}}`
- **页面搜索框**: `#search`（占位符: `Type '/' to search projects`）
- **常用入口链接**:
  - [Blog](https://blog.pypi.org/)
  - [Docs](https://docs.pypi.org/)
  - [Log in](https://pypi.org/account/login/?next=https%3A%2F%2Fpypi.org%2F)
  - [Register](https://pypi.org/account/register/)
  - [browse projects](https://pypi.org/search/)
