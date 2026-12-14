---
name: bilibili
description: Search videos, inspect video metadata/chapters/comments, and browse UP-owner spaces or rankings on Bilibili (bilibili.com) via Browseokay.
domains: ["www.bilibili.com", "bilibili.com", "search.bilibili.com"]
permissions: ["read"]
auth: "optional"
antiBot: "strict"
lastVerifiedAt: "2026-12-14"
whenToUse: Use whenever the user opens, references, or asks to search or inspect videos, rankings, or creators on Bilibili.
---

# Bilibili Browser Skill

Read-only search, ranking, and video info patterns for `bilibili.com` inside `browseokay nodejs`.

## Core URLs
- Home / Popular: `https://www.bilibili.com/v/popular/all`
- Search: `https://search.bilibili.com/all?keyword=<encoded>`
- Video detail: `https://www.bilibili.com/video/<bvid>`

## Safety & Auth Rules
- Read-only browsing and extraction run autonomously.
- Liking, coin-giving, commenting, subscribing, or posting弹幕 require explicit user confirmation and login; call `await task.handOff()` if signed out.
- See [references/search-and-video.md](references/search-and-video.md) for DOM extraction patterns.
