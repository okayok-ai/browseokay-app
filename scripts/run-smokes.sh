#!/usr/bin/env bash
# Browseokay acceptance: run the phase1-*.smoke.mjs suite.
#
# Each smoke starts its own Browseokay instance with an isolated profile
# (--user-data-dir), waits for the AgentChannel socket, runs the smoke, then
# stops exactly that instance. Results, per-smoke logs and screenshots are
# collected under /tmp/browseokay-smokes/ (or --out).
#
# The smokes connect through the repo helper (helper/agent-channel-client.mjs +
# ego-bindings.mjs) and BROWSEOKAY_AGENT_SOCK; no CLI binary is involved.
#
# Examples:
#   scripts/run-smokes.sh --check
#   scripts/run-smokes.sh
#   scripts/run-smokes.sh --only kernel,handoff
#   scripts/run-smokes.sh --app out/Dist/Browseokay.app --keep-udd
#
# Note: the phase1 smoke scripts use AppleScript + screencapture + swift for the
# UI assertions, so the terminal running this needs Accessibility and Screen
# Recording permission. Run it while no other Browseokay instance is using the
# default agent.sock.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
# shellcheck source=verify-lib.sh
source "$SCRIPT_DIR/verify-lib.sh"

OUT="${BROWSEOKAY_SMOKE_ROOT:-/tmp/browseokay-smokes}"
APP_INPUT=""
NODE_INPUT=""
UDD_BASE=""
ONLY_RAW=""
SOCK_OVERRIDE=""
KEEP_UDD=0
CHECK_ONLY=0
BOOT_TIMEOUT=120
AGENT_MODE="${BROWSEOKAY_E2E_AGENT_MODE:-auto}"
SMOKES_ALL="kernel handoff ring control"

usage() {
  cat <<'USAGE'
Usage: run-smokes.sh [options]

  --app PATH        Browseokay .app bundle or Mach-O binary
                    (default: $BROWSEOKAY_APP, out/Release, out/Dist,
                    /Applications/Browseokay.app)
  --node PATH       node binary (default: BROWSEOKAY_NODE, then PATH)
  --only LIST       comma list of: kernel,handoff,ring,control (default: all)
  --udd-base DIR    base dir for the per-smoke isolated profiles (default: OUT/udd)
  --sock PATH       override the AgentChannel socket path (default: per-profile
                    socket when the build has the E2E switches, else the user
                    default ~/Library/Application Support/Browseokay/agent.sock)
  --agent-mode MODE auto | switch | local-state (default: auto; see
                    run-ego-e2e.sh --agent-mode)
  --out DIR         output dir (default: $BROWSEOKAY_SMOKE_ROOT or
                    /tmp/browseokay-smokes)
  --boot-timeout S  seconds to wait for the agent socket per smoke (default: 120)
  --keep-udd        keep the isolated profiles after the run
  --check           preflight only: validate everything, launch nothing
  --list            print the smoke list and exit
  -h, --help        this help

Environment:
  BROWSEOKAY_APP, BROWSEOKAY_NODE, BROWSEOKAY_SMOKE_ROOT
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
    --node)
      vl_need_arg "$@"
      NODE_INPUT="$2"
      shift 2
      ;;
    --only)
      vl_need_arg "$@"
      ONLY_RAW="$2"
      shift 2
      ;;
    --udd-base)
      vl_need_arg "$@"
      UDD_BASE="$2"
      shift 2
      ;;
    --sock)
      vl_need_arg "$@"
      SOCK_OVERRIDE="$2"
      shift 2
      ;;
    --agent-mode)
      vl_need_arg "$@"
      AGENT_MODE="$2"
      shift 2
      ;;
    --out)
      vl_need_arg "$@"
      OUT="$2"
      shift 2
      ;;
    --boot-timeout)
      vl_need_arg "$@"
      BOOT_TIMEOUT="$2"
      shift 2
      ;;
    --keep-udd)
      KEEP_UDD=1
      shift
      ;;
    --check)
      CHECK_ONLY=1
      shift
      ;;
    --list)
      if [[ -n "$ONLY_RAW" ]]; then
        printf '%s\n' "$ONLY_RAW" | tr ',' '\n'
      else
        printf '%s\n' $SMOKES_ALL
      fi
      exit 0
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

if [[ -n "$NODE_INPUT" ]]; then
  export BROWSEOKAY_NODE="$NODE_INPUT"
fi
vl_find_node >/dev/null
NODE="$VL_NODE"

smoke_script() {
  case "$1" in
    kernel) printf '%s\n' "phase1-kernel-smoke.mjs" ;;
    handoff) printf '%s\n' "phase1-handoff-smoke.mjs" ;;
    ring) printf '%s\n' "phase1-ring-device-smoke.mjs" ;;
    control) printf '%s\n' "phase1-control-surface-smoke.mjs" ;;
    *) vl_die "unknown smoke: $1" ;;
  esac
}

SELECTED=()
add_selected() {
  local name="$1" i
  [[ -n "$name" ]] || return 0
  case " $SMOKES_ALL " in
    *" $name "*) ;;
    *) vl_die "unknown smoke: $name (choose from: $SMOKES_ALL)" ;;
  esac
  for ((i = 0; i < ${#SELECTED[@]}; i++)); do
    [[ "${SELECTED[i]}" == "$name" ]] && return 0
  done
  SELECTED+=("$name")
}

resolve_selection() {
  local raw name
  if [[ -n "$ONLY_RAW" ]]; then
    raw="$ONLY_RAW"
  else
    raw="$(printf '%s' "$SMOKES_ALL" | tr ' ' ',')"
  fi
  local old_ifs="$IFS"
  IFS=','
  # shellcheck disable=SC2086
  set -- $raw
  IFS="$old_ifs"
  for name in "$@"; do
    name="$(printf '%s' "$name" | tr -d ' ')"
    add_selected "$name"
  done
  ((${#SELECTED[@]})) || vl_die "no smoke selected"
}
resolve_selection

if [[ -z "$APP_INPUT" ]]; then
  APP_INPUT="$(vl_default_app)"
fi
vl_resolve_app "$APP_INPUT" >/dev/null
APP_BIN="$VL_APP_BIN"
APP_BUNDLE="$VL_APP_BUNDLE"

if [[ -z "$UDD_BASE" ]]; then
  UDD_BASE="$OUT/udd"
fi

DEFAULT_SOCK="$(vl_default_sock)"
SWITCH_SUPPORT=0
case "$AGENT_MODE" in
  auto)
    if vl_app_switch_support "$APP_BIN" "$APP_BUNDLE"; then
      SWITCH_SUPPORT=1
    fi
    ;;
  switch) SWITCH_SUPPORT=1 ;;
  local-state) SWITCH_SUPPORT=0 ;;
  *) vl_die "unknown --agent-mode: $AGENT_MODE (auto|switch|local-state)" ;;
esac
if ((!SWITCH_SUPPORT)) && [[ -n "$SOCK_OVERRIDE" && "$SOCK_OVERRIDE" != "$DEFAULT_SOCK" ]]; then
  vl_log "WARNING: this build has no --browseokay-agent-sock; falling back to $DEFAULT_SOCK"
  SOCK_OVERRIDE=""
fi
vl_log "agent channel mode: $AGENT_MODE (switch support: $SWITCH_SUPPORT)"

mkdir -p "$OUT" "$UDD_BASE"

preflight() {
  local major name script missing=0 tool
  major="$(vl_node_major "$NODE")"
  if ((major < 22)); then
    vl_die "node $("$NODE" --version) is too old for the smoke scripts"
  fi
  for name in "${SELECTED[@]}"; do
    script="$ROOT/scripts/$(smoke_script "$name")"
    if [[ ! -f "$script" ]]; then
      vl_log "missing smoke script: $script"
      missing=1
    fi
  done
  ((missing == 0)) || vl_die "smoke scripts missing under $ROOT/scripts"
  for name in agent-channel-client.mjs ego-bindings.mjs ego-errors.mjs; do
    [[ -f "$ROOT/helper/$name" ]] || vl_die "helper module missing: $ROOT/helper/$name"
  done
  for tool in osascript screencapture swift; do
    command -v "$tool" >/dev/null 2>&1 || vl_log "WARNING: '$tool' not found; UI assertions may fail"
  done
  local probe_udd="$OUT/preflight-udd"
  vl_safe_rm_rf "$probe_udd" >/dev/null 2>&1 || true
  vl_enable_agent_pref "$NODE" "$probe_udd"
  "$NODE" -e '
const fs = require("node:fs");
const data = JSON.parse(fs.readFileSync(process.argv[1], "utf8"));
process.exit(data?.browseokay?.agent_channel?.enabled === true ? 0 : 1);
' "$probe_udd/Local State" || vl_die "Local State pref seeding verification failed"
  vl_safe_rm_rf "$probe_udd" >/dev/null 2>&1 || true
  vl_log "app binary: $APP_BIN"
  vl_log "smokes: ${SELECTED[*]}"
  vl_log "udd base: $UDD_BASE"
  if ((SWITCH_SUPPORT)); then
    vl_log "agent channel: switches detected -> per-smoke socket under UDD_BASE"
  else
    vl_log "agent channel: build lacks the E2E switches -> Local State pref, socket $DEFAULT_SOCK"
  fi
  local sock
  sock="${SOCK_OVERRIDE:-$DEFAULT_SOCK}"
  if vl_probe_socket "$NODE" "$sock"; then
    vl_log "WARNING: something is already listening on $sock"
    if ((!CHECK_ONLY)); then
      vl_die "another Browseokay instance owns $sock; quit it before running smokes"
    fi
  fi
}

preflight

if ((CHECK_ONLY)); then
  printf '\n== PREFLIGHT OK (nothing launched) ==\n'
  printf 'app:       %s\n' "$APP_BIN"
  printf 'node:      %s\n' "$NODE"
  printf 'out:       %s\n' "$OUT"
  printf 'udd base:  %s\n' "$UDD_BASE"
  if ((SWITCH_SUPPORT)); then
    printf 'channel:   switch, per-smoke socket under %s/<smoke>/agent.sock\n' "$UDD_BASE"
  else
    printf 'channel:   local-state pref, socket %s\n' "$DEFAULT_SOCK"
  fi
  printf 'sock:      %s\n' "${SOCK_OVERRIDE:-auto}"
  printf 'smokes:\n'
  for name in "${SELECTED[@]}"; do
    printf '  %-8s %s\n' "$name" "$ROOT/scripts/$(smoke_script "$name")"
  done
  exit 0
fi

# ---------------------------------------------------------------------------
# Run
# ---------------------------------------------------------------------------
STAMP="$(vl_stamp)"
LOG_DIR="$OUT/$STAMP"
mkdir -p "$LOG_DIR"
SUMMARY="$LOG_DIR/summary.txt"
RESULT_JSON="$LOG_DIR/summary.json"
: >"$SUMMARY"

VL_APP_PID=""
CURRENT_UDD=""
CURRENT_SOCK=""

cleanup() {
  local code=$?
  trap - EXIT INT TERM
  if [[ -n "$VL_APP_PID" ]]; then
    vl_log "stopping app pid $VL_APP_PID"
    vl_stop_app "$VL_APP_PID" "$CURRENT_UDD" "$CURRENT_SOCK"
    VL_APP_PID=""
  fi
  if ((KEEP_UDD == 0)) && [[ -n "$CURRENT_UDD" ]]; then
    vl_safe_rm_rf "$CURRENT_UDD" >/dev/null 2>&1 || true
  fi
  exit "$code"
}
trap cleanup EXIT
trap 'exit 130' INT TERM

overall_rc=0
overall_failed=0
declare -a RESULT_LINES
RESULT_LINES=()

printf 'smoke      verdict  duration  log\n' | tee -a "$SUMMARY"

for name in "${SELECTED[@]}"; do
  script="$ROOT/scripts/$(smoke_script "$name")"
  dir="$LOG_DIR/$name"
  mkdir -p "$dir"
  udd="$UDD_BASE/$name"
  if [[ -n "$SOCK_OVERRIDE" ]]; then
    sock="$SOCK_OVERRIDE"
  elif ((SWITCH_SUPPORT)); then
    sock="$udd/agent.sock"
  else
    sock="$DEFAULT_SOCK"
  fi
  CURRENT_UDD="$udd"
  CURRENT_SOCK="$sock"
  SMOKE_FLAGS=()
  CHANNEL_METHOD="local-state"
  if ((SWITCH_SUPPORT)); then
    CHANNEL_METHOD="switch"
    SMOKE_FLAGS+=("--browseokay-enable-agent-channel" "--browseokay-agent-sock=$sock")
  fi
  # Camera/microphone permission smoke: this Mac has no real devices, so
  # getUserMedia would fail with NotFoundError and never raise a permission
  # request. Chromium's fake device flag provides a real device node to the
  # media stack (it is not a fake-UI switch).
  if [[ "$name" == "handoff" ]]; then
    SMOKE_FLAGS+=("--use-fake-device-for-media-stream")
  fi
  FALLBACK_SOCK=""
  if [[ "$sock" != "$DEFAULT_SOCK" ]]; then
    FALLBACK_SOCK="$DEFAULT_SOCK"
  fi

  if ((KEEP_UDD == 0)) && [[ -e "$udd" ]]; then
    vl_safe_rm_rf "$udd" >/dev/null 2>&1 || vl_die "could not clear isolated profile: $udd"
  fi

  if vl_probe_socket "$NODE" "$sock"; then
    vl_log "a Browseokay instance is already listening on $sock; cannot run $name"
    RESULT_LINES+=("$name|FAIL|0s|socket busy")
    overall_rc=1
    overall_failed=$((overall_failed + 1))
    continue
  fi

  vl_log "== smoke: $name (channel: $CHANNEL_METHOD, sock: $sock) =="
  START=$SECONDS
  # Launch exactly one Browseokay instance for this smoke. The phase1 smoke
  # scripts never start the app themselves; they only connect to the socket and
  # drive the UI with AppleScript/screencapture.
  if ((SWITCH_SUPPORT)); then
    if ((${#SMOKE_FLAGS[@]})); then
      vl_launch_app "$APP_BIN" "$udd" "$dir" "${SMOKE_FLAGS[@]}" >/dev/null
    fi
  else
    vl_enable_agent_pref "$NODE" "$udd"
    vl_launch_app "$APP_BIN" "$udd" "$dir" >/dev/null
  fi
  if ! WAITED="$(vl_wait_socket "$NODE" "$BOOT_TIMEOUT" "$sock" "$FALLBACK_SOCK")"; then
    if ((SWITCH_SUPPORT)); then
      vl_log "$name: switch launch produced no socket; retrying with Local State pref fallback"
      cp -f "$dir/app.err.log" "$dir/app-first-attempt.err.log" 2>/dev/null || true
      if [[ -n "${VL_APP_PID:-}" ]]; then
        vl_stop_app "$VL_APP_PID" "$udd" ""
        VL_APP_PID=""
      fi
      vl_enable_agent_pref "$NODE" "$udd"
      CHANNEL_METHOD="switch+local-state-fallback"
      if ((${#SMOKE_FLAGS[@]})); then
        vl_launch_app "$APP_BIN" "$udd" "$dir" "${SMOKE_FLAGS[@]}" >/dev/null
      fi
      if ! WAITED="$(vl_wait_socket "$NODE" "$BOOT_TIMEOUT" "$sock" "$FALLBACK_SOCK")"; then
        vl_log "socket for $name did not appear within ${BOOT_TIMEOUT}s"
        vl_tail_app "$dir" 60 >&2 || true
        if [[ -n "${VL_APP_PID:-}" ]]; then
          vl_stop_app "$VL_APP_PID" "$udd" "$sock"
          VL_APP_PID=""
        fi
        RESULT_LINES+=("$name|FAIL|$((SECONDS - START))s|no agent socket")
        overall_rc=1
        overall_failed=$((overall_failed + 1))
        continue
      fi
    else
      vl_log "socket for $name did not appear within ${BOOT_TIMEOUT}s"
      vl_tail_app "$dir" 60 >&2 || true
      if [[ -n "${VL_APP_PID:-}" ]]; then
        vl_stop_app "$VL_APP_PID" "$udd" "$sock"
        VL_APP_PID=""
      fi
      RESULT_LINES+=("$name|FAIL|$((SECONDS - START))s|no agent socket")
      overall_rc=1
      overall_failed=$((overall_failed + 1))
      continue
    fi
  fi
  sock="$WAITED"
  CURRENT_SOCK="$sock"
  vl_log "$name: socket ready ($CHANNEL_METHOD), running $script"

  set +e
  BROWSEOKAY_AGENT_SOCK="$sock" \
    BROWSEOKAY_SMOKE_OUT="$dir/artifacts" \
    BROWSEOKAY_SMOKE_APP_PID="${VL_APP_PID:-}" \
    "$NODE" "$script" >"$dir/smoke.log" 2>&1
  rc=$?
  set -e
  dur=$((SECONDS - START))

  vl_stop_app "$VL_APP_PID" "$udd" "$sock"
  VL_APP_PID=""
  if ! vl_wait_socket_gone "$NODE" "$sock" 15; then
    vl_log "WARNING: socket $sock still accepts connections after stopping $name"
  fi
  if ((KEEP_UDD == 0)); then
    vl_safe_rm_rf "$udd" >/dev/null 2>&1 || true
  fi

  verdict="PASS"
  detail=""
  if [[ $rc -ne 0 ]]; then
    verdict="FAIL"
    detail="exit $rc"
  fi
  if [[ -f "$dir/artifacts/results.json" ]]; then
    parsed="$("$NODE" -e '
const fs = require("node:fs");
try {
  const data = JSON.parse(fs.readFileSync(process.argv[1], "utf8"));
  const results = data.results || [];
  const failed = results.filter((item) => item && item.ok === false);
  const skipped = results.filter((item) => item && item.skipped);
  const skippedText = skipped.map((item) => `${item.name}(${item.reason || "skip"})`).join(",");
  console.log(`${data.verdict || "UNKNOWN"}\t${failed.length}\t${failed.map((f) => f.name).join(",")}\t${skippedText}`);
} catch (error) {
  console.log(`UNREADABLE\t0\t${error.message}\t`);
}
' "$dir/artifacts/results.json" 2>/dev/null || true)"
    json_verdict="$(printf '%s' "$parsed" | cut -f1)"
    json_failed="$(printf '%s' "$parsed" | cut -f3)"
    json_skipped="$(printf '%s' "$parsed" | cut -f4)"
    if [[ "$json_verdict" == "FAIL" || "$json_verdict" == "UNREADABLE" ]]; then
      verdict="FAIL"
    fi
    if [[ -n "$json_failed" ]]; then
      detail="$json_failed"
    elif [[ -z "$detail" && "$json_verdict" != "PASS" ]]; then
      detail="$json_verdict"
    fi
    if [[ -n "$json_skipped" ]]; then
      detail="${detail:+$detail; }skipped=$json_skipped"
    fi
  elif [[ $rc -eq 0 ]]; then
    verdict="FAIL"
    detail="no results.json"
  fi

  if [[ "$verdict" == "PASS" ]]; then
    vl_log "$name: PASS (${dur}s)"
  else
    vl_log "$name: FAIL (${dur}s) ${detail}"
    tail -n 40 "$dir/smoke.log" >&2 || true
    overall_rc=1
    overall_failed=$((overall_failed + 1))
  fi
  RESULT_LINES+=("$name|$verdict|${dur}s|$detail")
  printf '%-10s %-8s %-9s %s\n' "$name" "$verdict" "${dur}s" "$dir/smoke.log" | tee -a "$SUMMARY"
done

printf '\n== Browseokay smoke result ==\n' | tee -a "$SUMMARY"
printf '  app:     %s\n' "$APP_BIN" | tee -a "$SUMMARY"
printf '  out:     %s\n' "$LOG_DIR" | tee -a "$SUMMARY"
printf '  total:   %s\n' "${#SELECTED[@]}" | tee -a "$SUMMARY"
printf '  failed:  %s\n' "$overall_failed" | tee -a "$SUMMARY"

vl_write_json "$RESULT_JSON" \
  "app=$APP_BIN" \
  "node=$NODE" \
  "out=$LOG_DIR" \
  "rc=$overall_rc" \
  "failed=$overall_failed" \
  "total=${#SELECTED[@]}" \
  "smokes=$(printf '%s;' "${RESULT_LINES[@]}")" \
  "at_end=$(date '+%Y-%m-%d %H:%M:%S %z')" || vl_log "WARNING: could not write $RESULT_JSON"

if ((overall_rc == 0)); then
  printf '\nSMOKES: PASS (%s/%s)\n' "${#SELECTED[@]}" "${#SELECTED[@]}"
  exit 0
fi
printf '\nSMOKES: FAIL (%s/%s failed)\n' "$overall_failed" "${#SELECTED[@]}"
exit 1
