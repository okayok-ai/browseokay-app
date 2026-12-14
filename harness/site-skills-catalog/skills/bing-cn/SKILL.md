---
name: bing-cn
description: "微软必应中国版搜索，支持中英文网页检索与结果结构化读取。"
domains: ["cn.bing.com"]
permissions: ["read"]
auth: "none"
antiBot: "none"
lastVerifiedAt: "2026-12-14"
whenToUse: "当用户打开、引用或请求搜索、读取、总结或操作 必应中国（cn.bing.com）时使用。"
---

# 必应中国 (cn.bing.com)

- **行业 / 分类**: 搜索与百科知识 (Search & Knowledge) (CN)
- **登录与风控**: `auth=none` · `antiBot=none` · 实测入口 `https://cn.bing.com/` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- 若遇到偶发登录弹窗或验证码校验，立即调用 `await task.handOff()` 交给用户完成，切勿绕过。

## 2. 推荐浏览与提取模式

### 交互与快照模式

> 若 `<browser_context>` 显示当前标签页已在本网站（`id=<spaceId>`）且用户未指定，请先用 `ask_user_question` 确认在当前页（`claimTaskSpace(<spaceId>)`）还是新开空间（`taskSpace(...)`）。

```bash
browseokay nodejs <<'EOF'
// 若在当前页继续操作，改用: const task = await claimTaskSpace(<spaceId>); const page = task.userPage();
const task = await taskSpace("bing-cn-browse");
const page = task.page("p1");
await page.goto("https://cn.bing.com/");
console.log(await page.snapshot());
EOF
```

## 3. 实测页面锚点与快捷入口

- **URL 直达搜索**: `https://cn.bing.com/search?q={{query}}`
- **页面搜索框**: `#sb_form_q`
- **常用入口链接**:
  - [图片](https://cn.bing.com/images?FORM=Z9LH)
  - [视频](https://cn.bing.com/videos?FORM=Z9LH1)
  - [翻译](https://cn.bing.com/search?q=%E5%BF%85%E5%BA%94%E7%BF%BB%E8%AF%91&FORM=TTAHP1)
  - [地图](https://cn.bing.com/maps?FORM=Z9LH2)
  - [学术](https://cn.bing.com/academic?FORM=Z9LHS3)
