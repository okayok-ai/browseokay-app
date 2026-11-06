#!/usr/bin/env bash
# Browseokay UI 版验收流程（一条命令跑完）：
#   1) 官方 ego E2E 默认 6 用例（environment → task spaces → navigation → keyboard×2 → Page keyboard）
#   2) observation helpers
#   3) phase1 smoke 4 个（kernel / handoff / ring / control）
#   4) UI 三张对比图（任务 pill / Space 全页概览 / agent 控制态 chrome）
#   5) 蓝 chrome 像素校验（对 agent-chrome 顶部蓝条采样，断言偏蓝或与 ego 参照色差达标）
#
# 每一步自己起停隔离 app（switch + per-UDD socket + --no-proxy-server），失败不中断，
# 最后汇总 PASS/FAIL 与 summary 路径。UI 截图由 capture-ui.sh --ui-suite 负责造场景。
#
# 一条命令：
#   cd /Volumes/Data1/workspace/okayok/browseokay-app
#   ./scripts/run-ui-acceptance.sh --app /Volumes/Data1/workspace/okayok/chromium/src/out/Release/Browseokay.app
#
# 常用选项：
#   --cli PATH         helper CLI（默认用 app 内置 helper）
#   --boot-timeout SEC 默认 500（portable DMG 首次启动 macOS 校验可达 ~178s）
#   --label NAME       产物 label（默认 ui-accept-<stamp>）
#   --out DIR          输出目录（默认 /tmp/browseokay-ui/<label>）
#   --skip-smokes      只跑 E2E + observation + UI 图
#   --skip-ui          不跑截图
#   --force-busy-build 允许在 ninja 构建进行时启动 app（默认拒绝）

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
# shellcheck source=verify-lib.sh
source "$SCRIPT_DIR/verify-lib.sh"

APP_INPUT=""
CLI_INPUT=""
BOOT_TIMEOUT=500
LABEL="ui-accept-$(vl_stamp)"
OUT=""
SKIP_SMOKES=0
SKIP_UI=0
FORCE_BUSY=0

usage() {
  cat <<'USAGE'
Usage: run-ui-acceptance.sh --app PATH [options]

  --app PATH         Browseokay .app bundle (required; out/Release or installed copy)
  --cli PATH         agent helper CLI (default: helper bundled with the app)
  --boot-timeout SEC socket/boot wait for every step (default: 500)
  --label NAME       artifact label (default: ui-accept-<timestamp>)
  --out DIR          output dir (default: /tmp/browseokay-ui/<label>)
  --skip-smokes      skip the 4 phase1 smokes
  --skip-ui          skip the 3 UI comparison screenshots
  --force-busy-build allow launching while a ninja build is running
  -h, --help         this help

Steps (each launches its own isolated app instance):
  E2E baseline 6 cases, observation helpers, smoke x4, UI suite (pill/overview/chrome),
  blue-chrome pixel gate (top chrome band vs ego reference)
USAGE
}

vl_need_arg() {
  [[ $# -ge 2 && -n "${2:-}" ]] || vl_die "option $1 requires a value"
}

while (($#)); do
  case "$1" in
    --app)
      vl_need_arg "$@"
      APP_INPUT="$2"
      shift 2
      ;;
    --cli)
      vl_need_arg "$@"
      CLI_INPUT="$2"
      shift 2
      ;;
    --boot-timeout)
      vl_need_arg "$@"
      BOOT_TIMEOUT="$2"
      shift 2
      ;;
    --label)
      vl_need_arg "$@"
      LABEL="$2"
      shift 2
      ;;
    --out)
      vl_need_arg "$@"
      OUT="$2"
      shift 2
      ;;
    --skip-smokes)
      SKIP_SMOKES=1
      shift
      ;;
    --skip-ui)
      SKIP_UI=1
      shift
      ;;
    --force-busy-build)
      FORCE_BUSY=1
      shift
      ;;
    -h | --help)
      usage
      exit 0
      ;;
    *)
      vl_die "unknown option: $1 (see --help)"
      ;;
  esac
done

[[ -n "$APP_INPUT" ]] || vl_die "--app is required"
[[ -z "$OUT" ]] && OUT="/tmp/browseokay-ui/$LABEL"

# Never fight the kernel build for CPU/interference unless explicitly asked.
if ((FORCE_BUSY == 0)) && pgrep -f "ninja -C out" >/dev/null 2>&1; then
  pgrep -fl "ninja -C out" | head -3 >&2 || true
  vl_die "a ninja build is running; wait for it to finish (or pass --force-busy-build)"
fi

vl_log "resolving app: $APP_INPUT"
vl_resolve_app "$APP_INPUT" >/dev/null
APP_BIN="$VL_APP_BIN"
APP_BUNDLE="$VL_APP_BUNDLE"
[[ -n "$APP_BUNDLE" ]] || vl_die "--app must point at a .app bundle (got: $APP_INPUT)"

if [[ -z "$CLI_INPUT" ]]; then
  for cand in \
    "$APP_BUNDLE/Contents/Resources/browseokay-agent/browseokay-browser" \
    "$APP_BUNDLE/Contents/Helpers/browseokay-agent/browseokay-browser" \
    "$ROOT/helper/browseokay-browser"; do
    if [[ -x "$cand" ]]; then
      CLI_INPUT="$cand"
      break
    fi
  done
fi
[[ -n "$CLI_INPUT" && -x "$CLI_INPUT" ]] || vl_die "agent helper CLI not found (use --cli)"
vl_find_node >/dev/null

mkdir -p "$OUT"
SUMMARY_TXT="$OUT/summary.txt"
SUMMARY_JSON="$OUT/summary.json"
: >"$SUMMARY_TXT"

log_stamp() {
  printf '[%s] %s\n' "$(date '+%H:%M:%S')" "$*" >&2
}

declare -a STEP_NAMES=()
declare -a STEP_RESULTS=()
declare -a STEP_PATHS=()
STEP_FAILED=0

record_step() {
  local name="$1" result="$2" path="$3"
  STEP_NAMES+=("$name")
  STEP_RESULTS+=("$result")
  STEP_PATHS+=("$path")
  if [[ "$result" != "PASS" ]]; then
    STEP_FAILED=$((STEP_FAILED + 1))
  fi
  printf '%-28s %-5s %s\n' "$name" "$result" "$path" | tee -a "$SUMMARY_TXT"
}

# ---------------------------------------------------------------------------
# 1) E2E baseline 6 cases
# ---------------------------------------------------------------------------
E2E_LOG="$OUT/e2e.log"
log_stamp "step 1/5: E2E baseline 6 cases (boot-timeout ${BOOT_TIMEOUT}s)"
rm -f /tmp/browseokay-e2e/summary.json
set +e
"$SCRIPT_DIR/run-ego-e2e.sh" --app "$APP_BIN" --cli "$CLI_INPUT" --boot-timeout "$BOOT_TIMEOUT" >"$E2E_LOG" 2>&1
E2E_RC=$?
set -e
if [[ -f /tmp/browseokay-e2e/summary.json ]]; then
  cp -f /tmp/browseokay-e2e/summary.json "$OUT/e2e-summary.json"
fi
if [[ $E2E_RC -eq 0 ]]; then
  record_step "e2e-6-cases" "PASS" "$OUT/e2e-summary.json"
else
  tail -40 "$E2E_LOG" >&2 || true
  record_step "e2e-6-cases" "FAIL" "$E2E_LOG"
fi

# ---------------------------------------------------------------------------
# 2) observation helpers
# ---------------------------------------------------------------------------
OBS_LOG="$OUT/observation.log"
log_stamp "step 2/5: observation helpers"
rm -f /tmp/browseokay-e2e/summary.json
set +e
"$SCRIPT_DIR/run-ego-e2e.sh" --app "$APP_BIN" --cli "$CLI_INPUT" \
  --cases '["observation helpers"]' --boot-timeout "$BOOT_TIMEOUT" >"$OBS_LOG" 2>&1
OBS_RC=$?
set -e
if [[ -f /tmp/browseokay-e2e/summary.json ]]; then
  cp -f /tmp/browseokay-e2e/summary.json "$OUT/observation-summary.json"
fi
if [[ $OBS_RC -eq 0 ]]; then
  record_step "observation" "PASS" "$OUT/observation-summary.json"
else
  tail -40 "$OBS_LOG" >&2 || true
  record_step "observation" "FAIL" "$OBS_LOG"
fi

# ---------------------------------------------------------------------------
# 3) smoke x4
# ---------------------------------------------------------------------------
if ((SKIP_SMOKES)); then
  record_step "smoke-4" "SKIP" "-"
else
  SMOKE_LOG="$OUT/smokes.log"
  log_stamp "step 3/5: smoke x4 (kernel/handoff/ring/control)"
  set +e
  "$SCRIPT_DIR/run-smokes.sh" --app "$APP_BIN" --boot-timeout "$BOOT_TIMEOUT" >"$SMOKE_LOG" 2>&1
  SMOKE_RC=$?
  set -e
  SMOKE_DIR="$(grep -oE '/tmp/browseokay-smokes/2026[0-9-]+' "$SMOKE_LOG" | tail -1 || true)"
  if [[ -n "$SMOKE_DIR" && -f "$SMOKE_DIR/summary.json" ]]; then
    cp -f "$SMOKE_DIR/summary.json" "$OUT/smokes-summary.json"
  fi
  if [[ $SMOKE_RC -eq 0 ]]; then
    record_step "smoke-4" "PASS" "$OUT/smokes-summary.json"
  else
    tail -60 "$SMOKE_LOG" >&2 || true
    record_step "smoke-4" "FAIL" "$SMOKE_LOG"
  fi
fi

# ---------------------------------------------------------------------------
# 4) UI suite: pill / overview / agent chrome
# ---------------------------------------------------------------------------
if ((SKIP_UI)); then
  record_step "ui-3-shots" "SKIP" "-"
else
  UI_LOG="$OUT/ui-suite.log"
  log_stamp "step 4/5: UI acceptance screenshots (pill / overview / agent chrome)"
  set +e
  "$SCRIPT_DIR/capture-ui.sh" --ui-suite "$APP_BUNDLE" --cli "$CLI_INPUT" \
    --label "$LABEL" --out "$OUT" --boot-timeout "$BOOT_TIMEOUT" >"$UI_LOG" 2>&1
  UI_RC=$?
  set -e
  if [[ $UI_RC -eq 0 ]]; then
    record_step "ui-3-shots" "PASS" "$OUT/ui-$LABEL-manifest.json"
  else
    tail -40 "$UI_LOG" >&2 || true
    record_step "ui-3-shots" "FAIL" "$UI_LOG"
  fi
fi

# ---------------------------------------------------------------------------
# 5) blue-chrome pixel gate
# ---------------------------------------------------------------------------
BLUE_SHOT="$OUT/ui-$LABEL-agent-chrome.png"
if ((SKIP_UI)); then
  record_step "blue-chrome" "SKIP" "-"
elif [[ -f "$BLUE_SHOT" ]]; then
  BLUE_LOG="$OUT/blue-chrome.log"
  log_stamp "step 5/5: blue-chrome pixel gate"
  set +e
  "$SCRIPT_DIR/check-blue-chrome.sh" --shot "$BLUE_SHOT" --json >"$BLUE_LOG" 2>&1
  BLUE_RC=$?
  set -e
  if [[ $BLUE_RC -eq 0 ]]; then
    record_step "blue-chrome" "PASS" "$BLUE_LOG"
  else
    tail -40 "$BLUE_LOG" >&2 || true
    record_step "blue-chrome" "FAIL" "$BLUE_LOG"
  fi
else
  record_step "blue-chrome" "FAIL" "$BLUE_SHOT (missing)"
fi

# ---------------------------------------------------------------------------
# Summary
# ---------------------------------------------------------------------------
TOTAL=${#STEP_NAMES[@]}
PASSED=0
for r in "${STEP_RESULTS[@]}"; do
  [[ "$r" == "PASS" ]] && PASSED=$((PASSED + 1))
done
VERDICT="PASS"
((STEP_FAILED == 0)) || VERDICT="FAIL"

{
  printf '\n== Browseokay UI acceptance ==\n'
  printf '  app:     %s\n' "$APP_BIN"
  printf '  cli:     %s\n' "$CLI_INPUT"
  printf '  verdict: %s (%d/%d steps PASS, %d failed/skipped-count-as-not-pass)\n' \
    "$VERDICT" "$PASSED" "$TOTAL" "$STEP_FAILED"
  printf '  out:     %s\n' "$OUT"
  printf '  files:\n'
  for f in "$OUT"/ui-$LABEL-{pill,overview,agent-chrome}.png; do
    [[ -f "$f" ]] && printf '    %s\n' "$f"
  done
  printf '    %s\n' "$OUT/ui-$LABEL-manifest.json"
} | tee -a "$SUMMARY_TXT"

vl_write_json "$SUMMARY_JSON" \
  "app=$APP_BIN" \
  "cli=$CLI_INPUT" \
  "verdict=$VERDICT" \
  "passed=$PASSED" \
  "total=$TOTAL" \
  "failed=$STEP_FAILED" \
  "steps=$(printf '%s;' "${STEP_NAMES[@]}")" \
  "results=$(printf '%s;' "${STEP_RESULTS[@]}")" \
  "paths=$(printf '%s;' "${STEP_PATHS[@]}")" \
  "out=$OUT" \
  "label=$LABEL" || vl_log "WARNING: could not write $SUMMARY_JSON"

if [[ "$VERDICT" == "PASS" ]]; then
  exit 0
fi
exit 1
