---
name: linkedin
description: "LinkedIn jobs, profiles, and company pages with auth-wall handoff and safe snapshot reading."
domains: ["linkedin.com","www.linkedin.com"]
permissions: ["read","write"]
auth: "required"
antiBot: "strict"
lastVerifiedAt: "2026-12-14"
whenToUse: "Use whenever the user opens, references, or asks to read, search, or operate LinkedIn (linkedin.com)."
---

# LinkedIn (linkedin.com)

- **行业 / 分类**: 职场招聘与企业查询 (Jobs & Corporate) (GLOBAL)
- **登录与风控**: `auth=required` · `antiBot=strict` · 实测入口 `https://www.linkedin.com/jobs/` (`waf_or_captcha`)

## 1. 认证与合规边界

- **探测实况 (`waf_or_captcha`)**: 该站对无状态自动化访问触发了风控/人机校验（`领英领英职位搜索: 查找US的职位、实习机会和附近职位`）。
- **严格禁止绕过**: 不得尝试点击滑块、破解 Turnstile/CAPTCHA 或模拟验证。
- 若用户浏览器当前已打开并通过验证的标签页：优先直接运行 `browseokay read` 读取当前页面内容；否则打开入口页并调用 `await task.handOff()` 请用户手动完成验证后再继续。

## 2. 推荐浏览与提取模式

### 交互与快照模式

> 若 `<browser_context>` 显示当前标签页已在本网站（`id=<spaceId>`）且用户未指定，请先用 `ask_user_question` 确认在当前页（`claimTaskSpace(<spaceId>)`）还是新开空间（`taskSpace(...)`）。

```bash
browseokay nodejs <<'EOF'
// 若在当前页继续操作，改用: const task = await claimTaskSpace(<spaceId>); const page = task.userPage();
const task = await taskSpace("linkedin-browse");
const page = task.page("p1");
await page.goto("https://www.linkedin.com/jobs/");
console.log(await page.snapshot());
EOF
```

## 3. 实测页面锚点与快捷入口

- **页面搜索框**: `#session_key`
- **常用入口链接**:
  - [领英](https://www.linkedin.com/?trk=guest_homepage-jobseeker_nav-header-logo)
  - [立即加入](https://www.linkedin.com/signup?_l=zh&session_redirect=https%3A%2F%2Fwww.linkedin.com%2Fjobs&trk=guest_homepage-jobseeker_nav-header-join)
  - [登录](https://www.linkedin.com/login/zh-cn?fromSignIn=true&session_redirect=https%3A%2F%2Fwww.linkedin.com%2Fjobs&trk=guest_homepage-jobseeker_nav-header-signin)
  - [忘记密码](https://www.linkedin.com/uas/request-password-reset?trk=homepage-jobseeker_forgot_password)
  - [《用户协议》](https://www.linkedin.com/legal/user-agreement?trk=homepage-jobseeker_auth-button_user-agreement)
