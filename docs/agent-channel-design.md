# Browseokay Agent 通道设计（阶段 1）

> 状态：设计稿，未写任何 Chromium 代码。基线：Chromium 157.0.8086.0，agent 端 okayok-ai/browseokay-agent（= citrolabs/ego-lite 4cf7935，v2.1.0）。
> 参考：本机 ego lite 0.6.0.12 的只读观察（包结构、Info.plist、进程、`strings`/`otool`/`lsof`），未反编译、未拷贝代码。
> 写于 2026-10-19（北京时间）。

---

## 0. 先回答：Browseokay 值不值得做

坦率结论：**照现在的设想（完整自维护一个 Chromium 分支、复刻 ego lite）不值得；缩小范围、带止损点地做，可以。** 理由如下。

### 0.1 真实差异化有多少

| 现成方案 | 已经能做到的 | 我们自建分支多出来的 |
|---|---|---|
| ego lite（免费，同一套 MIT SDK） | Space、共享登录态、原生快照、人机交接、Node 内置 | 几乎为零。我们用的就是它的 SDK，功能是它的子集，进度还落后它几个月 |
| BrowserOS（开源 Chromium 分支） | 内置 agent + MCP server，本地模型 | 我们没有用户、没有社区；它开源，可以直接拿来改 |
| Playwright MCP / Chrome DevTools MCP | 可访问性树快照、CDP 操作；DevTools MCP 的 `--autoConnect` 能连用户正在用的 Chrome | 它们没有 Space 隔离和人机交接 UI，这一点我们强 |
| Browserbase/Stagehand、browser-use | 云端浏览器池、并发、反检测，适合批量任务 | 它们不在用户本机、不用用户自己的登录态；我们是本地 |
| Comet、Gemini in Chrome、Opera Neon、Dia、Fellou | 消费级 AI 浏览器，自带模型和 agent | 我们不做模型；Neon 已经免费开放 MCP/CLI 给外部 agent，正面撞车 |

真正只有"自己的浏览器"才能做的事很少，主要是这四件：
1. 没有 `chrome.debugger` 的"正在调试"横条，也不用开远程调试端口；
2. 权限弹窗、文件选择器、登录这类时刻能在浏览器内核里拦截并转交给人；
3. agent 窗口在后台跑、不抢焦点（ego 至今有弹窗抢前台的 bug，见其 `repro-popup-foreground.sh`）；
4. 内核级能力：原生快照（`AnnotatedPageContent`）、把 WebMCP 工具直接暴露给 agent。

这些有价值，但不足以单独撑起一个产品。**差异化必须来自 agent 端和体验，浏览器只是载体。**

### 0.2 维护成本（一个人）

- **Chromium 升级：** 每 4 周一个大版本，每周左右一次安全更新。不跟就是带着已知漏洞的浏览器装着用户全部登录态，这是最大的风险。每次大版本 rebase patch，再加 MacBook Air 上 6–8 小时全量编译（还要跟着换 Xcode/SDK）。保守估计每月 2–4 个工作日，只是为了"不落后"。
- **签名与分发：** Apple Developer（99 美元/年）、Developer ID 签名、公证、Sparkle 自动更新、崩溃收集。Node 运行时也要一起签名（需要 JIT entitlement）。
- **安全：** 浏览器通道等价于"本机任意同用户进程可以操控你已登录的网站"，设计不好就是后门（见 §6）。
- **精力：** BrowserOS、ego 都是多人团队全职。一个人能长期维持的 patch 量大概在几十个文件以内。

### 0.3 更轻的路线，各能做什么

| 路线 | 能做到 | 做不到 |
|---|---|---|
| **只做 agent SDK，接 ego lite** | 零浏览器维护；SDK/skills 完全复用；今天就能跑 | 受制于闭源 ego（API、bug、商业条款）；没有自有产品 |
| **Chrome 扩展 + Native Messaging + SDK 适配层** | 用户自己的 Chrome 和登录态；`chrome.debugger` 拿到每个标签页的完整 CDP；Tab Group 当 Space；能做侧边栏 UI；Chrome 自己负责安全更新 | 顶部"已开始调试此浏览器"横条去不掉；权限弹窗只能检测不能接管；后台窗口仍会抢焦点；不能做原生快照（只能用 CDP 的 AX 树）；上架商店审核 `debugger` 权限 |
| **直连 CDP（远程调试端口 / `--autoConnect`）** | 最简单，Playwright/DevTools MCP 都是这条 | Chrome 136 起默认 profile 不能开远程调试端口，登录态要另想办法；用户要手动开开关；没有 Space 隔离和交接 UI |
| **自建 Chromium 分支（当前）** | 上面四项独有能力 | 成本见 0.2 |

**扩展路线能覆盖 ego API 的约 80%**：`globalThis.ego` 由一个 Native Messaging host 实现，CDP 走 `chrome.debugger`，Space 用 Tab Group。缺的是横条、权限接管、抢焦点、原生快照。

### 0.4 市场与变现

- 消费级 AI 浏览器免费是常态（Comet、Neon 免费版、Gemini in Chrome、ego lite）。单卖浏览器基本收不到钱。
- 能收钱的地方都在浏览器外面：云端执行和并发（Browserbase、browser-use Cloud）、团队和企业管控（Edge Copilot 模式）、模型额度（Neon、Fellou 按月订阅）。
- 现实的切入点是"给开发者和重度 agent 用户的本地 agent 浏览器"。这个圈子小，而且 ego、Neon、BrowserOS 已经在里面。

### 0.5 结论与建议：缩小范围做

1. **浏览器只做 ego 做不到、扩展也做不到的部分**：agent 通道 + Space + 交接 + 后台不抢焦点。UI 尽量用 WebUI，patch 控制在 30 个文件以内。不做数据导入、不做竖向标签栏、不做自家 AI 面板。
2. **接口完全沿用 ego**：SDK、skills、E2E 原样复用，不分叉 agent 端（§8 说明理由）。
3. **止损点：** M1（导航+键盘 E2E 跑通）做完后，如果 Chromium 升级一次超过 3 个工作日，或者说不出比 ego 强的一个具体卖点，就转扩展路线：把已写的 SDK 适配层搬到 Native Messaging host 上，投入基本不浪费。
4. **差异化押在**：多 agent 真并发（§8.2）、WebMCP 原生暴露（§10）、对话框/交接比 ego 更可靠（§7）。这三项都是 ego 文档里自己承认还没做好的。

---

## 1. 浏览器必须实现的接口清单（`globalThis.ego`）

来源：`docs/native-bindings-api.md`、`docs/native-sdk-lifecycle-requirement.md`、`docs/native-snapshot-ref-requirement.md`、`docs/native-javascript-dialog-requirement.md`、`package/ego-browser/src/*`、`scripts/real-browser-e2e/*`。

### 1.1 通用约定
- 异步方法返回 Promise，结果来自浏览器侧 `base::Value` 转 JS。
- **参数错误**：同步抛 `TypeError`，并设置 `error_code = 'EGO_INVALID_ARGUMENT'`（包括多传参数的情况）。
- **业务错误**：大部分 resolve `{ error, error_code }`；`snapshot()` 例外，它 reject 一个带 `error_code` 的 `Error`。
- **任务作用域**：`useTaskSpace(id)` 只在本进程里记住选中哪个 Space（同步、不校验）。
- **交给用户控制时被拦截的方法**：`createTab`、`listTabs`、`snapshot`、`closeTaskSpace`、`completeTaskSpace`、`animationHighlightMouseToPosition`、`setAgentTaskState`、`sendCDPMessage`。返回 `EGO_TASK_SPACE_USER_IN_CONTROL`，`error` 字段放原因 key：`notifications location camera microphone pan_tilt_zoom_microphone midi bluetooth usb serial hid protocol_handler manual_takeover`。
- 所有回调都要先回到 Node 事件循环再调用 JS。

### 1.2 错误码（16 个，全部要实现）
`EGO_BROWSER_UNAVAILABLE EGO_CDP_CHANNEL_UNAVAILABLE EGO_CDP_SEND_FAILED EGO_INVALID_ARGUMENT EGO_INVALID_RESULT_PAYLOAD EGO_OPERATION_FAILED EGO_PROFILE_NOT_FOUND EGO_RESULT_CONVERSION_FAILED EGO_SNAPSHOT_FAILED EGO_TASK_HOST_DISCONNECTED EGO_TASK_SPACE_INACTIVE EGO_TASK_SPACE_NOT_FOUND EGO_TASK_SPACE_NOT_SELECTED EGO_TASK_SPACE_UNAVAILABLE EGO_TASK_SPACE_USER_IN_CONTROL EGO_WEB_CONTENTS_UNAVAILABLE`
（ego 的 CLI 里还出现了 `EGO_TASK_SPACE_NAME_IN_USE`：Space 名字和用户的 Space 重名时返回。我们也实现。）

### 1.3 方法

| 方法 | 参数 | 返回 | 主要错误 |
|---|---|---|---|
| `getBrowserVersion()` | 无 | `{currentVersion, updateAvailable}` | — |
| `useTaskSpace(id)` | `id:number` | 同步返回 `id` | TypeError |
| `listProfiles()` | 无 | `{profiles:[{id,name,isDefault}]}` | TypeError |
| `listTaskSpaces()` | 无 | `{taskSpaces:[{id,taskId,name,createdBy,ownership,profileId?,profileName?,recentTabTitles}]}` | TypeError |
| `createTaskSpace(name, profileId?)` | `name` 非空；`profileId` 可省、可为 `''`、可为 `'default'` | `{id,taskId,name}` | `EGO_PROFILE_NOT_FOUND`、`EGO_BROWSER_UNAVAILABLE`、`EGO_TASK_SPACE_NAME_IN_USE` |
| `claimTaskSpace(id, name?)` | | `{id,taskId,name}`（保留 id、标签页、profile） | `EGO_TASK_SPACE_NOT_FOUND`（消息为 `Task space not found: <id>`） |
| `closeTaskSpace()` | 无 | `"<id> task space closed."` | NOT_SELECTED / NOT_FOUND / USER_IN_CONTROL |
| `completeTaskSpace()` | 无 | `"<id> task space completed."`，Space 保留，ownership 变为 `user` | 同上 |
| `handOffTaskSpace()` | 无 | `"<id> has been handed off to the user."` | — |
| `takeOverTaskSpace()` | 无 | `"<id> has been taken over by the agent."` | — |
| `setAgentTaskState(state)` | `string` | `"<id> state updated."` | USER_IN_CONTROL |
| `createTab(url)` | `string` | 标签页描述，至少含 `targetId` | USER_IN_CONTROL |
| `listTabs()` | 无 | `{tabs:[{index,targetId,url,title,active}]}` | USER_IN_CONTROL |
| `snapshot(opts?)` | `scope: full_page\|only_within_viewport\|subtree`，`root`，`includeActionMarks`，`interactiveOnly`，`includeStableLocator`，`maxResultLength` | `{content, refs:[{refId?,backendNodeId,frameId?,role,name,loc?}]}` | reject：`EGO_SNAPSHOT_FAILED` / `EGO_WEB_CONTENTS_UNAVAILABLE` 等 |
| `animationHighlightMouseToPosition(x,y)` | number | `"<id> mouse highlight shown."` | USER_IN_CONTROL |
| `sendCDPMessage(json)` | `string` | `undefined`；发送失败时调用 `onSendCDPMessageError(msg, code)` | TypeError（`EGO_INVALID_ARGUMENT` / `EGO_CDP_CHANNEL_UNAVAILABLE`） |
| `onCDPMessage` | 属性，赋函数即注册；赋非函数即清空 | | |
| `onSendCDPMessageError` | 同上 | | |

### 1.4 宿主生命周期
- 销毁 Node 上下文前要 `await` SDK 导出的 `disposeEgoSdk()`。
- 脚本有语法错误时，报告行号、列号和出错的那一行源码。
- CLI 形式：`<cli> nodejs --sdk-path <index.js>`，脚本从 stdin 传入（heredoc），也支持 `-e`。另有 `<cli> skill --sdk-path`。E2E 用环境变量 `EGO_BROWSER_REAL_E2E_CLI` 指定 CLI 路径。

### 1.5 CDP 面（SDK 实际发送的方法，从源码统计）
- 浏览器级：`Target.getTargets / attachToTarget(flatten) / setAutoAttach / setDiscoverTargets / closeTarget / activateTarget / getTargetInfo`，`Browser.getVersion / cancelDownload / setDownloadBehavior`。
- 会话级：`Runtime.* / DOM.* / Input.* / Page.* / Network.* / Accessibility.getFullAXTree / Emulation.*`，还有 `Page.handleJavaScriptDialog`、`DOM.setFileInputFiles`、`Page.setInterceptFileChooserDialog`。
- 原生要求（文档写明）：对话框事件要转发；对话框打开时仍要接受 `handleJavaScriptDialog`；**本次调用退出时对话框要保持打开，下一次 attach 时补发对话框事件**。

---

## 2. ego lite 的实现方式（只读观察 + 开源资料）

| 观察 | 证据 |
|---|---|
| `Helpers/ego-browser` 是 2 MB 的原生 CLI，不含 Node，只是 Mojo 客户端 | `otool -L` 只链接系统框架；`strings` 里有 `ego/components/ego_cli/ego_cli_main.cc`、`nodejs_repl_session.cc`、`named_mojo_ipc_server`、`ego.mojom.EgoCliBootstrap/EgoCliBridge`、`bootstrap_look_up`，以及报错 `Failed to connect to ego_cli bootstrap` |
| 通道是 macOS mach bootstrap 上的命名 Mojo 通道 | `named_platform_channel_mac.cc`；文档提示"在 agent 沙箱里连不上，需要 Full Access" |
| Node 编进 253 MB 的 `ego Framework`，跑在一个**不开沙箱的 utility 进程**里 | 进程 `ego Helper (Node) --type=utility --utility-sub-type=ego.mojom.ChatService --service-sandbox-type=none`；框架里有 `node::` 符号 |
| 浏览器侧模块 | `ego/browser/cli/ego_cli_bridge_host.cc`、`ego_cli_service_host.cc`、`chat_service/chat_service_manager.cc`、`agent/ego_agent_browser_mode_manager.cc`、`ui/mainland/agent_control_ui.cc`、`ui/views/frame/agent_task_overlay_view.cc`、`agent_mouse_layer_view.cc`、`task_status_ring_view.cc`、`space_restore_service.cc` |
| 开机常驻、开着 Sentry 崩溃上报和 UMA | 启动参数 `--startup-ego-browser-service`；crashpad 指向 sentry.io；`ego_uma_metrics_log_uploader.cc` |
| 关掉了 Chrome 的 Glic、AIM 等功能 | `--disable-features=AimEnabled,Glic,...` |

**调用链**：`ego-browser nodejs` → mach 命名通道 → 浏览器进程里的 `EgoCliBridgeHost` → 拉起 Node utility 进程 → 脚本在里面执行，`globalThis.ego` 是 C++ 绑定 → 浏览器侧的 `NodeClient` 执行命令或转发 CDP。

### 优点
- 不开 TCP 端口，不出现调试横条，CDP 只能碰到 Space 里的标签页。
- Node 内置，用户不用自己装。
- 接口简洁，CDP 透传，SDK 想加功能基本不用改浏览器。

### 弊端
- **安全：** Node 进程没有沙箱。任何同用户进程都能连 bootstrap 跑任意脚本、操作已登录网站（这和远程调试端口的威胁等级相当，只是多了 Space 这一层）。没看到用户确认或连接指示。
- **并发：** "选中哪个 Space"是**进程级全局状态**，SDK 不得不用 `NativeOperationGate` 把所有原生调用串行排队（见 `native-gate.ts` 的注释）。同一进程里的多个 agent 实际上是排队执行的。
- **可维护性：** 把 libnode 编进 Chromium，等于同时维护 Chromium 和 Node（类似 Electron 的负担），每次升级两边都要对齐 V8。
- **对上游的依赖：** 自建了 mainland、island、竖向标签栏等大量 views UI，改动面大，跟上游很难。
- **可靠性：** 文档自己承认，0.5.2.2 版调用退出后对话框会丢，或者 Space 被错误地转给用户；`beforeunload` 没实现；iframe 里的 ref 缺失；稳定 locator 会出错。
- **反检测：** 本质是 CDP 驱动（`Input.dispatch*`、`Runtime.evaluate`），会留下 CDP 的痕迹；但它是真实 profile、真实指纹，比云端无头浏览器好很多。
- **隐私：** 默认开着 Sentry 和 UMA。

---

## 3. 业界方案对比（2025–2026）

| 方案 | 架构 | 感知方式 | 登录态 | 人机交接 | 弊端 |
|---|---|---|---|---|---|
| [BrowserOS](https://github.com/browseros-ai/BrowserOS) | Chromium 分支 + 内置 agent + MCP server | DOM/AX + 截图 | 本机 profile | 有限 | 跟上游的负担同我们；agent 和浏览器绑在一起 |
| [Playwright MCP](https://github.com/microsoft/playwright-mcp) | 外部进程，走 CDP/扩展 | 可访问性树快照 | 默认独立 profile，可用扩展接入 | 无 | 无 Space、无交接 |
| [Chrome DevTools MCP](https://github.com/ChromeDevTools/chrome-devtools-mcp) | Puppeteer/CDP，`--autoConnect` 连正在运行的 Chrome | 快照 + 性能 trace | 可以用用户的 profile | 无 | 面向调试；能碰到整个 profile 的所有窗口 |
| [Browserbase / Stagehand](https://www.browserbase.com/) | 云端浏览器池 + 基于 CDP 的 SDK | AX + LLM 定位 | 云端 context | 有 live view | 不在本机，没有用户真实登录态 |
| [browser-use](https://browser-use.com/posts/best-mcp-servers-for-browser-automation) | Python/CDP + 云 | DOM 索引 + 截图 | 本地或云 | 弱 | 同上 |
| [Gemini in Chrome / WebMCP](https://developer.chrome.com/docs/ai/webmcp) | 内核内置（`chrome/browser/actor`、Glic） | `AnnotatedPageContent` + WebMCP | 原生 | 有确认步骤 | 闭环在 Google 生态，不开放给外部 agent |
| Perplexity Comet | Chromium 分支 + 云端 agent | DOM + 截图 | 原生 | 有 | Brave 公开过它的间接 prompt injection 问题（[Brave 博客](https://brave.com/blog/comet-prompt-injection/)） |
| ChatGPT Atlas | 自家 Chromium 外壳 | 截图 + DOM | 原生 | 有 | 有资料称已于 2026-08 停止服务（[No Hacks](https://nohacks.co/blog/agentic-browser-landscape-2026)），未核实 |
| Opera Neon | 自有浏览器，免费开放 MCP connector + CLI | — | 原生 | — | 与 Browseokay 定位最接近，是正面竞争（[ToolChase](https://toolchase.com/blog/best-ai-browsers-2026/)） |
| Dia、Fellou | 自有浏览器 + 自带 agent | 混合 | 原生 | 有 | 封闭，按额度收费 |

**趋势：**
- 感知方式在收敛到"可访问性树 / 结构化页面内容 + 必要时截图"。
- 页面主动声明工具（WebMCP）正在起步。
- 安全焦点是 prompt injection 和"agent 能动用户的全部登录态"。所以隔离（Space / 独立 context）和交接是卖点，不是可有可无的附加功能。

---

## 4. ego 路线图对照（[中文](https://lite.ego.app/zh-cn/roadmap) / [英文](https://lite.ego.app/roadmap)，2026-10-19 读取）

| ego 项目 | 状态 | 对我们 | 处理 |
|---|---|---|---|
| 可复用的 Skills | 进行中 70% | 在 SDK/skills 层，上游 MIT 开源，跟着同步就有 | **必须跟**（零成本） |
| 浏览器 ACP（接入任何 Harness Agent） | 进行中 20% | CLI/通道层的事，我们的 socket 协议天然可以挂 ACP/MCP 适配 | **可以抢先做**（M4） |
| 强化 AI Agent 的浏览器控制工具 | 进行中 15% | 大部分在 SDK；原生部分（快照、对话框）我们要跟 | **必须跟** |
| 侧边标签页面板 | 进行中 10% | 纯 UI | 不值得抢，后做 |
| 操作 Electron 与原生应用 | 计划中 | 超出浏览器范围，投入极大 | **不做** |
| Windows 和 Linux 支持 | 计划中 | 一个人维护多平台签名和编译不现实 | **暂不做** |
| 更精细的 Space 交互 | 计划中 | 正是我们的差异化方向（并发、后台、交接） | **抢先做、做得更好**（M2–M3） |

---

## 5. 总体架构

```
agent（Claude Code 等）
  └─ browseokay-browser nodejs --sdk-path dist/out/index.js   ← 兼容 ego CLI 的参数
       = 打包好的 node + cli.mjs（纯 JS，在 cli.mjs 里实现 globalThis.ego）
            │ Unix domain socket（按行分隔的 JSON；~/Library/Application Support/Browseokay/agent.sock，目录 0700）
            ▼
browser 进程：chrome/browser/browseokay/
  AgentChannelServer ── AgentConnection（每个连接一个，状态独立）
        │                    ├─ EgoCommandDispatcher（ego.* 命令）
        │                    └─ SpaceCdpRouter（CDP，限定在 Space 内）
  SpaceService（全局，管理所有 profile 的 Space）
  UserControlTracker（权限弹窗 → 交给用户）
  AgentOverlay（WebUI / views）
```

### 5.1 Helper：不内嵌 libnode，直接打包官方 Node
- **决定：** 不走 ego 的"libnode 编进框架 + utility 进程"路线。在 `Browseokay.app/Contents/Frameworks/.../Helpers/` 下放一份官方 Node 22 LTS 二进制（用我们的 Developer ID 签名，hardened runtime 加 `allow-jit` entitlement），再加一个 `browseokay-browser` 启动脚本和 `cli.mjs`。
- **理由：** 不用把 Node 和 Chromium 一起编，编译和升级成本为零；Node 进程是用户自己启动的，权限和 ego 不开沙箱的 Node 一样，并没有更差。
- **`cli.mjs` 职责：** 解析 `nodejs --sdk-path / -e / skill`；连接 socket；实现 `globalThis.ego`（参数校验、TypeError、回调走事件循环）；`import(sdkPath)`；用 `vm.SourceTextModule` 编译 stdin 脚本，语法错误报行号和列号；退出前 `await disposeEgoSdk()`。
- **代价：** app 包大约多 100 MB。

### 5.2 私有通道
- **传输：** `net::UnixDomainServerSocket`（`net/socket/unix_domain_server_socket_posix.h`，Chromium 自带，Android 上的远程调试也在用）。不用 Mojo，因为 Node 不会说 Mojo；也不开 TCP。
- **协议（按行分隔的 JSON）：**
  - 请求：`{"id":1,"m":"createTaskSpace","p":["n","Default"]}`
  - 响应：`{"id":1,"r":{...}}`
  - CDP 发送：`{"cdp":"<原始json>","space":7}`
  - 推送：`{"cdp":"<json>"}`、`{"cdpErr":["msg","CODE"]}`
- **鉴权：**
  1. socket 所在目录权限 0700，并用 `getpeereid` 确认对方是同一 uid；
  2. 设置里有总开关"允许本机 agent 连接"，默认关；
  3. 有连接时工具栏显示指示，可以一键断开所有连接；
  4. `claimTaskSpace` 认领用户的 Space 时，浏览器弹确认框（ego 是交给 agent 自觉）。
- **说实话：** 同用户的任意进程在开关打开后都能连上。macOS 上没法区分"用户的 agent"和"恶意的同用户进程"，所以开关、指示和确认是真正的防线。不做签名校验这类形式上的东西。

### 5.3 浏览器侧 CDP 转发（限定在 Space 内）
- 每个 `AgentConnection` 自己实现一个**很小的浏览器级 Target 域**（不把浏览器级 DevTools 会话直接暴露出去）：
  - `Target.getTargets / getTargetInfo / setDiscoverTargets`：只返回当前 Space 里的页面 target，以及这些页面派生出来的 OOPIF / worker。
  - `Target.attachToTarget(flatten)`：校验 target 属于 Space，然后对 `content::DevToolsAgentHost::GetOrCreateFor(web_contents)` 调 `AttachClient`，并把 sessionId 映射到对应的 host。
  - `Target.closeTarget / activateTarget / createTarget`：在 Space 窗口里执行。
  - `Browser.getVersion / setDownloadBehavior / cancelDownload`：自己实现，下载目录按 Space 隔离。
  - 其余浏览器级方法一律返回错误（没有兼容层）。
- 带 `sessionId` 的消息直接交给对应 host 的 `DispatchProtocolMessage`。页面会话里 `Target.setAutoAttach(flatten)` 产生的子会话由 content 原生处理，我们只按 sessionId 路由。
- **对话框跨调用存活：** host 的 client 由 `Space` 持有，而不是由连接持有。连接断开只是解绑，DevTools 会话不 detach，对话框也就不会被关掉。新连接 `Page.enable` 时，如果 Space 记录着打开的对话框，就补发 `Page.javascriptDialogOpening`。这一条正是 ego 0.5.2.2 没达标的要求。
- **每次转发前检查**：Space 存在、ownership 是 agent、不在用户控制中。不满足就推送 `cdpErr`。

### 5.4 Space 模型
- **决定：一个 Space = 一个独立的 `Browser` 窗口**，用 `Browser::CreateParams` 创建，挂在指定 profile 下，所以共享该 profile 的 cookie 和登录态。
- **不用 Tab Group 的原因：** Tab Group 和用户的标签页挤在同一个窗口里，agent 切换标签会干扰用户；Tab Group 也没法单独放到后台。
- **窗口特性：** agent 创建的窗口不激活（`ShowInactive`）；网页弹出窗口留在 Space 窗口里，不抢焦点。
- **ID：** `SpaceService` 分配进程内单调递增的整数，靠 `SessionService` 的窗口属性持久化，重启后 id 不变（`claimTaskSpace` 需要稳定的 id）。
- **用户 Space：** 用户在 UI 里"新建 Space"同样是一个窗口，`createdBy` 记为 `user`。普通窗口不算 Space。
- **ownership 状态机：** `agent | user`，另有交接标志 `user_in_control(reason)`。`complete` 后变 `user`；`close` 关窗口并清理 Space 的下载目录。

### 5.5 原生快照
- **M1 不做**：导航和键盘用例都不调 `snapshot`，已逐一核对 `navigation.mjs`、`keyboard.mjs` 和 `ego-source.mjs` 里的 `resetHome`。
- **M2：** 基于 `components/optimization_guide/content/browser/page_content_proto_provider.h` 拿到的 `AnnotatedPageContent`（Gemini in Chrome / actor 用的同一份数据，覆盖 OOPIF，节点带 `dom_node_id`，也就是 backendNodeId），在浏览器进程里序列化成 ego 的 `content` 和 `refs` 格式。直接满足 native-snapshot 文档的要求：压缩空容器、refId 全局唯一、`frameId`、不激活 frame。
- **稳定 locator：** 生成后在浏览器侧做唯一性验证，验证不过就省略。

### 5.6 人机交接
- **`UserControlTracker`：** 观察 Space 里每个标签页的 `permissions::PermissionRequestManager`，把请求类型映射成原因 key（notifications、location 等），然后进入 `user_in_control`。设备选择器（蓝牙、USB、串口、HID）也一样处理。
- **页面 JS 对话框不触发交接**：继续走 CDP，归 agent 处理。
- **UI：** Space 窗口顶部放一条 overlay，显示 agent 状态文字（`setAgentTaskState`）、"接管 / 交还"按钮和原因说明；鼠标高亮层用于 `animationHighlightMouseToPosition`。用户点"接管"就是 `manual_takeover`。

---

## 6. 要新增 / 修改的 Chromium 文件

放在 `chromium_files/`（新增）和 `chromium_patches/`（修改上游文件）。

**新增：`src/chrome/browser/browseokay/`**
```
BUILD.gn
agent/agent_channel_server.{h,cc}        Unix socket 监听、uid 校验、开关
agent/agent_connection.{h,cc}            每个连接的 JSON 收发、选中的 Space
agent/ego_command_dispatcher.{h,cc}      ego.* 命令 → SpaceService
agent/ego_errors.h                       错误码常量
cdp/space_cdp_router.{h,cc}              迷你 Target/Browser 域 + sessionId 路由
cdp/space_devtools_client.{h,cc}         Space 持有的 DevToolsAgentHostClient、对话框补发
space/space.{h,cc}                       id、名字、ownership、窗口、交接状态
space/space_service.{h,cc}               全局注册表、持久化、listProfiles
handoff/user_control_tracker.{h,cc}      权限请求 → 交给用户
snapshot/snapshot_builder.{h,cc}         （M2）AnnotatedPageContent → content/refs
webmcp/space_webmcp_bridge.{h,cc}        （M4）
ui/space_overlay_view.{h,cc}             状态条、接管按钮、鼠标高亮
```

**新增：agent 端 Helper**（放在 browseokay-app 的 `chromium_files/` 或 `helper/` 目录，build 时拷进 app 包）
```
helper/browseokay-browser   启动脚本
helper/cli.mjs              globalThis.ego 实现
```

**修改上游（patch，预计不超过 10 个文件）**
- `chrome/browser/BUILD.gn`：加 `//chrome/browser/browseokay` 依赖。
- `chrome/browser/chrome_browser_main.cc`：`PostBrowserStart` 时启动 `AgentChannelServer`。
- `chrome/browser/ui/views/frame/browser_view.cc`：Space 窗口挂上 overlay。
- `chrome/browser/ui/browser.cc` 或 `browser_navigator.cc`：Space 窗口里的弹窗留在本窗口、不激活。
- `chrome/browser/sessions/session_service.cc`：持久化 Space 窗口属性。
- `chrome/BUILD.gn`（mac bundle_data）：把 Node 和 Helper 打进 `Helpers/`。
- `chrome/app/app-Entitlements.plist` 及签名脚本：Node 的 JIT entitlement。
- `chrome/browser/ui/webui/settings/…`：设置开关（M3）。
- `chrome/browser/download/chrome_download_manager_delegate.cc`：按 Space 隔离下载目录（M3）。

---

## 7. 比 ego 做得更好的点
1. **真并发：** 每个连接独立选中 Space，`sendCDPMessage` 每条都带 spaceId，浏览器侧没有全局选中状态。SDK 的 `NativeOperationGate` 在我们这里不会成为瓶颈，多个 agent 进程可以同时操作不同的 Space。
2. **对话框跨调用不丢、beforeunload 走 CDP**（§5.3）。
3. **后台不抢焦点**（§5.4）。
4. **安全：** 默认关闭、有连接指示、认领用户 Space 要确认、不开 TCP、默认不收集遥测。
5. **不维护 libnode。**
6. **WebMCP 原生暴露**（§10）。

## 8. 沿用 ego 接口还是重新设计
- **沿用。** 理由：SDK（约 45 万字节）、skills、站点经验、E2E 都能原样复用，这是我们最大的资产。重新设计接口要么分叉 agent 端，要么加兼容层，两者都违背"简洁、无兼容层"。
- 接口里不理想的部分（进程级 `useTaskSpace`、`taskId` 兼容字段、有的方法返回字符串状态）我们照实现，但内部不依赖它们。新能力（WebMCP、ACP）以**新增方法**的形式加，提交给上游 ego-lite，不改已有语义。

---

## 9. 里程碑

| | 目标 | 内容 | 验收 |
|---|---|---|---|
| **M0** | 本次全量编译完成、切到锁定版 Xcode | — | Browseokay.app 能启动 |
| **M1（首个演示）** | 跑通 E2E `navigation` 和 `keyboard` | Helper（node + cli.mjs）；socket 通道和开关；SpaceService（create / list / claim / takeOver / handOff / complete / close、listProfiles）；createTab / listTabs；SpaceCdpRouter（Target 迷你域 + 会话路由）；`getBrowserVersion` | `EGO_BROWSER_REAL_E2E_CLI=…/browseokay-browser EGO_BROWSER_REAL_E2E_ONLY=navigation,keyboard npm run e2e` 全部通过 |
| **M2** | 快照与观察 | snapshot_builder；`observation`、`page-snapshot-*`、`page-oopif` 用例；Space 窗口持久化（id 稳定） | 对应用例通过 |
| **M3** | 交接、对话框、下载、更精细的 Space 交互 | UserControlTracker、overlay、对话框跨调用、beforeunload、按 Space 隔离下载；设置开关和连接指示；后台不抢焦点 | `task-space`、`page-dialogs`、`page-download`、`page-popup-*` 通过；**止损评估点** |
| **M4** | 抢先做的功能 | WebMCP 桥；ACP/MCP 适配（在 Helper 里实现，不碰 Chromium） | agent 能列出并调用页面声明的工具 |
| 后续 | 跟进 ego 路线图 | Skills 同步、侧边标签页（可选） | — |
| 不做 | | Electron/原生应用、Windows/Linux、数据导入、自家 AI 面板 | |

---

## 10. WebMCP

### 10.1 现状（来源）
- 规范：W3C Web Machine Learning CG 草案，Google 和微软共同编辑，还不在标准轨道上（[explainer/spec](https://github.com/webmachinelearning/webmcp)、[实现状态](https://github.com/webmachinelearning/webmcp/blob/main/implementation-status.md)）。
- Chrome：Chrome 149 起开放 origin trial，已延期到 162（2027-03-30 结束），本地可用 `chrome://flags/#enable-webmcp-testing`（[Chrome 文档](https://developer.chrome.com/docs/ai/webmcp)、[生态追踪](https://webmcp.com/ecosystem-tracker)）。
- API 位置：从 `navigator.modelContext` 移到 `document.modelContext`，Chrome 150 起旧名字只作为废弃别名保留。方法有 `registerTool / getTools / executeTool`。2026-10-08 草案把基于表单的声明式工具暂时搁置了（[No Hacks](https://nohacks.co/blog/what-is-webmcp)）。
- 消费端：Gemini in Chrome、ChatGPT Desktop、Brave Leo（实验性）。MCP-B 等扩展用 polyfill 加桥接把页面工具接到外部 MCP 客户端。
- **Chromium 157 源码里已经有：**
  - `third_party/blink/renderer/core/script_tools/model_context.idl`（页面 API）；
  - `runtime_enabled_features.json5` 里的 `WebMCP`（origin trial）、`WebMCPTesting`、`WebMCPDeclarativeFileInput`、`WebMCPFormAssociatedCustomElements`；
  - **CDP 域 `WebMCP`**（`third_party/blink/public/devtools_protocol/domains/WebMCP.pdl`），包含 `enable / disable / invokeTool / cancelInvocation`，以及事件 `toolsAdded / toolsRemoved / toolInvoked / toolResponded`；
  - 渲染进程侧实现 `third_party/blink/renderer/core/inspector/inspector_web_mcp_agent.cc`。

### 10.2 Browseokay 怎么支持
- **几乎不用写 Chromium 代码：**
  1. 在 Space 窗口里默认打开 `WebMCP` 特性（启动时 `--enable-blink-features=WebMCP`，或者在 `chrome_content_browser_client` 里设置），不依赖网站有没有注册 origin trial。
  2. CDP 的 `WebMCP` 域已经能透传。SDK 直接 `WebMCP.enable` 就能拿到 `toolsAdded`，再用 `invokeTool` 调用。
- **SDK 层（提交给上游 ego-lite）：** `page.tools()` / `page.callTool(name, args)`。快照里加一行 `[tools: search(query), addToCart(sku)]`，告诉 agent 有工具可用，优先调工具，没有工具再退回快照 + 点击。
- **安全：** 工具调用同样受 Space ownership 和用户控制状态的约束；工具标了有副作用的（destructive）时，overlay 显示调用记录。
- **和快照、CDP 的配合：** 工具是"高层动作"，快照是"观察"，CDP 点击是兜底手段。三者共用同一个页面会话，不另开通道。
- **放在 M4。** 前提是先核实 157 的 CDP 域在 origin trial 关闭的情况下能不能开启（需要实测）。

---

## 11. 待用户决定
1. **范围：** 接受 §0.5 的"缩小范围 + M3 止损点"，还是坚持完整复刻 ego？
2. **Helper 形式：** 打包官方 Node（推荐，app 包多约 100 MB），还是照 ego 把 libnode 编进 Chromium？
3. **Space 形式：** 独立窗口（推荐）还是 Tab Group？
4. **连接开关默认关闭 + 认领用户 Space 时弹确认**：这比 ego 严格，会多一步操作，是否接受？
5. **CLI 名称：** `browseokay-browser`，还是为了 skills 零改动直接叫 `ego-browser`？（商标角度建议不用 ego。）
6. **WebMCP** 是否在 Space 里默认开启（即使网站没注册 origin trial）？
7. **新方法**（WebMCP、ACP）是先提交 PR 给上游 ego-lite，还是只放在自己 fork 的 main 上？
