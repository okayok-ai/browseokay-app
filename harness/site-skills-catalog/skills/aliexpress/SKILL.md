---
name: aliexpress
description: "AliExpress global cross-border marketplace search and product lookup."
domains: ["aliexpress.com","www.aliexpress.com"]
permissions: ["read"]
auth: "none"
antiBot: "strict"
lastVerifiedAt: "2026-12-14"
whenToUse: "Use whenever the user opens, references, or asks to read, search, or operate AliExpress (aliexpress.com)."
---

# AliExpress (aliexpress.com)

- **行业 / 分类**: 电商消费与本地生活 (E-commerce & Local Life) (GLOBAL)
- **登录与风控**: `auth=none` · `antiBot=strict` · 实测入口 `https://www.aliexpress.com///_____tmd_____/punish?x5secdata=xfkF1PDNpOmKCncQROzd7jKUGPesytATLs3X_zLc3RV2JU51YpHkNL5e4lt_OEYzzvn9aMSlBFuWKIRajB9-oHXegGl0q-AdYSXV7pzD9vfTnv5rbXRpaBVfoz-fg0maBhvRcPvIvetTbBJ2kfDYhFqBs-DuTUnj_fYYKZQtgTlhii0FljkDA2G9WmViMY4PjtqAO7mnuqYxqakXfckJMcjBtMbsKn3SE_V0sJpCNh_i8CNCnSYYud_fltrvFMFAZyQ8tRw3rufWNOJyi7hEMRw4sCcMnZHDoXnzo8IajxlLqsaFoo3594TmRutMe6ll9jx5428RwvgQ_sBO0vBTgdUimtwJfORoalzB7rqsdtBxA4yHXCVz5mt57teF_3ZctNvfmZUMrV4SwS7mEJ35or-ZY7hvRI3_a37HW0OQOR-_J9uv0dP1-C0CyafWPA5CGCKicDjO42HIbDF7NaBsAXAXOfo5do-MyeVg1DS4jnLuM0QHvJVpLCLPUtdtuJIB4gvmbIeiAB5fL1y8oUEM8zDZIVY3jolHWItVHHMfB6ceOOYi5YPf3Ok-UXJCyToDqpHmmyF-AynnFnJG7x0vbnuEB5RCoIS3CED8Ckn1C8zWJdlL-TEG81b9nM0L8GKqiA0NOwzp9wHG1wyeCxkzDFr7x8xVwTJ8IOP-tPpCsNTLH1POqW96sxej4VODmukf_9jMbCk9F06RAgLpQ2bRi9xnbNghzubxpSpJJBB_GbOnF-16eZK1Y3iPBC2pyD2uHEZxWlNStjE3yFip87k6pD2ITZpVKv7neWnhIIY6JKFAQ5UHRLoZEfx4-7rA8zpfB4__bx__www.aliexpress.com%2f&x5step=1` (`waf_or_captcha`)

## 1. 认证与合规边界

- **探测实况 (`waf_or_captcha`)**: 该站对无状态自动化访问触发了风控/人机校验（`验证码拦截`）。
- **严格禁止绕过**: 不得尝试点击滑块、破解 Turnstile/CAPTCHA 或模拟验证。
- 若用户浏览器当前已打开并通过验证的标签页：优先直接运行 `browseokay read` 读取当前页面内容；否则打开入口页并调用 `await task.handOff()` 请用户手动完成验证后再继续。

## 2. 推荐浏览与提取模式

### 交互与快照模式

> 若 `<browser_context>` 显示当前标签页已在本网站（`id=<spaceId>`）且用户未指定，请先用 `ask_user_question` 确认在当前页（`claimTaskSpace(<spaceId>)`）还是新开空间（`taskSpace(...)`）。

```bash
browseokay nodejs <<'EOF'
// 若在当前页继续操作，改用: const task = await claimTaskSpace(<spaceId>); const page = task.userPage();
const task = await taskSpace("aliexpress-browse");
const page = task.page("p1");
await page.goto("https://www.aliexpress.com///_____tmd_____/punish?x5secdata=xfkF1PDNpOmKCncQROzd7jKUGPesytATLs3X_zLc3RV2JU51YpHkNL5e4lt_OEYzzvn9aMSlBFuWKIRajB9-oHXegGl0q-AdYSXV7pzD9vfTnv5rbXRpaBVfoz-fg0maBhvRcPvIvetTbBJ2kfDYhFqBs-DuTUnj_fYYKZQtgTlhii0FljkDA2G9WmViMY4PjtqAO7mnuqYxqakXfckJMcjBtMbsKn3SE_V0sJpCNh_i8CNCnSYYud_fltrvFMFAZyQ8tRw3rufWNOJyi7hEMRw4sCcMnZHDoXnzo8IajxlLqsaFoo3594TmRutMe6ll9jx5428RwvgQ_sBO0vBTgdUimtwJfORoalzB7rqsdtBxA4yHXCVz5mt57teF_3ZctNvfmZUMrV4SwS7mEJ35or-ZY7hvRI3_a37HW0OQOR-_J9uv0dP1-C0CyafWPA5CGCKicDjO42HIbDF7NaBsAXAXOfo5do-MyeVg1DS4jnLuM0QHvJVpLCLPUtdtuJIB4gvmbIeiAB5fL1y8oUEM8zDZIVY3jolHWItVHHMfB6ceOOYi5YPf3Ok-UXJCyToDqpHmmyF-AynnFnJG7x0vbnuEB5RCoIS3CED8Ckn1C8zWJdlL-TEG81b9nM0L8GKqiA0NOwzp9wHG1wyeCxkzDFr7x8xVwTJ8IOP-tPpCsNTLH1POqW96sxej4VODmukf_9jMbCk9F06RAgLpQ2bRi9xnbNghzubxpSpJJBB_GbOnF-16eZK1Y3iPBC2pyD2uHEZxWlNStjE3yFip87k6pD2ITZpVKv7neWnhIIY6JKFAQ5UHRLoZEfx4-7rA8zpfB4__bx__www.aliexpress.com%2f&x5step=1");
console.log(await page.snapshot());
EOF
```
