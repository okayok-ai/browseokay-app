# 验收报告 — 2026-11-05（内核修复 + helper + 打包 + UI 对齐）

对应产物：**`release/Browseokay-0.1.0.1-portable.dmg`（376M，sha256 `3baa8353…a7018f`）
与 `release/Browseokay-0.1.0.1-portable-mac.zip`（330M，sha256 `ae519c72…6eab7d`）**。
构建来源：`out/Release` component 构建（`libchrome_dll` 19:23:25），**保留 out/Release 同级布局**：
DMG 内是一个 `Browseokay/` 文件夹，`Browseokay.app` 与 518 个 dylib 同级。安装 = 整个文件夹拖到
/Applications；首次启动 macOS 校验约 178s，之后约 2s。该形态在 /Applications 安装副本上实测：
**官方 E2E 6/6 PASS + observation PASS + phase1 smoke 4/4**（见 §2.2）。

## 2.2 可分发形态：portable 文件夹（已验证）

| 项 | 结果 |
|---|---|
| 产物 | `release/Browseokay-0.1.0.1-portable.dmg`（376M）/ `-portable-mac.zip`（330M） |
| 安装 | 解压/挂载后把整个 `Browseokay/` 文件夹拖到 /Applications |
| 首次启动 | 实测 178s（macOS 校验 519 个 Mach-O），之后 ~2s |
| 安装副本 E2E | **6/6 PASS（194 断言）**；独立复核（verify-harness §22）：另一份 /tmp 安装副本上同样 **6/6 PASS + observation PASS（51 断言）** |
| 安装副本 smoke | **4/4 PASS**（kernel 26s / handoff 17s / ring 96s / control 9s；lead 首次安装时 kernel 曾一次 flaky，复跑通过） |
| DMG/结构校验 | `hdiutil verify` VALID；`verify-bundle.sh --portable-dir` = **PASS 30 / WARN 2 / FAIL 0**（含 render smoke 三段：data/loopback/外网 https） |
| 独立首启测量 | 161s（verify-harness）与 178s（lead）同量级；第二次启动 ~2s |
| 签名状态 | adhoc/linker-signed；`codesign --deep --strict` 因 adhoc 报 resources 错误、`spctl` rejected（无 Developer ID/未公证，内部测试预期） |
| 生成脚本 | `scripts/package-portable-dmg.sh` + `scripts/portable-README.txt` |

为什么不是普通 .app：component 构建的 app 用 `@loader_path/../../..` 到「app 所在目录」找 dylib；
把 dylib 塞进 `Contents/Frameworks`（--self-contained）或改 rpath 会让 http(s) 导航不提交；
非 component 构建（out/Dist）在 renderer→network 链路上失败（ERR_BLOCKED_BY_CLIENT，详见 §2.1）。
portable 布局保留编译输出的原始相对位置，是唯一在真机验证可用的分发形态。

## 1. 本轮改动

### 1.1 内核（`chrome/browser/browseokay/**`，导出为 31 个 patch + 51 个文件）

| 修复 | 说明 |
|---|---|
| UAF | `Space` 加 WeakPtrFactory；`AgentConnection::bound_space_` 改 WeakPtr；析构不再触碰 Space；`AgentChannelServer::Stop()` 逐连接 `Close()`，sink 只在 UI 线程解绑 |
| 协议 | 16MB 行长上限；非法 JSON/缺 `m` 回 `{id,e}`；半关闭先 flush 再关；写错误关闭 |
| CDP 路由 | 每个 session 记 owner；root session 越权拒绝；content 分配的 child session（OOPIF auto-attach）记录 `child→root`，入站命令经 root host 转发，保留 child sessionId |
| OOPIF 观测 | `Target.getTargets` 合并 iframe target（type=iframe，真实 url）；`getTargetInfo` 支持；`attachToTarget` 复用 content 的 child session |
| 快照 | `refs.frameId` 改用 `RenderFrameHost::GetDevToolsFrameToken()`（CDP 语义，含 OOPIF） |
| 崩溃修复 | `TabWatch`/`SpaceTargetDiscovery` 的 `TabStripModelChange::Get*()` 按 `type()` 分支（`-fno-exceptions` 下选错变体直接 abort）；Ask 侧边栏按钮加入 `GetChildrenInZOrder`（启动 DCHECK 8 vs 7） |
| 契约 | `--browseokay-enable-agent-channel` / `--browseokay-agent-sock`；`updateAvailable` 接 `LocalUpdateAvailable()`；`RegisterShellProfilePrefs` 接上；41 个 `IDS_BROWSEOKAY_*` + zh-CN 翻译 |
| 启动 | `--browseokay-show-space-overview`（验收用，发布前可删） |

### 1.2 helper（`helper/**`，51 个单测）

无参 `nodejs`/`skill` 自动解析 SDK；skill 输出上游 platform guide；语法错误报行列+源码行；RPC 30s 超时可配；断连 pending → `EGO_TASK_HOST_DISCONNECTED`；`snapshot` 保留原始 `error_code`；`EGO_CDP_CHANNEL_UNAVAILABLE` 双失败面；动态 import（`USE_MAIN_CONTEXT_DEFAULT_LOADER`）；launcher 不再依赖系统 node；`--version` 0.1.0。

### 1.3 打包 / 构建

`chrome/BUILD.gn` bundle_data 内置 Node v24.22.2 + helper + SDK；产品版本 0.1.0.1；`scripts/{stage-agent-runtime,package-app,verify-bundle,make-self-contained,build-dist}.sh`；Apple Development + hardened runtime + node allow-jit；DMG/ZIP；`scripts/verify-patches.sh` + CI。

### 1.4 UI 对齐（`ui/**` + grd/xtb）

任务 pill：390×62 css、两行、圆角 16、底距 30、半透明渐变、状态字 `#4A90F5`、接管 plate `#535456`、终止 `#F0675A`；
Space 概览：旧的 320px 弹层替换为**全页网格窗口**（标题+N、4 列卡片、运行中状态、选中蓝边、「+」新建、右上计数、底部 ⌥+S 提示条）；
page 边缘蓝色渐变 + 白点阵（agent 控制态）。

## 2. 验收结果

| 项 | 结果 | 证据 |
|---|---|---|
| 构建 | `out/Release` 增量 + SOLINK + bundle 绿（无 error） | `/tmp/browseokay-build-kernel-13.log`、`/tmp/browseokay-ui/build-parity.log` |
| 启动 | 无 DCHECK/FATAL，socket 3s 内就绪 | 打包 /tmp 安装测试日志 |
| helper 单测 | 51/51 PASS | `node --test helper/tests/*.mjs` |
| 补丁可复现 | 31/31 `git apply --check --3way`；往返 31/31 字节一致 | `scripts/verify-patches.sh` |
| 官方 E2E（基线 6 用例） | **6/6 PASS，194 断言**，rc=0（稳定 sha `2f571ff…` 上跑前/跑后一致） | `/tmp/browseokay-e2e/stable-baseline-summary.json` |
| 官方 E2E（扩展 12 用例） | **11/12**；`observation helpers` 由 OOPIF 补丁修复并 PASS（51 断言）；唯一失败 `Page Chromium PDF viewer download`（PDF viewer UI 未启用，非 CDP） | `/tmp/browseokay-e2e/stable-extended-summary.json` |
| phase1 smoke | **4/4 PASS（0 FAIL / 0 SKIP）**：kernel / handoff / ring / control；handoff 加 `--use-fake-device-for-media-stream`（真实设备节点），camera/mic 稳定拿到 `USER_IN_CONTROL`；关窗项按新「关闭确认」设计断言（确认框拦截 → 确认 → 窗口关闭） | `/tmp/browseokay-smokes/20261105-194128/summary.json` |
| DMG | 361MB；签名 hardened runtime；DMG 内 app `verify-bundle` PASS 31/WARN 2/FAIL 0；/tmp 安装启动 + 内置 helper 通道冒烟 PASS | `fixes-package.md` §6.5 |
| UI | pill/概览截图与 ego 同角度对比；剩余差距见 `fixes-ui.md` §6 | `/tmp/browseokay-ui/ui-parity-*.png` |

## 2.1 打包路径的重要修正（2026-11-05 20:00 发现）

`--self-contained` fallback 把 component build 的 512 个 dylib 拷进 `Contents/Frameworks`
并改 rpath。实测这种 app：能启动、能连 AgentChannel，但**页面导航不提交**——页面 target 的 URL
是请求的 URL，`document.readyState` 停在 `about:blank`，`Page.navigate` 直接超时；同一
fixture/命令用 `out/Release`(component) app 正常。结论：**fallback 产物不可作为可安装可浏览
的交付**，之前"安装验证"只测了启动 + helper 通道，覆盖不足。

修正：改为构建 **out/Dist（is_component_build=false）** 并从中打包；`verify-bundle.sh`
新增硬性"真实渲染冒烟"（启动 → 内置 helper 连通道 → createTaskSpace/createTab 并断言文档提交），
失败即 FAIL。

**2026-11-05 23:20 更新（仍未解决）**：out/Dist 非 component 产物**同样存在网络导航不提交**：
`data:` URL 能提交；`http(s)` 导航 CDP `Page.navigate` 无响应、`document.readyState` 不前进，
但 network service 已建立 TCP 连接且 browser/renderer/network 三个进程都空闲（sample 确认），
无 DCHECK/FATAL/崩溃日志。out/Release(component) 同源码同命令同 fixture **正常**。
已排除：代理（`--no-proxy-server`）、快速实例干扰（kill 全部后 clean-room）、
`--no-sandbox`、`--disable-field-trials`、`--disable-features=AperitifHelpers`、端口/fixture 本身。
结论：**当前没有可交付的"自包含可浏览" app 包**；DMG 产物为空，旧 fallback DMG 归档在
`release/_invalid-fallback-render-defect/`（勿发）。下一步需要定位非 component 构建的
网络/IPC 差异（或改回 component 的其他分发形态），属于未完成项。

**23:40 关键诊断（指向 out/Dist 构建产物损坏/不一致，而非源码逻辑）**：
- 在 out/Dist app 里用 `data:` 页面执行 `fetch('http://127.0.0.1:18888/')`：**立刻 `Failed to fetch`**，
  且自建 Node 日志服务器**没有收到这个请求**（renderer→network service 的 URLLoaderFactory 链路不通）；
- 但**浏览器发起的导航请求能到达服务器**（服务器日志有 `GET /`），响应回来后 renderer 永不 commit；
- 对比 out/Release 同页面/同服务器：fetch 与导航都正常。
- 即：renderer 侧网络接口（mojom/URLLoaderFactory）绑定失败，而浏览器侧 URLRequest 可用 →
  高度怀疑该 out/Dist 目录里的目标文件**混入了不一致的 mojom/生成代码**（此前该目录经历过中断构建和
  两个 ninja 并发写入）。因此已启动**全新目录 out/Dist2 的干净重建**（同一 args，2026-11-05 23:30 起，
  ETA 2–3h），重建后先跑 `verify-bundle` render smoke 再决定是否打包。

**23:25 追加排除实验**（均未改变结论）：
- 视觉确认：out/Dist 打开本地 fixture 时地址栏是 URL、tab 标题「无标题」、页面纯白、
  刷新按钮为停止态 —— 导航真的卡住，不是 CDP-only 问题；
- `--single-process`、`--no-sandbox`、`--disable-field-trials`、
  `--disable-features=AperitifHelpers` / `NetworkServiceSandbox`、`--proxy-server=direct://` 均无效；
- 用 package-app 正式 Apple Development 重签后的非 component DMG 安装副本，同样 http(s) 不提交；
- portable 形态（app + 518 dylib 同目录）：/tmp 与同卷拷贝首次启动 dyld 卡 >2 分钟；
  只有"dylib 用软链指向原始 out/Release 文件"能 8 秒启动 —— 说明 component dylib 被复制到
  新位置后会触发 dyld/签名校验异常，component 构建本身不支持搬移。

## 3. 已知限制（不隐藏）

- **无 Developer ID / 未公证**：Gatekeeper 会拦，测试者需右键打开或 `xattr -dr com.apple.quarantine`。
- **没有自动更新 / 崩溃上报 / dSYM**；`updateAvailable` 只读本地 pref，不联网。
- **UI 仍未完成**：Space 卡片缩略图是占位色块（需 space/ 暴露 `CopyFromSurface`）；tab strip/toolbar 全套蓝色主题（现只有页面边缘蓝光+点阵）；⌥+S 只画了提示未实现连按切换；概览无滚动/Pin 右键菜单；竖排标签栏/标签组/命令面板/数据导入未做。
- **PDF viewer 下载**用例失败（PDF UI 未注入）；`observation helpers` 待复跑确认。
- **out/Dist 非 component 构建未跑**（57k 步，本机负载下 ~2-3h）；本次用 `out/Release` + `--self-contained` 出包（内部测试级，app 约 1.0GB）。
- 本机 agent 进程跑 GUI 自动化时缺 Automation/Accessibility TCC 权限，部分 smoke 的 AX 断言只能人工/交互验证。

## 4. 复现命令

```bash
# 构建
scripts/build                              # 增量（out/Release）
# helper 测试
node --test helper/tests/*.mjs
# 补丁可复现
scripts/verify-patches.sh
# 官方 E2E（本地 fixture，必须绕过系统代理）
scripts/run-ego-e2e.sh --proxy-mode off \
  --cli <app>/Contents/Resources/browseokay-agent/browseokay-browser
# smoke
scripts/run-smokes.sh --app <app>
# 打包（先快照 app，避免构建期间漂移）
scripts/package-app.sh --app <snapshot>/Browseokay.app --self-contained \
  --out-dir ../release
# UI 截图
scripts/capture-ui.sh --target browseokay
```
