#!/bin/bash
# 生成 portable 版 DMG/ZIP：Browseokay.app + 518 个 component dylib 放在同一目录。
#
# 为什么不是普通 .app / 不是 --self-contained：
#   component 构建的 app 通过 @loader_path/../../.. 去"app 所在目录"找 dylib，
#   直接把 dylib 拷进 Contents/Frameworks 或改 rpath 都会让 http(s) 导航不提交
#   （详见 docs/verification-2026-11-05.md §2.1）；非 component 构建目前也会在
#   renderer→network 链路上失败。唯一在真实 macOS 上验证可用的分发形态，是保持
#   编译输出 out/Release 的同级布局，让 app 原样找 dylib。
#
# 用法：scripts/package-portable-dmg.sh <out/Release/Browseokay.app> [输出目录]
# 产物：<输出目录>/Browseokay-<版本>-portable.dmg / -portable-mac.zip（+ sha256）
# 注意：首次启动 macOS 要校验几百个库，实测 178s；之后约 2s。
set -euo pipefail

APP="${1:?usage: package-portable-dmg.sh <Browseokay.app> [out-dir]}"
OUT_DIR="${2:-$(cd "$(dirname "$0")/.." && pwd)/../release}"
APP="$(cd "$(dirname "$APP")" && pwd)/$(basename "$APP")"
SRC_DIR="$(dirname "$APP")"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"

VERSION="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$APP/Contents/Info.plist")"
STAGE="$(mktemp -d /tmp/browseokay-portable.XXXXXX)"
trap 'rm -rf "$STAGE"' EXIT

mkdir -p "$STAGE/Browseokay"
ditto "$APP" "$STAGE/Browseokay/$(basename "$APP")"
shopt -s nullglob
for f in "$SRC_DIR"/*.dylib; do cp "$f" "$STAGE/Browseokay/"; done
shopt -u nullglob

# 把仓库里的 README 一起放进去
if [ -f "$ROOT/scripts/portable-README.txt" ]; then
  sed "s/__VERSION__/$VERSION/g" "$ROOT/scripts/portable-README.txt" \
    > "$STAGE/Browseokay/README-DO-THIS-FIRST.txt"
fi

mkdir -p "$OUT_DIR"
DMG="$OUT_DIR/Browseokay-$VERSION-portable.dmg"
ZIP="$OUT_DIR/Browseokay-$VERSION-portable-mac.zip"

hdiutil create -volname "Browseokay $VERSION" -srcfolder "$STAGE" -ov -format UDZO "$DMG"
(cd "$STAGE" && zip -q -r -y "$ZIP" Browseokay)

echo "dmg: $DMG"
echo "zip: $ZIP"
shasum -a 256 "$DMG" "$ZIP"
