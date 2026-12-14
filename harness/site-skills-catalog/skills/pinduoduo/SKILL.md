---
name: pinduoduo
description: "拼多多官网入口与活动页信息读取。"
domains: ["pinduoduo.com","www.pinduoduo.com","mobile.yangkeduo.com"]
permissions: ["read"]
auth: "required"
antiBot: "strict"
lastVerifiedAt: "2026-12-14"
whenToUse: "当用户打开、引用或请求搜索、读取、总结或操作 拼多多（pinduoduo.com）时使用。"
---

# 拼多多 (pinduoduo.com)

- **行业 / 分类**: 电商消费与本地生活 (E-commerce & Local Life) (CN)
- **登录与风控**: `auth=required` · `antiBot=strict` · 实测入口 `https://www.pinduoduo.com/` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- 若遇到偶发登录弹窗或验证码校验，立即调用 `await task.handOff()` 交给用户完成，切勿绕过。

## 2. 推荐浏览与提取模式

### 交互与快照模式

> 若 `<browser_context>` 显示当前标签页已在本网站（`id=<spaceId>`）且用户未指定，请先用 `ask_user_question` 确认在当前页（`claimTaskSpace(<spaceId>)`）还是新开空间（`taskSpace(...)`）。

```bash
browseokay nodejs <<'EOF'
// 若在当前页继续操作，改用: const task = await claimTaskSpace(<spaceId>); const page = task.userPage();
const task = await taskSpace("pinduoduo-browse");
const page = task.page("p1");
await page.goto("https://www.pinduoduo.com/");
console.log(await page.snapshot());
EOF
```
