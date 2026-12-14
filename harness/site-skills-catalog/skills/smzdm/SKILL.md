---
name: smzdm
description: "什么值得买好价优惠爆料、消费评测与比价列表快速抽取。"
domains: ["smzdm.com","www.smzdm.com","search.smzdm.com"]
permissions: ["read"]
auth: "none"
antiBot: "none"
lastVerifiedAt: "2026-12-14"
whenToUse: "当用户打开、引用或请求搜索、读取、总结或操作 什么值得买（smzdm.com）时使用。"
---

# 什么值得买 (smzdm.com)

- **行业 / 分类**: 电商消费与本地生活 (E-commerce & Local Life) (CN)
- **登录与风控**: `auth=none` · `antiBot=none` · 实测入口 `https://www.smzdm.com/` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- 若遇到偶发登录弹窗或验证码校验，立即调用 `await task.handOff()` 交给用户完成，切勿绕过。

## 2. 推荐浏览与提取模式

### Fast Path 脚本（已实测通过）

```bash
browseokay nodejs --file "scripts/extract.mjs" --arg limit=10
```

- 验证选择器: `article a[href]`（实测首页提取 12 条记录）。
- 若页面动态改版或脚本返回 `gated: true`，自动退回 `browseokay read` / `page.snapshot()` + `task.handOff()`。

## 3. 实测页面锚点与快捷入口

- **URL 直达搜索**: `https://search.smzdm.com/?s={{query}}`
- **页面搜索框**: `input[type="text"]`（占位符: `把冬天过暖`）
- **常用入口链接**:
  - [兴趣](https://www.smzdm.com/)
  - [好价](https://www.smzdm.com/jingxuan/)
  - [百科](https://www.smzdm.com/wiki/)
  - [我的](https://www.smzdm.com/user/)
  - [张大妈AI](https://www.smzdm.com/zhangdama/)
