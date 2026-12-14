---
name: booking
description: "Hotel and accommodation search on Booking.com with challenge-gate handoff."
domains: ["booking.com","www.booking.com"]
permissions: ["read","write"]
auth: "optional"
antiBot: "strict"
lastVerifiedAt: "2026-12-14"
whenToUse: "Use whenever the user opens, references, or asks to read, search, or operate Booking.com (booking.com)."
---

# Booking.com (booking.com)

- **行业 / 分类**: 出行、地图与旅游 (Travel & Maps) (GLOBAL)
- **登录与风控**: `auth=optional` · `antiBot=strict` · 实测入口 `https://www.booking.com/index.zh-cn.html?aid=304142&label=mkt123sc-31b4fd9a-dc62-4a41-9529-a66d1d65ffc0` (`none`)

## 1. 认证与合规边界

- **当前页面直读优先**: 若用户已在浏览器中打开目标页面并要求总结/提取，优先执行 `browseokay read`（免开新标签页、速度最快）。
- **写操作与风控边界**: 涉及发布、评论、收藏、下单、发消息等写操作，必须确认用户明确授权；若出现登录墙、滑块或人机校验，立即调用 `await task.handOff()` 交给用户处理。

## 2. 推荐浏览与提取模式

### Fast Path 脚本（已实测通过）

```bash
browseokay nodejs --file "scripts/extract.mjs" --arg limit=10
```

- 验证选择器: `main ul li a[href]`（实测首页提取 6 条记录）。
- 若页面动态改版或脚本返回 `gated: true`，自动退回 `browseokay read` / `page.snapshot()` + `task.handOff()`。

## 3. 实测页面锚点与快捷入口

- **常用入口链接**:
  - [上线我的住宿](https://join.booking.com/?label=mkt123sc-31b4fd9a-dc62-4a41-9529-a66d1d65ffc0&aid=304142&lang=zh-cn&sid=781c1967253ea6a171fbc767393e780d&utm_medium=frontend&utm_source=topbar)
  - [注册](https://account.booking.com/auth/oauth2?client_id=vO1Kblk7xX9tUn2cpZLS&redirect_uri=https%3A%2F%2Fsecure.booking.com%2Flogin.html%3Fop%3Doauth_return&response_type=code&lang=zh-cn&aid=304142&bkng_action=index&prompt=signin&state=UoICvGPFEvWVYRWOAf2VYvcJPShM2hmMiEOGGuA_mShULrAWe1qGJmHifFIjVbdCbYJhd6n-cpD37gismHd3A3iIIA2VaZikev86rVEnT0aEUYv1lOsEgJjUYxalQrxWqDtRsZMhhTy4L1r3reHnoThCs-k8TsiKkdtv4bnNW1lN9NNpOpM1WNspfqUWx7YyNYLDJubvrs5u6UIHx7LJgLUExFSkDOYKzLJmcFjywj6arxgrq3X7esXm0L9yX1aB0WpksgEWcpSYPStTSelgfC7h8KHoHe5U4nhPRYzwXSwT2-l8W-CUDNwhmc1HeipSF0spgg-NUg_LuMf1x3Va0dyYk962*eyJpZCI6InRyYXZlbGxlcl9oZWFkZXIifQ%3D%3D)
  - [登录](https://account.booking.com/auth/oauth2?client_id=vO1Kblk7xX9tUn2cpZLS&redirect_uri=https%3A%2F%2Fsecure.booking.com%2Flogin.html%3Fop%3Doauth_return&response_type=code&lang=zh-cn&aid=304142&bkng_action=index&prompt=signin&state=UoICvGPFEvWVYRWOAf2VYvcJPShM2hmMiEOGGuA_mShULrAWe1qGJmHifFIjVbdCbYJhd6n-cpD37gismHd3A3iIIA2VaZikev86rVEnT0aEUYv1lOsEgJjUYxalQrxWqDtRsZMhhTy4L1r3reHnoThCs-k8TsiKkdtv4bnNW1lN9NNpOpM1WNspfqUWx7YyNYLDJubvrs5u6UIHx7LJgLUExFSkDOYKzLJmcFjywj6arxgrq3X7esXm0L9yX1aB0WpksgEWcpSYPStTSelgfC7h8KHoHe5U4nhPRYzwXSwT2-l8W-CUDNwhmc1HeipSF0spgg-NUg_LuMf1x3Va0dyYk962*eyJpZCI6InRyYXZlbGxlcl9oZWFkZXIifQ%3D%3D)
  - [住宿](https://www.booking.com/index.zh-cn.html?label=mkt123sc-31b4fd9a-dc62-4a41-9529-a66d1d65ffc0&aid=304142&selected_currency=USD&sid=781c1967253ea6a171fbc767393e780d)
  - [机票](https://booking.com/pxgo?token=UmFuZG9tSVYkc2RlIyh9YWDUtbaQciWiGSaepgbtV2hJDVTWCoOTdEkjC3BAJNPxC7JMyA9Md0xwDdG4wdLVVsW81nUiyIi_U5WJ4oMsCyT0IFN49dJvF35e3L8uIEAf2jZQWT8hcIdek9lnxe47-D2vBL1jzwrcIp6bz_r1kttmpyNLMhdd5txvCIUmuSqx12mvwWK7vmNQcg2IdNk5z6H1hJPwFFvPA9jc1FXcYwE7qJ_6d__SPwZb7vRvCgPZSTyazODTl9guZNGCxxgBSbgEdy9Nzcx0Zu27ZhiSX05WVldjBbqZe_NhlqpYz5JeSuK-P2WtZL3oIZyZDrXLqQ5bNixkr49uZYDuEM7IJdtfDZSJZkZ2lln-4Me3azkL&lang=zh-cn&aid=304142&label=mkt123sc-31b4fd9a-dc62-4a41-9529-a66d1d65ffc0&url=https%3A%2F%2Fbooking.kayak.com%2Fin%3Fsid%3D781c1967253ea6a171fbc767393e780d%26mc%3DUSD%26bdclc%3Dzh-cn%26p%3Dsearchbox_link%26a%3Dbdc%252Fsearchbox)
