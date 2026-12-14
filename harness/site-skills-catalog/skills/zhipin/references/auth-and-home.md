# BOSS直聘 Home & Auth Reference

Live-verified selectors and navigation structure on `https://www.zhipin.com/?ka=header-home-logo`.

## 1. Verified Home Selectors

- **City switcher**: `.nav-city` (e.g. `北京[切换]`; home redirects to city path such as `https://www.zhipin.com/beijing/?ka=header-home-logo`)
- **Login check**:
  - Guest state shows `a.header-login-btn` / `a[ka="header-login"]` linking to `https://www.zhipin.com/web/user/`
  - Signed-in pages do not show `.header-login-btn`
- **Search bar**:
  - Input: `input.ipt-search[name="query"]` (`placeholder="搜索职位、公司"`)
  - Submit button: `button.btn-search[ka="search_box_index"]`
- **Primary header navigation**:
  - Home: `a[ka="header-home"]`
  - Jobs: `a[ka="header-jobs"]` (`https://www.zhipin.com/web/geek/jobs`)
  - Companies: `a[ka="header_brand"]` (`https://www.zhipin.com/gongsi/`)
  - Campus: `a[ka="tab_school_recruit_click"]` (`https://www.zhipin.com/school/`)
  - Returnee / Overseas: `a[ka="tab_overseas_click"]` (`https://www.zhipin.com/returnee_jobs/`), `a[ka="header-overseas"]` (`https://www.zhipin.com/overseas/`)
  - Job seeker / Recruiter entry: `a[ka="header-geek"]`, `a[ka="header-boss"]`
- **Public Home Discovery Links**:
  - Hot search links: `.hot-search a` (e.g. `/c101010100/?query=Python...`)
  - Category links: `.job-menu a, .menu-sub a` (e.g. `/c101010100-p100101/`)

## 2. Detecting Login or Security Check Redirects

Always verify after `goto()` that BOSS直聘 did not redirect to the passport/security gate:

```js
function isBlockedOrLoginGate() {
  const url = location.href;
  const text = (document.body?.innerText || "").slice(0, 600);
  return (
    url.includes("/web/user") ||
    url.includes("_security_check") ||
    /APP扫码登录|验证码登录|安全验证|验证码|滑块/.test(document.title + " " + text)
  );
}
```

If `isBlockedOrLoginGate()` returns `true`:
1. Call `await task.handOff()`.
2. Stop the round immediately without retrying or looping.
3. Ask the user to log in (APP 扫码 / 短信验证码 / 微信) or clear verification in Browseokay, then continue once the user confirms.
