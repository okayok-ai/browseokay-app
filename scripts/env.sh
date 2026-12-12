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

# Ninja：强制优先使用源码树锁定的 third_party/ninja（v1.12.1），避免误命中 Homebrew v1.13+ 破坏 .ninja_log 缓存。
if [ -d "$CHROMIUM_SRC/third_party/ninja" ]; then
  export PATH="$CHROMIUM_SRC/third_party/ninja:$PATH"
fi
export NINJA="${NINJA:-$CHROMIUM_SRC/third_party/ninja/ninja}"
# 默认限制 ninja 并发为 6，避免 24GB 内存机型编译重型目标时 OOM / 系统重启（可用 NINJA_JOBS 覆盖）。
export NINJA_JOBS="${NINJA_JOBS:-6}"

verify_ninja_toolchain() {
  local out_dir="$1"
  local bundled_ninja="$CHROMIUM_SRC/third_party/ninja/ninja"
  if [ ! -x "$NINJA" ]; then
    echo "Ninja 不可执行：$NINJA" >&2
    return 1
  fi
  if [ -x "$bundled_ninja" ]; then
    local actual_ver expected_ver
    actual_ver="$("$NINJA" --version)"
    expected_ver="$("$bundled_ninja" --version)"
    if [ "$actual_ver" != "$expected_ver" ]; then
      echo "Ninja 版本不一致：$actual_ver（锁定 $bundled_ninja $expected_ver），拒绝运行以防破坏 .ninja_log" >&2
      return 1
    fi
  fi
  if [ -f "$out_dir/.ninja_log" ]; then
    local log_header
    log_header="$(head -n 1 "$out_dir/.ninja_log" 2>/dev/null || true)"
    case "$log_header" in
      "# ninja log v6"*) ;;
      *)
        echo "检测到不兼容的 .ninja_log 版本（$log_header，期望 # ninja log v6）：$out_dir/.ninja_log；请勿混用 Homebrew ninja，如需切回请先清理 .ninja_log 后重编" >&2
        return 1
        ;;
    esac
  fi
}
