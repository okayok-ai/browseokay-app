---
name: zhipuai
description: "智谱 AI 开放平台与文档中心，支持模型列表与开发指南浏览。"
domains: ["open.bigmodel.cn","chatglm.cn","www.zhipuai.cn"]
permissions: ["read","write"]
auth: "required"
antiBot: "none"
lastVerifiedAt: "2026-12-14"
whenToUse: "当用户打开、引用或请求搜索、读取、总结或操作 智谱清言 / BigModel（open.bigmodel.cn）时使用。"
---

# 智谱清言 / BigModel (open.bigmodel.cn)

- **行业 / 分类**: AI 模型与智能体 (AI Platforms) (CN)
- **登录与风控**: `auth=required` · `antiBot=none` · 实测入口 `https://open.bigmodel.cn/` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- **写操作与风控边界**: 涉及发布、评论、收藏、下单、发消息等写操作，必须确认用户明确授权；若出现登录墙、滑块或人机校验，立即调用 `await task.handOff()` 交给用户处理。

## 2. 推荐浏览与提取模式

### 交互与快照模式

> 若 `<browser_context>` 显示当前标签页已在本网站（`id=<spaceId>`）且用户未指定，请先用 `ask_user_question` 确认在当前页（`claimTaskSpace(<spaceId>)`）还是新开空间（`taskSpace(...)`）。

```bash
browseokay nodejs <<'EOF'
// 若在当前页继续操作，改用: const task = await claimTaskSpace(<spaceId>); const page = task.userPage();
const task = await taskSpace("zhipuai-browse");
const page = task.page("p1");
await page.goto("https://open.bigmodel.cn/");
console.log(await page.snapshot());
EOF
```

## 3. 实测页面锚点与快捷入口

- **页面搜索框**: `input[type="text"]`（占位符: `开始探索`）
- **常用入口链接**:
  - [GLM-5.4](https://z.ai/blog/glm-5.4)
  - [GLM-5.3](https://z.ai/blog/glm-5.3)
  - [GLM-5.3-Flash](https://z.ai/blog/glm-5.3-flash)
  - [GLM-5.2](https://www.zhipuai.cn/zh/research/161)
  - [全部模型](https://docs.bigmodel.cn/cn/guide/start/model-overview)
