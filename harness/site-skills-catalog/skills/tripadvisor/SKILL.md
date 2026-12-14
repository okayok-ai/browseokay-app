---
name: tripadvisor
description: "Travel reviews, hotels, restaurants, and attraction rankings on Tripadvisor."
domains: ["tripadvisor.com","www.tripadvisor.com"]
permissions: ["read"]
auth: "none"
antiBot: "none"
lastVerifiedAt: "2026-12-14"
whenToUse: "Use whenever the user opens, references, or asks to read, search, or operate Tripadvisor (tripadvisor.com)."
---

# Tripadvisor (tripadvisor.com)

- **行业 / 分类**: 出行、地图与旅游 (Travel & Maps) (GLOBAL)
- **登录与风控**: `auth=none` · `antiBot=none` · 实测入口 `https://www.tripadvisor.com/` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- 若遇到偶发登录弹窗或验证码校验，立即调用 `await task.handOff()` 交给用户完成，切勿绕过。

## 2. 推荐浏览与提取模式

### Fast Path 脚本（已实测通过）

```bash
browseokay nodejs --file "scripts/extract.mjs" --arg limit=10
```

- 验证选择器: `main ul li a[href]`（实测首页提取 12 条记录）。
- 若页面动态改版或脚本返回 `gated: true`，自动退回 `browseokay read` / `page.snapshot()` + `task.handOff()`。

## 3. 实测页面锚点与快捷入口

- **页面搜索框**: `input[name="q"]`（占位符: `Places to go, things to do, hotels...`）
- **常用入口链接**:
  - [Plan with AI](https://www.tripadvisor.com/AIAssistant)
  - [Forums](https://www.tripadvisor.com/ForumHome)
  - [Sign in](https://www.tripadvisor.com/RegistrationController?flow=sign_up_and_save&returnTo=%2F&fullscreen=true&flowOrigin=login&hideNavigation=true&isLithium=true)
  - [Book now](https://www.tripadvisor.com/Articles-lDd1Rn5skv10-Summers_counting_on_you.html)
  - [Outdoors](https://www.tripadvisor.com/Attractions-h1-Outdoor_Activities.html)
