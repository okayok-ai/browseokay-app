---
name: gitlab
description: "GitLab public project discovery, repository navigation, issues, and CI/CD pipelines."
domains: ["gitlab.com"]
permissions: ["read","write"]
auth: "optional"
antiBot: "none"
lastVerifiedAt: "2026-12-14"
whenToUse: "Use whenever the user opens, references, or asks to read, search, or operate GitLab (gitlab.com)."
---

# GitLab (gitlab.com)

- **行业 / 分类**: 开发者与开源托管 (Developer & Open Source) (GLOBAL)
- **登录与风控**: `auth=optional` · `antiBot=none` · 实测入口 `https://gitlab.com/explore/projects/active` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- **写操作与风控边界**: 涉及发布、评论、收藏、下单、发消息等写操作，必须确认用户明确授权；若出现登录墙、滑块或人机校验，立即调用 `await task.handOff()` 交给用户处理。

## 2. 推荐浏览与提取模式

### 交互与快照模式

> 若 `<browser_context>` 显示当前标签页已在本网站（`id=<spaceId>`）且用户未指定，请先用 `ask_user_question` 确认在当前页（`claimTaskSpace(<spaceId>)`）还是新开空间（`taskSpace(...)`）。

```bash
browseokay nodejs <<'EOF'
// 若在当前页继续操作，改用: const task = await claimTaskSpace(<spaceId>); const page = task.userPage();
const task = await taskSpace("gitlab-browse");
const page = task.page("p1");
await page.goto("https://gitlab.com/explore/projects/active");
console.log(await page.snapshot());
EOF
```

## 3. 实测页面锚点与快捷入口

- **URL 直达搜索**: `https://gitlab.com/explore/projects?name={{query}}`
- **页面搜索框**: `input`（占位符: `过滤或搜索（至少 3 个字符）`）
- **常用入口链接**:
  - [跳转到主要内容](https://gitlab.com/explore/projects/active#content-body)
  - [主页](https://gitlab.com/)
  - [获取免费试用](https://gitlab.com/users/sign_up)
  - [登录](https://gitlab.com/users/sign_in?redirect_to_referer=yes)
  - [为什么选择 GitLab](https://about.gitlab.com/why-gitlab)
