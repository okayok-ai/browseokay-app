---
name: modelscope
description: "魔搭开源模型与数据集社区，支持热门模型、创空间浏览与检索。"
domains: ["modelscope.cn","www.modelscope.cn"]
permissions: ["read"]
auth: "none"
antiBot: "strict"
lastVerifiedAt: "2026-12-14"
whenToUse: "当用户打开、引用或请求搜索、读取、总结或操作 ModelScope 魔搭（modelscope.cn）时使用。"
---

# ModelScope 魔搭 (modelscope.cn)

- **行业 / 分类**: AI 模型与智能体 (AI Platforms) (CN)
- **登录与风控**: `auth=none` · `antiBot=strict` · 实测入口 `https://modelscope.cn/models` (`waf_or_captcha`)

## 1. 认证与合规边界

- **探测实况 (`waf_or_captcha`)**: 该站对无状态自动化访问触发了风控/人机校验（`模型库首页 · 魔搭社区`）。
- **严格禁止绕过**: 不得尝试点击滑块、破解 Turnstile/CAPTCHA 或模拟验证。
- 若用户浏览器当前已打开并通过验证的标签页：优先直接运行 `browseokay read` 读取当前页面内容；否则打开入口页并调用 `await task.handOff()` 请用户手动完成验证后再继续。

## 2. 推荐浏览与提取模式

### 交互与快照模式

> 若 `<browser_context>` 显示当前标签页已在本网站（`id=<spaceId>`）且用户未指定，请先用 `ask_user_question` 确认在当前页（`claimTaskSpace(<spaceId>)`）还是新开空间（`taskSpace(...)`）。

```bash
browseokay nodejs <<'EOF'
// 若在当前页继续操作，改用: const task = await claimTaskSpace(<spaceId>); const page = task.userPage();
const task = await taskSpace("modelscope-browse");
const page = task.page("p1");
await page.goto("https://modelscope.cn/models");
console.log(await page.snapshot());
EOF
```

## 3. 实测页面锚点与快捷入口

- **URL 直达搜索**: `https://modelscope.cn/search?search={{query}}`
- **页面搜索框**: `input[type="text"]`（占位符: `快速搜索`）
- **常用入口链接**:
  - [首页](https://modelscope.cn/home)
  - [模型库](https://modelscope.cn/models)
  - [数据集](https://modelscope.cn/datasets)
  - [创空间](https://modelscope.cn/studios)
  - [开发者实践](https://modelscope.cn/spotlight)
