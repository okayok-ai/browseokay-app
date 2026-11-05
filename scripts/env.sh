# 公共环境：Chromium 源码树、产物目录、Xcode 与 depot_tools。
#
# 路径优先级：
#   CHROMIUM_SRC 显式指定 > 外接盘 ZT2T > 本机 Data1 的现有树（见 DISK 探测）。
# 工具链：ZT2T 上有锁定的 Xcode 副本时用它，否则用系统当前 Xcode（并提示漂移）。
# 所有变量都可以用环境变量覆盖，方便 CI 或多机。
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

# 源码树所在盘：默认 ZT2T；没挂载时回落到 Data1 上现成的树。
DISK="${CHROMIUM_DISK:-/Volumes/ZT2T}"
if [ ! -d "$DISK/chromium/src" ] && [ -d /Volumes/Data1/workspace/okayok/chromium/src ]; then
  DISK="/Volumes/Data1/workspace/okayok"
fi

CHROMIUM_SRC="${CHROMIUM_SRC:-$DISK/chromium/src}"
OUT_DIR="${OUT_DIR:-out/Release}"
BASE_COMMIT="$(cat "$ROOT/BASE_COMMIT")"

# 锁定 Xcode：只有副本存在时才设置 DEVELOPER_DIR；否则沿用系统 xcode-select。
LOCKED_XCODE="$DISK/Xcode-$(cat "$ROOT/XCODE_VERSION").app/Contents/Developer"
if [ -d "$LOCKED_XCODE" ]; then
  export DEVELOPER_DIR="$LOCKED_XCODE"
fi

# depot_tools：优先外接盘，其次用树内自带的副本（vpython3 等），最后才依赖 PATH。
DEPOT_TOOLS="$DISK/depot_tools"
[ -d "$DEPOT_TOOLS" ] || DEPOT_TOOLS="$CHROMIUM_SRC/third_party/depot_tools"
if [ -d "$DEPOT_TOOLS" ]; then
  export PATH="$DEPOT_TOOLS:$PATH"
fi
