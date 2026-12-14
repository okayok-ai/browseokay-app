---
name: zcool
description: "站酷设计灵感、首页精选作品集浏览与设计师作品检索。"
domains: ["zcool.com.cn","www.zcool.com.cn"]
permissions: ["read"]
auth: "none"
antiBot: "none"
lastVerifiedAt: "2026-12-14"
whenToUse: "当用户打开、引用或请求搜索、读取、总结或操作 站酷 ZCOOL（zcool.com.cn）时使用。"
---

# 站酷 ZCOOL (zcool.com.cn)

- **行业 / 分类**: 设计与金融加密 (Design & Finance) (CN)
- **登录与风控**: `auth=none` · `antiBot=none` · 实测入口 `https://www.zcool.com.cn/` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- 若遇到偶发登录弹窗或验证码校验，立即调用 `await task.handOff()` 交给用户完成，切勿绕过。

## 2. 推荐浏览与提取模式

### 交互与快照模式

> 若 `<browser_context>` 显示当前标签页已在本网站（`id=<spaceId>`）且用户未指定，请先用 `ask_user_question` 确认在当前页（`claimTaskSpace(<spaceId>)`）还是新开空间（`taskSpace(...)`）。

```bash
browseokay nodejs <<'EOF'
// 若在当前页继续操作，改用: const task = await claimTaskSpace(<spaceId>); const page = task.userPage();
const task = await taskSpace("zcool-browse");
const page = task.page("p1");
await page.goto("https://www.zcool.com.cn/");
console.log(await page.snapshot());
EOF
```

## 3. 实测页面锚点与快捷入口

- **URL 直达搜索**: `https://www.zcool.com.cn/search/content?word={{query}}`
- **页面搜索框**: `#headerSearchInput`（占位符: `10000+提示词`）
- **常用入口链接**:
  - [首页](https://www.zcool.com.cn/)
  - [发布作品](https://www.zcool.com.cn/uploadProduct)
  - [发布文章](https://www.zcool.com.cn/uploadArticle)
  - [发布服务](https://www.zcool.com.cn/retouching/create)
  - [发布资产](https://www.zcool.com.cn/ai/asset/publish)
