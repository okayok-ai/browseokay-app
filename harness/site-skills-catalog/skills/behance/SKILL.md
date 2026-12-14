---
name: behance
description: "Creative project showcases across graphic design, 3D, photography, and UI."
domains: ["behance.net","www.behance.net"]
permissions: ["read"]
auth: "none"
antiBot: "none"
lastVerifiedAt: "2026-12-14"
whenToUse: "Use whenever the user opens, references, or asks to read, search, or operate Behance (behance.net)."
---

# Behance (behance.net)

- **行业 / 分类**: 设计与金融加密 (Design & Finance) (GLOBAL)
- **登录与风控**: `auth=none` · `antiBot=none` · 实测入口 `https://www.behance.net/` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- 若遇到偶发登录弹窗或验证码校验，立即调用 `await task.handOff()` 交给用户完成，切勿绕过。

## 2. 推荐浏览与提取模式

### 交互与快照模式

> 若 `<browser_context>` 显示当前标签页已在本网站（`id=<spaceId>`）且用户未指定，请先用 `ask_user_question` 确认在当前页（`claimTaskSpace(<spaceId>)`）还是新开空间（`taskSpace(...)`）。

```bash
browseokay nodejs <<'EOF'
// 若在当前页继续操作，改用: const task = await claimTaskSpace(<spaceId>); const page = task.userPage();
const task = await taskSpace("behance-browse");
const page = task.page("p1");
await page.goto("https://www.behance.net/");
console.log(await page.snapshot());
EOF
```

## 3. 实测页面锚点与快捷入口

- **URL 直达搜索**: `https://www.behance.net/search/projects/{{query}}`
- **页面搜索框**: `#input-v-0-0-0-0-0-0-5-0-0-2-1-0`（占位符: `搜索 Behance……`）
- **常用入口链接**:
  - [探索](https://www.behance.net/?tracking_source=nav20)
  - [职位](https://www.behance.net/joblist?tracking_source=nav20)
  - [在 App Store 上下载](https://itunes.apple.com/us/app/behance/id489667151)
  - [在 Google Play 上获取](https://play.google.com/store/apps/details?id=com.behance.behance)
  - [Behance 上的工作机会](https://www.adobe.com/careers.html)
