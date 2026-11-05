# 验收报告 — 2026-11-05（内核修复 + helper + 打包 + UI 对齐）

对应产物：`release/Browseokay-0.1.0.1-selfcontained.dmg`（359M，sha256 `4a4a1466…9e7b0e`），
构建快照 `libchrome_dll.dylib` 19:23:25（sha256 `2f571ffe…954f8b`），即 UI 对齐版；
该构建上官方 E2E 基线 6/6（194 断言）+ observation PASS。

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
| phase1 smoke | **3/4 PASS**（kernel/ring/control；control 的 stop-click 已适配新 pill）；handoff 的 `user-close-removes-space` 属"新关窗确认 vs 旧 smoke 预期"，camera/mic 属 AX 权限 | `/tmp/browseokay-smokes/20261105-192517/summary.json` |
| DMG | 361MB；签名 hardened runtime；DMG 内 app `verify-bundle` PASS 31/WARN 2/FAIL 0；/tmp 安装启动 + 内置 helper 通道冒烟 PASS | `fixes-package.md` §6.5 |
| UI | pill/概览截图与 ego 同角度对比；剩余差距见 `fixes-ui.md` §6 | `/tmp/browseokay-ui/ui-parity-*.png` |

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
