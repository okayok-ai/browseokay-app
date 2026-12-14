# Bilibili Search & Video Extraction

Use `await page.goto(url)` followed by `await page.waitForTimeout(1200)` and `await page.snapshot()` (or `page.evaluate()`) to read search cards (`.bili-video-card`) or video header (`h1.video-title`, `.video-desc-container`).
