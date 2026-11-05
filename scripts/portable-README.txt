Browseokay __VERSION__（内部测试 · portable 版）
================================================

为什么是一个文件夹而不是单个 .app？
------------------------------------
这是 Chromium component 构建的产物：浏览器需要的 518 个动态库必须和
Browseokay.app 放在同一个目录里（和编译输出 out/Release 的布局一致）。
请不要只把 Browseokay.app 拖走，否则会启动失败。

安装 / 运行
-----------
1. 把整个「Browseokay」文件夹拖到 /Applications（或任意固定目录）。
   也可以直接从挂载的 DMG 里运行，但拔掉 DMG 后就不能再用了。
2. 首次启动会慢：macOS 会校验这几百个库，可能需要几分钟（实测 2–6 分钟），
   之后每次启动约 2 秒。请不要在首次启动时强退。
3. 没有 Developer ID、未公证，Gatekeeper 可能拦截：
   右键点「Browseokay.app」→ 打开；或执行
   xattr -dr com.apple.quarantine /Applications/Browseokay/Browseokay.app

让 agent 用起来
---------------
- 设置（chrome://settings/system）里打开「允许本机 agent 连接」。
- 终端直接可用内置 CLI（无需装 Node）：
  /Applications/Browseokay/Browseokay.app/Contents/Resources/browseokay-agent/browseokay-browser

已知限制
--------
- 仅 macOS arm64；无自动更新、无公证、无崩溃上报。
- 这是内部测试版，请勿对外分发。
