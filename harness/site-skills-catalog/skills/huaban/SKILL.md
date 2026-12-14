---
name: huaban
description: "花瓣设计素材灵感画板浏览与视觉关键词搜索。"
domains: ["huaban.com"]
permissions: ["read"]
auth: "none"
antiBot: "none"
lastVerifiedAt: "2026-12-14"
whenToUse: "当用户打开、引用或请求搜索、读取、总结或操作 花瓣网（huaban.com）时使用。"
---

# 花瓣网 (huaban.com)

- **行业 / 分类**: 设计与金融加密 (Design & Finance) (CN)
- **登录与风控**: `auth=none` · `antiBot=none` · 实测入口 `https://huaban.com/` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- 若遇到偶发登录弹窗或验证码校验，立即调用 `await task.handOff()` 交给用户完成，切勿绕过。

## 2. 推荐浏览与提取模式

### 交互与快照模式

> 若 `<browser_context>` 显示当前标签页已在本网站（`id=<spaceId>`）且用户未指定，请先用 `ask_user_question` 确认在当前页（`claimTaskSpace(<spaceId>)`）还是新开空间（`taskSpace(...)`）。

```bash
browseokay nodejs <<'EOF'
// 若在当前页继续操作，改用: const task = await claimTaskSpace(<spaceId>); const page = task.userPage();
const task = await taskSpace("huaban-browse");
const page = task.page("p1");
await page.goto("https://huaban.com/");
console.log(await page.snapshot());
EOF
```

## 3. 实测页面锚点与快捷入口

- **URL 直达搜索**: `https://huaban.com/search?q={{query}}`
- **页面搜索框**: `#hb_search_input`
- **常用入口链接**:
  - [国家公祭日](https://huaban.com/search?q=%E5%9B%BD%E5%AE%B6%E5%85%AC%E7%A5%AD%E6%97%A5)
  - [卡通羊](https://huaban.com/search?q=%E5%8D%A1%E9%80%9A%E7%BE%8A)
  - [羊年大吉](https://huaban.com/search?q=%E7%BE%8A%E5%B9%B4%E5%A4%A7%E5%90%89)
  - [车厘子](https://huaban.com/search?q=%E8%BD%A6%E5%8E%98%E5%AD%90)
  - [新年美陈](https://huaban.com/search?q=%E6%96%B0%E5%B9%B4%E7%BE%8E%E9%99%88)
