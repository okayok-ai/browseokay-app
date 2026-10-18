# Browseokay

基于 Chromium 的 agent 浏览器。本仓库不 fork Chromium，只保存补丁和新增文件（参考 BrowserOS 结构）。

## 目录
- `chromium_files/`：新增或整体替换的文件（含二进制图标），按 Chromium 源码路径存放，直接拷入
- `chromium_patches/`：每个被修改的源文件一个 patch；`.features.yaml` 按功能分组
- `series_patches/`：需按顺序应用的跨文件补丁
- `scripts/`：`sync`（切换上游 tag）、`apply-patches`、`extract-patches`（从 chromium/src 反向导出）、`build`
- `CHROMIUM_VERSION` / `BASE_COMMIT`：锁定的 Chromium 版本与提交
- `agent/`：git subtree 引入的 citrolabs/ego-lite（MIT）

## 开发（全部在外接盘 /Volumes/ZT2T）
```bash
export CHROMIUM_SRC=/Volumes/ZT2T/chromium/src
scripts/apply-patches        # 在 BASE_COMMIT 上应用改动
# 直接在 chromium/src 里改代码
scripts/extract-patches      # 导出为 patch 并提交到本仓库
scripts/build                # 增量编译到 out/Browseokay
```

## 升级 Chromium
```bash
git -C $CHROMIUM_SRC reset --hard && git -C $CHROMIUM_SRC clean -fd chrome
scripts/sync <新的 Stable tag> && scripts/apply-patches   # 冲突时修复后 extract-patches
```
