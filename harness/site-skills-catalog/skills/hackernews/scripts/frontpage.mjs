const section = String(params.section || "news").replace(/[^a-z]/gi, "");
const limit = Math.max(1, Math.min(30, Number(params.limit || 15)));
const targetUrl = section === "news" ? "https://news.ycombinator.com/" : `https://news.ycombinator.com/${section}`;

const task = await taskSpace("hn-fast");
const page = task.page("p1");
await page.goto(targetUrl);
const stories = await page.evaluate((max) =>
  [...document.querySelectorAll("tr.athing")].slice(0, max).map((row) => {
    const sub = row.nextElementSibling;
    const titleLink = row.querySelector("span.titleline > a");
    return {
      id: row.id,
      rank: row.querySelector("span.rank")?.textContent?.trim() || "",
      title: titleLink?.textContent?.trim() || "",
      url: titleLink?.getAttribute("href") || "",
      site: row.querySelector("span.sitebit.comhead > a")?.textContent?.trim() || "",
      points: sub?.querySelector("span.score")?.textContent?.trim() || "0 points",
      comments: (sub?.querySelectorAll('a[href^="item?id="]')[1]?.textContent || "").trim(),
    };
  }),
  limit,
);
console.log(JSON.stringify(stories, null, 2));
await task.finish({ keep: [] });
