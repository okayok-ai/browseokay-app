# 公共环境：所有路径都在外接盘 ZT2T
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CHROMIUM_SRC="${CHROMIUM_SRC:-/Volumes/ZT2T/chromium/src}"
OUT_DIR="${OUT_DIR:-out/Release}"
export DEVELOPER_DIR=/Volumes/ZT2T/Xcode-$(cat "$ROOT/XCODE_VERSION").app/Contents/Developer
export PATH="/Volumes/ZT2T/depot_tools:$PATH"
BASE_COMMIT="$(cat "$ROOT/BASE_COMMIT")"
