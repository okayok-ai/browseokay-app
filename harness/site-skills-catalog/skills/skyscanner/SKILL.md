---
name: skyscanner
description: "Flight comparison interface with anti-bot detection awareness."
domains: ["skyscanner.net","www.skyscanner.net","www.skyscanner.com"]
permissions: ["read"]
auth: "none"
antiBot: "strict"
lastVerifiedAt: "2026-12-14"
whenToUse: "Use whenever the user opens, references, or asks to read, search, or operate Skyscanner (skyscanner.net)."
---

# Skyscanner (skyscanner.net)

- **行业 / 分类**: 出行、地图与旅游 (Travel & Maps) (GLOBAL)
- **登录与风控**: `auth=none` · `antiBot=strict` · 实测入口 `https://www.skyscanner.net/sttc/px/captcha-v2/index.html?url=Lz8=&uuid=24ee7ef7-f737-11f1-91fd-554759fe4c35&vid=` (`waf_or_captcha`)

## 1. 认证与合规边界

- **探测实况 (`waf_or_captcha`)**: 该站对无状态自动化访问触发了风控/人机校验（`Skyscanner`）。
- **严格禁止绕过**: 不得尝试点击滑块、破解 Turnstile/CAPTCHA 或模拟验证。
- 若用户浏览器当前已打开并通过验证的标签页：优先直接运行 `browseokay read` 读取当前页面内容；否则打开入口页并调用 `await task.handOff()` 请用户手动完成验证后再继续。

## 2. 推荐浏览与提取模式

### 交互与快照模式

> 若 `<browser_context>` 显示当前标签页已在本网站（`id=<spaceId>`）且用户未指定，请先用 `ask_user_question` 确认在当前页（`claimTaskSpace(<spaceId>)`）还是新开空间（`taskSpace(...)`）。

```bash
browseokay nodejs <<'EOF'
// 若在当前页继续操作，改用: const task = await claimTaskSpace(<spaceId>); const page = task.userPage();
const task = await taskSpace("skyscanner-browse");
const page = task.page("p1");
await page.goto("https://www.skyscanner.net/sttc/px/captcha-v2/index.html?url=Lz8=&uuid=24ee7ef7-f737-11f1-91fd-554759fe4c35&vid=");
console.log(await page.snapshot());
EOF
```
