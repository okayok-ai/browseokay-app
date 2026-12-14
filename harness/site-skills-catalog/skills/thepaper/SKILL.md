---
name: thepaper
description: "澎湃新闻时政与财经要闻首页要目浏览及正文读取。"
domains: ["thepaper.cn","www.thepaper.cn"]
permissions: ["read"]
auth: "none"
antiBot: "strict"
lastVerifiedAt: "2026-12-14"
whenToUse: "当用户打开、引用或请求搜索、读取、总结或操作 澎湃新闻（thepaper.cn）时使用。"
---

# 澎湃新闻 (thepaper.cn)

- **行业 / 分类**: 科技、财经与新闻阅读 (Tech & News Media) (CN)
- **登录与风控**: `auth=none` · `antiBot=strict` · 实测入口 `https://www.thepaper.cn/` (`waf_or_captcha`)

## 1. 认证与合规边界

- **探测实况 (`waf_or_captcha`)**: 该站对无状态自动化访问触发了风控/人机校验（`澎湃新闻-专注时政与思想-ThePaper.cn`）。
- **严格禁止绕过**: 不得尝试点击滑块、破解 Turnstile/CAPTCHA 或模拟验证。
- 若用户浏览器当前已打开并通过验证的标签页：优先直接运行 `browseokay read` 读取当前页面内容；否则打开入口页并调用 `await task.handOff()` 请用户手动完成验证后再继续。

## 2. 推荐浏览与提取模式

### 交互与快照模式

> 若 `<browser_context>` 显示当前标签页已在本网站（`id=<spaceId>`）且用户未指定，请先用 `ask_user_question` 确认在当前页（`claimTaskSpace(<spaceId>)`）还是新开空间（`taskSpace(...)`）。

```bash
browseokay nodejs <<'EOF'
// 若在当前页继续操作，改用: const task = await claimTaskSpace(<spaceId>); const page = task.userPage();
const task = await taskSpace("thepaper-browse");
const page = task.page("p1");
await page.goto("https://www.thepaper.cn/");
console.log(await page.snapshot());
EOF
```

## 3. 实测页面锚点与快捷入口

- **URL 直达搜索**: `https://www.thepaper.cn/searchResult?id={{query}}`
- **页面搜索框**: `input[type="text"]`
- **常用入口链接**:
  - [要闻](https://www.thepaper.cn/)
  - [精选](https://www.thepaper.cn/channel_143064)
  - [国际](https://www.thepaper.cn/channel_122908)
  - [时事](https://www.thepaper.cn/channel_25950)
  - [财经](https://www.thepaper.cn/channel_25951)
