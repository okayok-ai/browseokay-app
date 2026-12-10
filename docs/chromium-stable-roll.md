# Chromium 稳定版基线与定期合并（Roll）规范

为避免再次踩到 Chromium Canary / `main` 开发主干未收敛断言（例如 Blink 无障碍 `DCHECK(!IsDirty())`），Browseokay **强制锁定 Chromium Stable 稳定版基线**，并按本手册定期合入上游稳定版。

---

## 1. 基线与频率约定

- **只用 Stable Tag**：目标版本号必须为 `MAJOR.0.BUILD.PATCH` 且 **`PATCH > 0`**（如 `160.0.8195.19`）。
- **禁止 `.0` 快照**：**严禁**使用 `.0` 结尾的 `main` / Canary 快照（如历史基线 `157.0.8086.0`），`scripts/sync` 默认会直接拦截 `.0` 版本。
- **定期合并周期**：建议每 **1～2 个大版本（约 4～8 周）** 合入一次最新 macOS Stable；若上游爆出高危 CVE 或严重渲染 / 无障碍稳定性缺陷，则提前合并或先 cherry-pick 单笔官方补丁。
- **正式打包配置**：`scripts/args.dist.gn` 必须保持 `dcheck_always_on = false`，确保发布版行为与正式 Chrome 一致。

---

## 2. 查询最新 Mac Stable 版本

```bash
curl -s "https://chromiumdash.appspot.com/fetch_releases?channel=Stable&platform=Mac&num=3" | python3 -m json.tool
```

也可以在浏览器打开：<https://chromiumdash.appspot.com/releases?platform=Mac>，取 `Stable` 通道最新的 `version`。

---

## 3. 标准 7 步 Roll 流程

### Step 0：前置检查与备份
1. 关闭正在运行的 `Browseokay-Dev`，防止构建或切换源码树时文件被占用。
2. 确认 `browseokay-app` 工作区干净（无未提交的正经改动；忽略 `harness/package-lock.json` 和 `prototypes/`）。
3. 将 `chromium/src` 中已有的有效修改反向导出并校验，确保没有任何改动滞留在源码树里：
   ```bash
   cd /Volumes/Data1/workspace/okayok/browseokay-app
   ./scripts/extract-patches
   ./scripts/verify-patches.sh --require-deep
   ```

### Step 1：还原干净的 Chromium 源码树
```bash
source /Volumes/Data1/workspace/okayok/browseokay-app/scripts/env.sh
git -C "$CHROMIUM_SRC" reset --hard
git -C "$CHROMIUM_SRC" clean -fd
```

### Step 2：切换到最新 Stable Tag
```bash
/Volumes/Data1/workspace/okayok/browseokay-app/scripts/sync <MAJOR.0.BUILD.PATCH>
```
说明：
- 脚本会校验 `PATCH > 0`（拒绝 `.0` Canary tag）；
- 若 `$CHROMIUM_SRC` 是浅克隆（`.git/shallow`），脚本会先把旧 `HEAD` 记入 `refs/browseokay/prev-base`（保留 3-way merge 所需祖先对象），再用 `--depth=1` 拉取目标 tag 并执行 `gclient sync -D --no-history --shallow`；
- 完成后自动同步更新 `CHROMIUM_VERSION` 与 `BASE_COMMIT`。

> 注意：`CHROMIUM_SRC/third_party/depot_tools` 已内置 `gclient` / `vpython3`，由 `scripts/env.sh` 自动加入 `PATH`。

### Step 3：应用补丁并按模块解冲突
```bash
/Volumes/Data1/workspace/okayok/browseokay-app/scripts/apply-patches
```
- 先拷入 `chromium_files/`，再按路径依次执行 `git apply --3way`。
- 若遇到 3-way 冲突或编译报错：
  - 对照 `chromium_patches/.features.yaml` 定位所属功能模块（如 `totp`、`spaces`、`translate`、`update`、`branding`、`packaging` 等）；
  - 重点排查跨版本最常变化的上游接口：`toolbar_view.cc`、`render_view_context_menu.cc`、`tab_helpers.cc`、`BUILD.gn`、WebUI Lit / Settings 模板与 C++ handler、跨平台 `#if BUILDFLAG(IS_MAC)` 宏隔离。
  - 若是 `chromium_files/` 中的独立文件因上游头文件/签名变化报错，直接在 `$CHROMIUM_SRC` 修复后，待验证通过统一由 `extract-patches` 导回。

### Step 4：编译（禁止裸 `ninja`）
1. 核对工具链版本是否需要随新基线更新：`XCODE_VERSION`、`MAC_SDK_VERSION`、`args.dist.gn`。
2. 执行封装构建脚本（强制使用源码树锁定的 `ninja v1.12.1`，避免 Homebrew `v1.13+` 写坏 `.ninja_log v6`）：
   ```bash
   /Volumes/Data1/workspace/okayok/browseokay-app/scripts/build
   ```
   跨大版本升级首次编译接近全量重编，通常耗时 30～90 分钟；完成后后续修改恢复秒级增量编译。

### Step 5：核心功能与正式包（Dist）回归
至少覆盖以下主链路：
- **2FA 验证器**：页面 QR 自动/手动扫码保存、同账号换绑自动将旧密钥移入回收站保留 30 天、无密码秒填、AI Agent 填码/受控读取、云端 KMS 加密同步；
- **Spaces / 侧边栏 AI / Agent 通信**：启动与基础指令响应；
- **翻译与原生 InfoBar / Bubble**；
- **正式打包验证**：使用 `./scripts/build-dist` 打出 `dcheck_always_on = false` 的正式包，打开 Vercel、GitHub、Google 等重度动态站点，确认无渲染崩溃与控制台致命报错。

### Step 6：重新导出并严格校验补丁
```bash
cd /Volumes/Data1/workspace/okayok/browseokay-app
./scripts/extract-patches
./scripts/verify-patches.sh --require-deep
```
确认 `chromium_patches/` 与 `chromium_files/` 能从新 `BASE_COMMIT` 无损重放（round-trip 通过）。

### Step 7：单 Commit 提交 Roll
在 `browseokay-app` 中使用单独一个清晰提交完成记录（严禁带入无关临时文件 `harness/package-lock.json` 与 `prototypes/`）：
```bash
git add BASE_COMMIT CHROMIUM_VERSION chromium_patches chromium_files series_patches
# 如更新了工具链或文档一并纳入：
# git add XCODE_VERSION MAC_SDK_VERSION README.md docs/chromium-stable-roll.md
git commit -m "roll: Chromium <旧版本> -> <新版本>"
git push origin main
```

---

## 4. 常见注意事项与紧急回滚

- **切勿直接运行裸 `ninja`**：Homebrew `ninja >= 1.13` 会升级 `.ninja_log` 为 `v7` 导致整棵构建缓存失效；始终通过 `scripts/build`、`scripts/build-dist` 或 `$CHROMIUM_SRC/third_party/ninja/ninja` 编译。
- **若 Roll 中途放弃、需回滚到旧基线**：
  ```bash
  cd /Volumes/Data1/workspace/okayok/browseokay-app
  git checkout -- BASE_COMMIT CHROMIUM_VERSION chromium_patches chromium_files series_patches
  source scripts/env.sh
  git -C "$CHROMIUM_SRC" reset --hard && git -C "$CHROMIUM_SRC" clean -fd
  git -C "$CHROMIUM_SRC" checkout --detach "$BASE_COMMIT"
  gclient sync -D --no-history --shallow   # 若为完整仓库则去掉 --no-history --shallow
  ./scripts/apply-patches
  ```
