---
name: coingecko
description: "Cryptocurrency market caps, prices, 24h changes, and coin lookups."
domains: ["coingecko.com","www.coingecko.com"]
permissions: ["read"]
auth: "none"
antiBot: "strict"
lastVerifiedAt: "2026-12-14"
whenToUse: "Use whenever the user opens, references, or asks to read, search, or operate CoinGecko (coingecko.com)."
---

# CoinGecko (coingecko.com)

- **行业 / 分类**: 设计与金融加密 (Design & Finance) (GLOBAL)
- **登录与风控**: `auth=none` · `antiBot=strict` · 实测入口 `https://www.coingecko.com/` (`waf_or_captcha`)

## 1. 认证与合规边界

- **探测实况 (`waf_or_captcha`)**: 该站对无状态自动化访问触发了风控/人机校验（`Cryptocurrency Prices, Charts, and Crypto Market Cap | Coingecko`）。
- **严格禁止绕过**: 不得尝试点击滑块、破解 Turnstile/CAPTCHA 或模拟验证。
- 若用户浏览器当前已打开并通过验证的标签页：优先直接运行 `browseokay read` 读取当前页面内容；否则打开入口页并调用 `await task.handOff()` 请用户手动完成验证后再继续。

## 2. 推荐浏览与提取模式

### 交互与快照模式

> 若 `<browser_context>` 显示当前标签页已在本网站（`id=<spaceId>`）且用户未指定，请先用 `ask_user_question` 确认在当前页（`claimTaskSpace(<spaceId>)`）还是新开空间（`taskSpace(...)`）。

```bash
browseokay nodejs <<'EOF'
// 若在当前页继续操作，改用: const task = await claimTaskSpace(<spaceId>); const page = task.userPage();
const task = await taskSpace("coingecko-browse");
const page = task.page("p1");
await page.goto("https://www.coingecko.com/");
console.log(await page.snapshot());
EOF
```

## 3. 实测页面锚点与快捷入口

- **URL 直达搜索**: `https://www.coingecko.com/en/search?query={{query}}`
- **常用入口链接**:
  - [RWA Outlook 2027](https://www.coingecko.com/en/api/reports/rwa-outlook-nov-2026)
  - [20,858](https://www.coingecko.com/)
  - [1,527](https://www.coingecko.com/en/exchanges)
  - [$1.797T](https://www.coingecko.com/en/charts)
  - [$39.434B](https://www.coingecko.com/en/charts/exchanges)
