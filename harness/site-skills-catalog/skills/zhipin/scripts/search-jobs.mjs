const rawSpaceId = params?.spaceId ?? args?.spaceId;
const parsedSpaceId = rawSpaceId !== undefined && rawSpaceId !== '' ? Number.parseInt(String(rawSpaceId), 10) : NaN;
const useExistingSpace = Number.isInteger(parsedSpaceId) && parsedSpaceId > 0;

const keyword = String(params?.keyword ?? args?.keyword ?? '').trim();
const parsedLimit = Number.parseInt(String(params?.limit ?? args?.limit ?? '10'), 10);
const limit = Number.isFinite(parsedLimit) && parsedLimit > 0 ? Math.min(25, parsedLimit) : 10;

const HOME_URL = 'https://www.zhipin.com/?ka=header-home-logo';
const task = useExistingSpace
  ? await claimTaskSpace(parsedSpaceId)
  : await taskSpace('zhipin-jobs');
const page = useExistingSpace ? task.userPage() : task.page('p1');

async function inspectGateAndLogin() {
  return page.evaluate(() => {
    const clean = (s) => (s || '').replace(/\s+/g, ' ').trim();
    const url = location.href;
    const title = clean(document.title);
    const bodyHead = clean(document.body?.innerText || '').slice(0, 800);
    const hasLoginBtn = Boolean(document.querySelector("a.header-login-btn, a[ka='header-login']"));
    const hasSearchInput = Boolean(document.querySelector('input.ipt-search[name="query"]'));
    const gated =
      url.includes('/web/user') ||
      url.includes('_security_check') ||
      /APP扫码登录|验证码登录|安全验证|滑块|请先登录/.test(`${title} ${bodyHead}`);
    return {
      url,
      title,
      city: clean(document.querySelector('.nav-city')?.textContent || ''),
      loggedIn: !hasLoginBtn && !gated,
      gated,
      hasSearchInput,
      bodyHead: bodyHead.slice(0, 300),
    };
  });
}

let handedOff = false;
try {
  const currentUrl = await page.url().catch(() => '');
  const onZhipin = /^https:\/\/([^/]+\.)?zhipin\.com(\/|$)/i.test(String(currentUrl || ''));
  if (!useExistingSpace || !onZhipin) {
    await page.goto(HOME_URL, { timeout: 22000 }).catch((err) => {
      if (!/navigation committed|interactive/i.test(String(err?.message || err))) throw err;
    });
  }

  const initial = await inspectGateAndLogin();
  if (!initial.loggedIn || initial.gated) {
    await task.handOff();
    handedOff = true;
    console.log(
      JSON.stringify(
        {
          ok: false,
          gated: true,
          loggedIn: false,
          handedOff: true,
          spaceId: task.spaceId,
          url: initial.url,
          title: initial.title,
          city: initial.city,
          message: 'Not logged in or security check active; handed off control to user in current Space.',
        },
        null,
        2,
      ),
    );
  } else if (keyword) {
    if (!initial.hasSearchInput) {
      await page.goto(HOME_URL, { timeout: 22000 }).catch((err) => {
        if (!/navigation committed|interactive/i.test(String(err?.message || err))) throw err;
      });
    }
    await page.fill('input.ipt-search[name="query"]', keyword, {
      label: 'fill job keyword on zhipin',
    });
    await page.click('button.btn-search[ka="search_box_index"]', {
      label: 'submit job search on zhipin',
    });
    await page
      .waitForFunction(
        () => {
          const url = location.href;
          const hasCards = document.querySelectorAll('li.job-card-wrapper, .job-card-wrapper, .job-list-box li').length > 0;
          const gated = url.includes('/web/user') || url.includes('_security_check');
          const text = document.body?.innerText || '';
          const settled = !/加载中，请稍候/.test(text);
          return hasCards || gated || (settled && text.length > 200);
        },
        undefined,
        { timeout: 15000 },
      )
      .catch(() => {});

    const after = await inspectGateAndLogin();
    if (after.gated) {
      await task.handOff();
      handedOff = true;
      console.log(
        JSON.stringify(
          {
            ok: false,
            gated: true,
            loggedIn: false,
            handedOff: true,
            spaceId: task.spaceId,
            keyword,
            url: after.url,
            title: after.title,
            message: 'Search hit login/security gate; handed off control to user in current Space.',
          },
          null,
          2,
        ),
      );
    } else {
      const cards = await page.evaluate((max) => {
        const clean = (s) => (s || '').replace(/\s+/g, ' ').trim();
        return Array.from(document.querySelectorAll('li.job-card-wrapper, .job-card-wrapper, .job-list-box li'))
          .slice(0, max)
          .map((el, idx) => {
            const linkEl = el.querySelector('a[href*="/job_detail/"]');
            const rawHref = linkEl?.getAttribute('href') || '';
            return {
              rank: idx + 1,
              name: clean(el.querySelector('.job-name')?.textContent || ''),
              salary: clean(el.querySelector('.salary')?.textContent || ''),
              area: clean(el.querySelector('.job-area')?.textContent || ''),
              tags: Array.from(el.querySelectorAll('.tag-list li'))
                .slice(0, 4)
                .map((t) => clean(t.textContent))
                .filter(Boolean),
              company: clean(el.querySelector('.company-name')?.textContent || ''),
              href: rawHref ? new URL(rawHref, location.origin).href : '',
            };
          })
          .filter((c) => c.name || c.href);
      }, limit);

      console.log(
        JSON.stringify(
          {
            ok: true,
            gated: false,
            loggedIn: true,
            spaceId: task.spaceId,
            keyword,
            url: after.url,
            title: after.title,
            count: cards.length,
            cards,
          },
          null,
          2,
        ),
      );
    }
  } else {
    console.log(
      JSON.stringify(
        {
          ok: true,
          gated: false,
          loggedIn: true,
          spaceId: task.spaceId,
          url: initial.url,
          title: initial.title,
          city: initial.city,
          hasSearchInput: initial.hasSearchInput,
        },
        null,
        2,
      ),
    );
  }
} finally {
  if (!handedOff) {
    await task.finish({ keep: [] }).catch(() => {});
  }
}
