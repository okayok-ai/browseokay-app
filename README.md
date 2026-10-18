# Browseokay

Browseokay 是基于 Chromium 的 agent 浏览器。本仓库**不 fork Chromium**，只保存我们对 Chromium 的改动：按文件拆分的补丁和新增文件。
agent 端在独立仓库 [okayok-ai/browseokay-agent](https://github.com/okayok-ai/browseokay-agent)。

## 1. 仓库结构

| 路径 | 作用 |
|---|---|
| `chromium_patches/` | 每个被修改的 Chromium 源文件对应一个 patch，路径与源码一致，例如 `chrome/BUILD.gn.patch` |
| `chromium_patches/.features.yaml` | 按功能登记各 patch 和文件（branding、agent 通道等），方便评审和定位冲突 |
| `chromium_files/` | 新增或整体替换的文件（含图标等二进制），按 Chromium 源码路径存放，原样拷入，不使用软链接 |
| `series_patches/` | 少量必须按顺序应用的跨文件补丁 |
| `scripts/env.sh` | 公共环境：`CHROMIUM_SRC`、`OUT_DIR`（默认 out/Release）、Xcode `DEVELOPER_DIR`、depot_tools |
| `scripts/sync <tag>` | 把 chromium/src 切换到指定 Stable tag 并执行 gclient sync，同时更新 `CHROMIUM_VERSION`/`BASE_COMMIT` |
| `scripts/apply-patches` | 在 `BASE_COMMIT` 上拷入 `chromium_files/`，再依次应用 `chromium_patches/` 和 `series_patches/` |
| `scripts/extract-patches` | 把 chromium/src 相对 `BASE_COMMIT` 的改动反向导出：文本改动导出为 patch，二进制和新增文件放进 `chromium_files/` |
| `scripts/build` | 在 `out/Release` 增量编译 `chrome` |
| `CHROMIUM_VERSION` | 锁定的 Chromium 版本（与 `chrome/VERSION` 格式相同，4 行） |
| `BASE_COMMIT` | 该版本对应的 chromium/src 提交 |
| `NOTICE` | 版权与许可声明 |

## 2. 日常开发流程

1. 直接在 `/Volumes/ZT2T/chromium/src` 里改代码。
2. 增量编译：`scripts/build`（输出到 `out/Release`）。
3. 测试：启动 `out/Release/Browseokay.app`。
4. 导出改动：`scripts/extract-patches`。
5. 新增文件直接在 chromium/src 对应路径创建，导出时会自动放进 `chromium_files/`。
6. 在 `chromium_patches/.features.yaml` 中把新增或改动的文件登记到对应功能下。
7. 提交并推送到 `main`。

## 3. 合并上游流程（roll Chromium）

1. 选定新的 Stable 版本，可在 https://chromiumdash.appspot.com/releases?platform=Mac 查询。
2. 还原源码树：`git -C $CHROMIUM_SRC reset --hard && git -C $CHROMIUM_SRC clean -fd`
3. 拉取新版本：`scripts/sync <版本号>`，这一步会同时更新 `CHROMIUM_VERSION` 和 `BASE_COMMIT`。
4. 应用改动：`scripts/apply-patches`。冲突会以 3-way 冲突标记的形式留在源码里。
5. 按冲突提示逐个文件解决，借助 `.features.yaml` 判断每个文件属于哪个功能。
6. 编译并测试通过后，重新执行 `scripts/extract-patches`。
7. 用一个提交完成 roll：`roll: Chromium <旧版本> -> <新版本>`。

## 4. 为什么这样做

- Chromium 源码有数十 GB，fork 整棵树的仓库体积大，克隆和 CI 成本都很高。
- fork 后跟进上游时冲突又多又散，很难看出自己到底改了什么。
- 按文件拆 patch 后，冲突能直接定位到具体文件和功能，改动面也一目了然。
- 业界做法：Brave（brave-core 的 patches/ 加 chromium_src 覆盖）、BrowserOS（chromium_patches 按文件拆分，配合 features.yaml 和 chromium_files）、ungoogled-chromium（patches 加 series）都只维护补丁，不 fork 整个 Chromium。

## 5. 约定

- 所有开发、依赖、缓存和编译产物都放在外接盘 `/Volumes/ZT2T`（Mac 内置盘空间有限），外接盘需保持挂载。
- 只在 `main` 上开发，不建分支和 worktree。
- 代码保持简洁，不写兜底逻辑。

## 6. 锁定 Xcode

Chromium 会把 Xcode 构建号写进每条编译命令（`-DCR_XCODE_BUILD=...`），同时依赖 SDK 生成系统模块。Xcode 一旦升级，就会触发数万步的全量重编；Metal Toolchain 也必须与 Xcode 版本匹配。

- 编译只使用外接盘上的 `/Volumes/ZT2T/Xcode-<构建号>.app`，构建号记录在 `XCODE_VERSION` 里，由 `scripts/env.sh` 设置 `DEVELOPER_DIR` 指向它。
- `scripts/build` 开编前会核对 `xcodebuild -version` 的构建号，与 `XCODE_VERSION` 不一致就直接报错退出。
- App Store 里的 `/Applications/Xcode.app` 可以随意更新，不影响编译。
- SDK：`MAC_SDK_VERSION`（`xcrun --show-sdk-build-version`）记录 SDK 构建号，`scripts/build` 开编前同样核对。编译时通过 `out/Release/sdk/xcode_links` 下的相对路径引用 SDK，所以 Xcode 副本换了位置，编译命令也不会变（参考 Electron 锁 SDK 的做法）。
- Metal：`METAL_TOOLCHAIN_ID` 记录 Metal Toolchain 的标识，离线包在 `/Volumes/ZT2T/toolchains/metal-27A9275/`。不一致时执行
  `xcodebuild -importComponent MetalToolchain -importPath /Volumes/ZT2T/toolchains/metal-27A9275/MetalToolchain-27A266a.exportedBundle`
- Xcode、SDK、Metal 只在升级 Chromium 时，按新版本 `build/config/mac/mac_sdk.gni` 里的 `mac_sdk_official_version` 统一升级：`ditto` 复制新 Xcode 到 ZT2T，导出对应的 Metal，更新上面三个版本文件，再和 roll 提交一起完成。

来源：
- Chromium mac 构建说明 https://chromium.googlesource.com/chromium/src/+/main/docs/mac_build_instructions.md
- mac_sdk.gni https://source.chromium.org/chromium/chromium/src/+/main:build/config/mac/mac_sdk.gni
- Electron 构建说明（锁定 macOS SDK）https://www.electronjs.org/docs/latest/development/build-instructions-macos
- Apple：下载与导入 Metal Toolchain https://developer.apple.com/documentation/xcode/downloading-and-installing-additional-xcode-components

## 7. agent 端

agent SDK 和 E2E 测试在独立仓库 [okayok-ai/browseokay-agent](https://github.com/okayok-ai/browseokay-agent)（基于 MIT 协议的 citrolabs/ego-lite）。本仓库只负责浏览器本体。
