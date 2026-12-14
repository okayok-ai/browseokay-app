# BOSS直聘 Job Search & Action Safety Reference

Because `/web/geek/jobs` and job detail interactions are gated behind login/security verification when unauthenticated, always run job search and JD inspection **after** a verified login session and rely on live `page.snapshot()` refs.

## 1. Resume Control After User Login

Once the user confirms they signed in or completed verification in Browseokay:

```js
const task = await takeOverTaskSpace("zhipin-check");
const page = task.userPage();
console.log(await page.snapshot());
```

## 2. Searching Positions Safely

Prefer entering keywords via the verified home search bar (`input.ipt-search[name="query"]` + `button.btn-search[ka="search_box_index"]`) or navigating once control returns from login:

1. Fill the search input and submit:
   ```js
   await page.fill('input.ipt-search[name="query"]', "{{keyword}}", {
     label: "search job keyword on zhipin",
   });
   await page.click('button.btn-search[ka="search_box_index"]', {
     label: "submit job search on zhipin",
   });
   await page.waitForTimeout(2000);
   ```
2. Check for `/web/user` or `_security_check` immediately. If triggered, call `await task.handOff()`.
3. Take `await page.snapshot()` (and `page.snapshot({ scope: "full_page" })` if needed) to read the current job list, salary/city/experience filter buttons, and detail links using **fresh `@ref`s or visible `loc=role:` / text anchors** rather than brittle class names.

## 3. Reading Job Details & Comparing Offers

- Open only the specific positions requested (one at a time or sequentially in the same `Page`), capture `await page.snapshot()`, and summarize:
  - Position title & salary range
  - City / district & experience / education requirement
  - Core JD responsibilities & requirements
  - Company name, stage/size, and work address

## 4. Guarded Outbound Actions (`立即沟通` / `消息` / `简历`)

- **Never click** `立即沟通`, send a greeting message, or alter resume attachments automatically during browsing/comparison.
- Only when the user explicitly selects a job and approves contacting the recruiter:
  1. Confirm you are logged in (`!isBlockedOrLoginGate()`).
  2. Snapshot the detail page, confirm the exact position title and company match the user's request, click the verified snapshot `@ref` for `立即沟通`, and show the resulting dialog/chat state back to the user before sending custom messages unless the user explicitly provided the exact message to send.
