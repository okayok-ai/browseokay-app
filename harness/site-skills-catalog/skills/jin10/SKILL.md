---
name: jin10
description: "金十数据 7x24 小时全球宏观财经快讯与市场日历读取。"
domains: ["jin10.com","www.jin10.com"]
permissions: ["read"]
auth: "none"
antiBot: "none"
lastVerifiedAt: "2026-12-14"
whenToUse: "当用户打开、引用或请求搜索、读取、总结或操作 金十数据（jin10.com）时使用。"
---

# 金十数据 (jin10.com)

- **行业 / 分类**: 设计与金融加密 (Design & Finance) (CN)
- **登录与风控**: `auth=none` · `antiBot=none` · 实测入口 `https://www.jin10.com/` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- 若遇到偶发登录弹窗或验证码校验，立即调用 `await task.handOff()` 交给用户完成，切勿绕过。

## 2. 推荐浏览与提取模式

### 交互与快照模式

> 若 `<browser_context>` 显示当前标签页已在本网站（`id=<spaceId>`）且用户未指定，请先用 `ask_user_question` 确认在当前页（`claimTaskSpace(<spaceId>)`）还是新开空间（`taskSpace(...)`）。

```bash
browseokay nodejs <<'EOF'
// 若在当前页继续操作，改用: const task = await claimTaskSpace(<spaceId>); const page = task.userPage();
const task = await taskSpace("jin10-browse");
const page = task.page("p1");
await page.goto("https://www.jin10.com/");
console.log(await page.snapshot());
EOF
```

## 3. 实测页面锚点与快捷入口

- **页面搜索框**: `input[type="text"]`
- **常用入口链接**:
  - [广告](https://www.jin10.com/activities/2026/12/vip_double12/index.html?p=main&d=j_index_below_topnav&f=image)
  - [查看更多](https://topic17z2k407.jin10.com/topic/jin10_important_news.html?from=web_homepage)
  - [VIP战争扰乱供应、库存缺口与新增产能并存，明年油市前景仍不明朗](https://www.jin10.com/#)
  - [（新华社）](https://baijiahao.baidu.com/s?id=1884464172838039910)
  - [（CCTV国际时讯）](https://m.weibo.cn/detail/5375758541261253)
