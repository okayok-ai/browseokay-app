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

### 状态判断

- `browseokay-app` 是唯一需要提交和推送的下游仓库。
- `chromium/src` 是可丢弃的编译工作区，不是 Browseokay 的源码事实来源。
- `scripts/apply-patches` 执行后，`chromium/src` 显示数十个 `M` / `U`
  文件是正常状态，不是临时垃圾，也不代表发生了错误。
- 不要在 `chromium/src` 的 Source Control 中提交这些改动，更不能把它们推到
  官方 Chromium。
- 判断工作区是否干净，应看 `browseokay-app` 的 Git 状态；判断 Chromium
  是否正确，应确认 HEAD 等于 `BASE_COMMIT` 且补丁验证通过。

一次完整提交应执行：

```bash
cd /Volumes/Data1/workspace/okayok/browseokay-app
scripts/extract-patches
scripts/verify-patches.sh --require-deep
git status
git add chromium_patches chromium_files series_patches
git commit
git push origin main
```

如果 `chromium/src` 存在自定义分支或 commit，不能直接重置。先执行
`scripts/extract-patches` 并验证，再切回 `BASE_COMMIT`，最后用
`scripts/apply-patches` 从干净基线重建工作区。

## 3. 合并上游流程（roll Chromium）

> **强制使用 Chromium Stable 稳定版**（`PATCH > 0`，禁止 `.0` 结尾的 Canary/`main` 快照），建议每 1～2 个大版本定期合并。完整步骤、浅克隆处理与防踩坑清单见 [docs/chromium-stable-roll.md](docs/chromium-stable-roll.md)。

1. 选定新的 **Mac Stable** 版本，可在 https://chromiumdash.appspot.com/releases?platform=Mac 查询（或执行 `curl -s "https://chromiumdash.appspot.com/fetch_releases?channel=Stable&platform=Mac&num=3"`）。
2. 先确保现有改动已通过 `scripts/extract-patches` 和 `scripts/verify-patches.sh --require-deep` 导出并验证。
3. 还原源码树：`git -C $CHROMIUM_SRC reset --hard && git -C $CHROMIUM_SRC clean -fd`
4. 拉取新版本：`scripts/sync <Stable版本号>`（默认拒绝 `.0` 版本，会自动兼容浅克隆并更新 `CHROMIUM_VERSION` 与 `BASE_COMMIT`）。
5. 应用改动：`scripts/apply-patches`。冲突会以 3-way 冲突标记的形式留在源码里。
6. 按冲突提示逐个文件解决，借助 `.features.yaml` 判断每个文件属于哪个功能。
7. 通过 `scripts/build`（及发版前 `scripts/build-dist`）编译并测试通过后，重新执行 `scripts/extract-patches` 与 `scripts/verify-patches.sh --require-deep`。
8. 用一个提交完成 roll：`roll: Chromium <旧版本> -> <新版本>`。

## 4. 为什么这样做

- Chromium 源码有数十 GB，fork 整棵树的仓库体积大，克隆和 CI 成本都很高。
- fork 后跟进上游时冲突又多又散，很难看出自己到底改了什么。
- 按文件拆 patch 后，冲突能直接定位到具体文件和功能，改动面也一目了然。
- 业界做法：Brave（brave-core 的 patches/ 加 chromium_src 覆盖）、BrowserOS（chromium_patches 按文件拆分，配合 features.yaml 和 chromium_files）、ungoogled-chromium（patches 加 series）都只维护补丁，不 fork 整个 Chromium。

## 5. 约定

- 所有开发、依赖、缓存和编译产物都放在外接盘 `/Volumes/ZT2T`（Mac 内置盘空间有限），外接盘需保持挂载。
- 只在 `main` 上开发，不建分支和 worktree。
- 代码保持简洁，不写兜底逻辑。

### Cursor 工作区

使用仓库内的 `browseokay.code-workspace` 打开项目，只包含
`browseokay-app` 和 `chromium/src` 两个根目录，并关闭 Chromium submodule
的自动仓库发现，避免 Source Control 中出现上百个嵌套仓库。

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

## 7. 环境恢复（从零还原）

按顺序执行。前提：外接盘挂载在 `/Volumes/ZT2T`，Apple Silicon Mac。

### 7.1 ZT2T 目录结构
```
/Volumes/ZT2T/
├── chromium/            # gclient 根目录（.gclient 在这里）
│   └── src/             # Chromium 源码，out/Release 为编译目录
├── depot_tools/         # Chromium 工具链
├── browseokay-app/      # 本仓库
├── browseokay-agent/    # agent 端仓库
├── Xcode-27A9275.app/   # 锁定的 Xcode（编译只用这一份）
├── toolchains/metal-27A9275/  # Metal Toolchain 离线包
└── tmp/                 # 编译日志、截图等临时文件
```
```bash
mkdir -p /Volumes/ZT2T/{chromium,toolchains,tmp}
cd /Volumes/ZT2T
git clone git@github.com:okayok-ai/browseokay-app.git
git clone git@github.com:okayok-ai/browseokay-agent.git
```

### 7.2 depot_tools 与 PATH
```bash
cd /Volumes/ZT2T
git clone https://chromium.googlesource.com/chromium/tools/depot_tools.git
echo 'export PATH="/Volumes/ZT2T/depot_tools:$PATH"' >> ~/.zshrc   # scripts/env.sh 也会设置
export PATH="/Volumes/ZT2T/depot_tools:$PATH"
```

### 7.3 取回指定版本的 Chromium
```bash
cd /Volumes/ZT2T/chromium
cat > .gclient <<'G'
solutions = [{"name": "src", "url": "https://chromium.googlesource.com/chromium/src.git", "custom_deps": {}, "custom_vars": {}}]
G
git clone https://chromium.googlesource.com/chromium/src.git src   # 很大，需要数小时
cd src
VER=$(awk -F= '{printf "%s%s", (NR>1?".":""), $2}' /Volumes/ZT2T/browseokay-app/CHROMIUM_VERSION)
git fetch origin "refs/tags/$VER:refs/tags/$VER"
git checkout --detach "$(cat /Volumes/ZT2T/browseokay-app/BASE_COMMIT)"
gclient sync -D --with_branch_heads --with_tags
```

### 7.4 还原锁定的 Xcode（27A9275 / Xcode 27.1）
不用 App Store 版：App Store 会自动升级 `/Applications/Xcode.app`，而 Xcode 构建号一变（`CR_XCODE_BUILD`）就会触发全量重编。
```bash
# 方式 A：从 ZT2T 或其他备份归档还原
ditto /path/to/backup/Xcode-27A9275.app /Volumes/ZT2T/Xcode-27A9275.app
# 方式 B：从 Apple Developer（https://developer.apple.com/download/all/）下载 Xcode 27.1 (27A9275) 的 .xip，或用 xcodes：
#   brew install xcodesorg/made/xcodes && xcodes download 27.1 --directory /Volumes/ZT2T/tmp
#   cd /Volumes/ZT2T/tmp && xip -x Xcode-27.1*.xip && mv Xcode.app /Volumes/ZT2T/Xcode-27A9275.app
export DEVELOPER_DIR=/Volumes/ZT2T/Xcode-27A9275.app/Contents/Developer
xcodebuild -license accept      # 首次使用需要（可能要 sudo）
xcodebuild -runFirstLaunch
xcodebuild -version             # 必须是 Build version 27A9275（与 XCODE_VERSION 一致）
```

### 7.5 还原 Metal Toolchain
Metal Toolchain 是系统组件（安装在 /System/Library/AssetsV2），不在 Xcode.app 里，所以拷贝 Xcode 时不会一起带过去。
```bash
export DEVELOPER_DIR=/Volumes/ZT2T/Xcode-27A9275.app/Contents/Developer
xcodebuild -importComponent MetalToolchain -importPath /Volumes/ZT2T/toolchains/metal-27A9275/MetalToolchain-27A266a.exportedBundle
# 离线包丢失时重新下载并导出：
# xcodebuild -downloadComponent MetalToolchain -exportPath /Volumes/ZT2T/toolchains/metal-27A9275
xcodebuild -showComponent MetalToolchain   # Toolchain Identifier 必须与 METAL_TOOLCHAIN_ID 一致
xcrun metal --version
```

### 7.6 核对 SDK
```bash
xcrun --show-sdk-build-version   # 必须与 MAC_SDK_VERSION（26A425）一致
xcrun --show-sdk-path
```

### 7.7 args.gn
`/Volumes/ZT2T/chromium/src/out/Release/args.gn` 的完整内容：
```
is_debug = false
is_component_build = true
symbol_level = 0
blink_symbol_level = 0
dcheck_is_configurable = true
```
> 说明：全新配置或大版本全量重编开发包时建议加上 `dcheck_is_configurable = true`——所有 `DCHECK` 依然完整执行并打印完整调用栈，但默认仅记日志不强杀标签页（避免 `@container` 等上游 Blink 无害断言打断真实网页测试）；需要严格按崩溃捕获 C++ Bug 时，无需重新编译，启动加 `--enable-features=DcheckIsFatal` 即可。已有增量缓存的环境不要随意改动 `args.gn`，否则会触发全量重编。
```bash
cd /Volumes/ZT2T/chromium/src
DEVELOPER_DIR=/Volumes/ZT2T/Xcode-27A9275.app/Contents/Developer gn gen out/Release
```
不要在 args.gn 里写 `mac_sdk_path` 的绝对路径。默认情况下，编译命令通过 `-isysroot sdk/xcode_links/MacOSX27.0.sdk` 这个相对软链接引用 SDK，Xcode 换了位置也只是重新指向软链接，命令行不变。一旦写成绝对路径，`-isysroot` 就会变化，所有编译步骤都要重跑；路径不同的机器之间也无法复用编译产物。

### 7.8 应用改动 → 编译 → 启动
```bash
cd /Volumes/ZT2T/browseokay-app
scripts/apply-patches
nohup scripts/build > /Volumes/ZT2T/tmp/build.log 2>&1 &   # 首次全量编译需要数小时
open /Volumes/ZT2T/chromium/src/out/Release/Browseokay.app
```

## 8. 踩过的坑

- **Xcode 升级导致全量重编**：Chromium 把 Xcode 构建号写进每条编译命令（`-DCR_XCODE_BUILD=...`）。App Store 把 Xcode 从 27A266a 升级到 27A9275 后，out/Release 需要重跑约 7.7 万步。解决办法：锁定 ZT2T 上的 Xcode 副本，见第 6 节。
- **Command Line Tools 不能编译 Mac 版 Chromium**：`gn gen` 会报错 `xcrun: error: unable to lookup item 'PlatformPath' from command line tools installation`，必须使用完整的 Xcode（通过 `DEVELOPER_DIR` 指定）。
- **Metal 是系统组件，不随 Xcode 拷贝**：如果缺失或版本不匹配，ANGLE 的 `mtl_internal_shaders_autogen.air` 一步会报 `missing Metal Toolchain`，需要用 `-importComponent` 从离线包导入。
- **gh token 缺少 workflow 权限**：用 HTTPS 推送包含 `.github/workflows/*` 的仓库（如 browseokay-agent）会被拒绝。改用 SSH remote 推送：`git remote set-url origin git@github.com:okayok-ai/browseokay-agent.git`。
- **后台编译要用 nohup**：在被关闭的 shell 里用 `&` 启动的编译会被一起终止。
- **Assets.car**：本机没有 `actool`，无法重新生成 Assets.car，所以 `chrome/BUILD.gn.patch` 去掉了它，让 macOS 使用 app.icns 作为图标。

## 9. 升级 Chromium 时同步升级 Xcode/SDK/Metal

1. 查看新版本的 `build/config/mac/mac_sdk.gni` 中的 `mac_sdk_official_version`，以及 docs/mac_build_instructions.md 要求的 Xcode 版本。
2. 下载对应的 Xcode，复制到 ZT2T：`ditto Xcode.app /Volumes/ZT2T/Xcode-<构建号>.app`。
3. 导出对应的 Metal：`DEVELOPER_DIR=/Volumes/ZT2T/Xcode-<构建号>.app/Contents/Developer xcodebuild -downloadComponent MetalToolchain -exportPath /Volumes/ZT2T/toolchains/metal-<构建号>`。
4. 更新 `XCODE_VERSION`、`MAC_SDK_VERSION`（`xcrun --show-sdk-build-version`）、`METAL_TOOLCHAIN_ID`（`xcodebuild -showComponent MetalToolchain`），同时更新 `scripts/build` 里 Metal 离线包的路径。
5. 按第 3 节完成 sync → apply-patches → 解冲突 → extract-patches → `gn gen out/Release` → build（这一次会是全量编译）。
6. 版本文件的更新和 roll 放在同一个提交里：`roll: Chromium <旧> -> <新>, Xcode <旧> -> <新>`。

## 10. agent 端

agent SDK 和 E2E 测试在独立仓库 [okayok-ai/browseokay-agent](https://github.com/okayok-ai/browseokay-agent)（基于 MIT 协议的 citrolabs/ego-lite）。本仓库只负责浏览器本体。

## 11. 构建、打包与验收（2026-11 起）

源码树默认在外接盘 `/Volumes/ZT2T`；没挂载时 `scripts/env.sh` 会回落到 `/Volumes/Data1/workspace/okayok/chromium/src`，也可以用 `CHROMIUM_SRC` / `CHROMIUM_DISK` 显式指定。Xcode 副本不在时沿用系统 Xcode（`scripts/build` 会核对 `XCODE_VERSION`/`MAC_SDK_VERSION`/`METAL_TOOLCHAIN_ID` 三个锁定文件，不一致直接退出）。

### 11.1 编译

```bash
scripts/build                 # 增量编译 out/Release（开发验证用，component build）
scripts/build-dist            # 生成 out/Dist（is_component_build=false，可分发）
```

`out/Dist` 的 args 在 `out/args.dist.gn`；它只用于出安装包，日常开发仍用 `out/Release`。

### 11.2 agent 运行时与打包

app 自带 AgentChannel 运行时（Node + `browseokay-browser` + ego-browser SDK），不再依赖用户装 node：

```bash
scripts/stage-agent-runtime.sh     # 生成 /Volumes/Data1/workspace/okayok/.stage/browseokay-agent
scripts/build                      # 构建时由 chrome/BUILD.gn 的 bundle_data 拷进 app
scripts/verify-bundle.sh <app>     # 自包含 / 运行时 / 签名 / 启动自检
scripts/package-app.sh <app>       # 深签 + hardened runtime + DMG/ZIP（输出到 ../release/）
```

`package-app.sh` 默认用本机 Apple Development 证书，这个签名不能公证。正式对外的安装包和 Sparkle 更新包要改用 Developer ID，见 11.5。`package-portable-dmg.sh` 打出来的「app 旁边一堆 dylib」只给内部用，不能当自动更新包。

### 11.3 验收

```bash
scripts/run-smokes.sh                          # phase1-* smoke 套件（各自隔离 profile）
scripts/run-ego-e2e.sh --check                 # 官方 E2E 预检
scripts/run-ego-e2e.sh                         # 官方 ego-browser E2E（默认 navigation/keyboard 用例）
scripts/capture-ui.sh --target both            # Browseokay / ego lite 窗口截图对照
```

AgentChannel 默认关闭。自动化脚本会往隔离 profile 的 Local State 写 `browseokay.agent_channel.enabled=true`；开发时也可以用命令行 `--browseokay-enable-agent-channel`，并用 `--browseokay-agent-sock=<path>` 指定独立 socket。

### 11.4 当前已知限制

- 启动更新检查读 GitHub Releases 的 appcast（没有则读 Releases API），有新版本就提示下载公证 DMG。Sparkle.framework 还没链进二进制，也不会自动替换正在运行的 app。见 11.5。
- `notarize.sh` 只处理 portable DMG。正式更新通道要另外公证 out/Dist 的普通 DMG 和只含 Browseokay.app 的 zip。
- CI 只跑 helper 单测与补丁往返校验（`.github/workflows/ci.yml`）；Chromium 编译依赖本机工具链，不进 CI。
- Chromium 每 4 周一个 stable，补丁面需要每轮 roll 验证；详见 `docs/agent-channel-design.md` §0.2/§3。

## 11.5 正式发布（Sparkle + GitHub Releases）

自动更新只认 **out/Dist 的自包含 Browseokay.app**。Sparkle 只会替换一个 .app。`package-portable-dmg.sh` 的包是 app 旁边再放 518 个 dylib（component 构建用 `@loader_path/../../..` 去旁边找库），换掉 app 本身也跑不起来，所以不能做更新包。`package-portable-dmg.sh` 和 `sign-portable.sh` 继续只出内部包。

给人安装的是已公证的 DMG。Sparkle 的更新包是已公证的 zip，根上只有 `Browseokay.app`。`package-app.sh` 里 `ditto -c -k --keepParent` 打出来的 `Browseokay-<版本>-mac.zip` 就是这个 zip。DMG 里还有 Applications 替身和说明文件，不能拿去当 Sparkle enclosure。

版本号是 `chromium_patches/chrome/BUILD.gn.patch` 里的 `browseokay_product_version`（现在是 `0.1.0.1`）。它同时写成 `CFBundleShortVersionString` 和 `CFBundleVersion`。Mac 上 `tweak_info_plist.py` 默认把 `CFBundleVersion` 写成 `BUILD.PATCH`（`0.1.0.1` 会变成 `0.1`），Sparkle 用 `sparkle:version` 对 `CFBundleVersion`，对不上就不会认为有更新。app 的 plist 因此传了 `--full-bundle-version=1`。不要打开 Chromium 的 `enable_updater`（那是 Omaha/Keystone）。

启动后约 8 秒检查一次，不阻塞启动。先请求：

`https://github.com/okayok-ai/browseokay-app/releases/latest/download/appcast.xml`

读到 `sparkle:version` 就和当前 `CFBundleVersion` 比较。这份文件还不在最新 Release 上时，再请求

`https://api.github.com/repos/okayok-ai/browseokay-app/releases/latest`

用 tag（去掉开头的 `v`）做同一次比较。有新版本就弹窗，打开 appcast 里的 https `.dmg` 链接，没有则打开 Release 页面。不下载 zip，不覆盖正在运行的 app。请求不带 token，Release 得匿名能读。带 `--browseokay-enable-agent-channel` 的自动化启动会跳过这次检查，避免弹窗卡住测试。`getBrowserVersion().updateAvailable` 仍只读本地 pref，检查完成后才会变成 true。

这一轮 **没有** 把 Sparkle.framework 链进二进制。卡点：

- 仓库不提交二进制框架（和 Node 运行时一样）。本机没有已暂存的 Sparkle.framework，编进 Chromium 还要改 GN 的 bundle 拷贝，并让签名覆盖这个嵌套框架。
- 没有 EdDSA 密钥对。`SUPublicEDKey` 以后再写进 Info.plist。没有公钥时 Sparkle 会拒绝 feed。不要把钥匙写进仓库，也不要现造一对充数。
- `notarize.sh` 只签、公证 portable DMG。正式通道要另外用 Developer ID 公证「普通 DMG」和「app zip」。

发布步骤：

1. 把 `browseokay_product_version` 改成新的四段版本，例如 `0.1.0.2`。这就是 `CFBundleVersion`。
2. `scripts/build-dist`（`scripts/args.dist.gn`，`is_component_build=false`）。不要用 out/Release 的 portable 包。
3. `scripts/package-dist.sh`。产物是 `release/Browseokay-<版本>.dmg` 和 `release/Browseokay-<版本>-mac.zip`。
4. 用钥匙串里已有的 **Developer ID Application** 重签（`package-app.sh --identity`，或 `BROWSEOKAY_SIGN_IDENTITY`）。默认的 Apple Development 不能公证。然后分别公证 DMG 和 zip（`notarytool submit`，成功后 `stapler staple`）。不要把 `notarize.sh` 用在这两个文件上，它今天只会走 portable 的 `sign-portable.sh`。issuer 和 API key 用本机已经配好的，不要新造。
5. `git tag v<CFBundleVersion>`，例如 `v0.1.0.2`。tag 比 bundle 版本多一个 `v`；`sparkle:version` 不要带 `v`。
6. 在这个 tag 上发 GitHub Release，上传 DMG、zip、`appcast.xml`，并写 release notes。
7. `appcast.xml` 放进该 Release 的附件，文件名就叫 `appcast.xml`。`sparkle:version` 等于 `CFBundleVersion`。`<enclosure>` 的 url 指向 zip（Sparkle 更新包）。`<link>` 指向 dmg（给人下载的安装包）。有 EdDSA 私钥之后，再用 Sparkle 的 `sign_update` 把 `sparkle:edSignature` 填上；在此之前启动检查不校验签名。

```xml
<?xml version="1.0" encoding="utf-8"?>
<rss version="2.0" xmlns:sparkle="http://www.andymatuschak.org/xml-namespaces/sparkle">
  <channel>
    <title>Browseokay</title>
    <item>
      <title>0.1.0.2</title>
      <sparkle:version>0.1.0.2</sparkle:version>
      <sparkle:shortVersionString>0.1.0.2</sparkle:shortVersionString>
      <link>https://github.com/okayok-ai/browseokay-app/releases/download/v0.1.0.2/Browseokay-0.1.0.2.dmg</link>
      <enclosure url="https://github.com/okayok-ai/browseokay-app/releases/download/v0.1.0.2/Browseokay-0.1.0.2-mac.zip"
                 length="BYTE_SIZE" type="application/octet-stream"/>
    </item>
  </channel>
</rss>
```
