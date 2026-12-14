---
name: aliyun
description: "阿里云帮助文档与产品中心，支持云产品文档检索与参数规格阅读。"
domains: ["aliyun.com","www.aliyun.com","help.aliyun.com"]
permissions: ["read"]
auth: "none"
antiBot: "none"
lastVerifiedAt: "2026-12-14"
whenToUse: "当用户打开、引用或请求搜索、读取、总结或操作 阿里云（aliyun.com）时使用。"
---

# 阿里云 (aliyun.com)

- **行业 / 分类**: 云计算与技术文档 (Cloud & Tech Docs) (CN)
- **登录与风控**: `auth=none` · `antiBot=none` · 实测入口 `https://help.aliyun.com/zh` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- 若遇到偶发登录弹窗或验证码校验，立即调用 `await task.handOff()` 交给用户完成，切勿绕过。

## 2. 推荐浏览与提取模式

### 交互与快照模式

> 若 `<browser_context>` 显示当前标签页已在本网站（`id=<spaceId>`）且用户未指定，请先用 `ask_user_question` 确认在当前页（`claimTaskSpace(<spaceId>)`）还是新开空间（`taskSpace(...)`）。

```bash
browseokay nodejs <<'EOF'
// 若在当前页继续操作，改用: const task = await claimTaskSpace(<spaceId>); const page = task.userPage();
const task = await taskSpace("aliyun-browse");
const page = task.page("p1");
await page.goto("https://help.aliyun.com/zh");
console.log(await page.snapshot());
EOF
```

## 3. 实测页面锚点与快捷入口

- **URL 直达搜索**: `https://help.aliyun.com/search/?k={{query}}`
- **页面搜索框**: `input[type="text"]`（占位符: `大模型`）
- **常用入口链接**:
  - [大模型](https://www.qianwenai.com/)
  - [产品](https://www.aliyun.com/product/list)
  - [解决方案](https://www.aliyun.com/solution/tech-solution/)
  - [权益](https://www.aliyun.com/benefit)
  - [定价](https://www.aliyun.com/price)
