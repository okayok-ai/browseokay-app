#!/usr/bin/env bash
# Launch Browseokay for AgentChannel smoke with Chrome-like proxy behavior.
#
# Default: inherit macOS system HTTP(S)/SOCKS proxy (NO --no-proxy-server).
# Under Clash fake-ip, Chromium must use the system/HTTP proxy so CONNECT
# goes through Clash; DIRECT to 198.18.x hangs HTTPS.
#
# Env:
#   BROWSEOKAY_APP          Browseokay binary (default: out/Release app)
#   BROWSEOKAY_USER_DATA    --user-data-dir (default: /tmp/browseokay-smoke-udd)
#   BROWSEOKAY_PROXY_MODE   inherit|explicit|off
#                           inherit  = no proxy flags (system proxy; like Chrome)
#                           explicit = pass --proxy-server from scutil / env
#                           off      = --no-proxy-server (escape hatch only)
#   BROWSEOKAY_PROXY_SERVER override for explicit mode (e.g. http://127.0.0.1:7897)
#   BROWSEOKAY_EXTRA_ARGS   extra Chromium flags (space-separated; careful with quoting)
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
# Prefer Data1 Release build used on this Mini; fall back to env.sh ZT2T layout.
DEFAULT_APP="/Volumes/Data1/workspace/okayok/chromium/src/out/Release/Browseokay.app/Contents/MacOS/Browseokay"
APP="${BROWSEOKAY_APP:-$DEFAULT_APP}"
UDD="${BROWSEOKAY_USER_DATA:-/tmp/browseokay-smoke-udd}"
LOGDIR="${BROWSEOKAY_SMOKE_LOGDIR:-/tmp/browseokay-smoke-logs}"
SOCK="${BROWSEOKAY_AGENT_SOCK:-$HOME/Library/Application Support/Browseokay/agent.sock}"
PROXY_MODE="${BROWSEOKAY_PROXY_MODE:-inherit}"
NODE="${BROWSEOKAY_NODE:-${NODE:-node}}"

mkdir -p "$LOGDIR" "$UDD"

if [[ ! -x "$APP" ]]; then
  echo "launch-browseokay-smoke: Browseokay binary missing: $APP" >&2
  exit 127
fi

# Read macOS system HTTPS/HTTP proxy (Clash Verge sysproxy → 127.0.0.1:7897).
read_system_proxy_server() {
  if [[ -n "${BROWSEOKAY_PROXY_SERVER:-}" ]]; then
    printf '%s\n' "$BROWSEOKAY_PROXY_SERVER"
    return 0
  fi
  local dict https_en http_en host port
  dict="$(scutil --proxy 2>/dev/null || true)"
  [[ -n "$dict" ]] || return 1
  https_en="$(printf '%s\n' "$dict" | awk '/HTTPSEnable/ {print $3; exit}')"
  http_en="$(printf '%s\n' "$dict" | awk '/HTTPEnable/ {print $3; exit}')"
  if [[ "$https_en" == "1" ]]; then
    host="$(printf '%s\n' "$dict" | awk '/HTTPSProxy/ {print $3; exit}')"
    port="$(printf '%s\n' "$dict" | awk '/HTTPSPort/ {print $3; exit}')"
  elif [[ "$http_en" == "1" ]]; then
    host="$(printf '%s\n' "$dict" | awk '/HTTPProxy/ {print $3; exit}')"
    port="$(printf '%s\n' "$dict" | awk '/HTTPPort/ {print $3; exit}')"
  else
    return 1
  fi
  [[ -n "$host" && -n "$port" ]] || return 1
  printf 'http://%s:%s\n' "$host" "$port"
}

kill_browseokay() {
  pkill -f "Browseokay.app/Contents/MacOS/Browseokay" 2>/dev/null || true
  pkill -f "user-data-dir=$UDD" 2>/dev/null || true
  sleep 1
  pkill -9 -f "user-data-dir=$UDD" 2>/dev/null || true
  sleep 1
  rm -f "$SOCK"
}

proxy_args=()
case "$PROXY_MODE" in
  inherit)
    # Intentionally empty — Chromium ProxyConfigServiceMac follows system proxy.
    ;;
  explicit)
    server="$(read_system_proxy_server || true)"
    if [[ -z "${server:-}" ]]; then
      echo "launch-browseokay-smoke: explicit mode but no system/env proxy" >&2
      exit 2
    fi
    proxy_args+=(--proxy-server="$server" --proxy-bypass-list="<-loopback>")
    echo "proxy explicit: $server"
    ;;
  off)
    proxy_args+=(--no-proxy-server)
    echo "proxy off: --no-proxy-server (escape hatch; breaks Clash fake-ip)"
    ;;
  *)
    echo "launch-browseokay-smoke: unknown BROWSEOKAY_PROXY_MODE=$PROXY_MODE" >&2
    exit 2
    ;;
esac

# Extra args from env (word-split intentionally for simple flags).
extra_args=()
if [[ -n "${BROWSEOKAY_EXTRA_ARGS:-}" ]]; then
  # shellcheck disable=SC2206
  extra_args=($BROWSEOKAY_EXTRA_ARGS)
fi

kill_browseokay

# Assemble argv so empty proxy/extra arrays stay compatible with `set -u`.
launch_cmd=(
  "$APP"
  --user-data-dir="$UDD"
  --no-first-run
  --no-default-browser-check
  --disable-features=SessionRestoreInfobar
)
if ((${#proxy_args[@]})); then
  launch_cmd+=("${proxy_args[@]}")
fi
if ((${#extra_args[@]})); then
  launch_cmd+=("${extra_args[@]}")
fi
if (($#)); then
  launch_cmd+=("$@")
fi

# Keep parent alive so SIGHUP does not kill the browser.
# EncryptSessionStorage stays on. Keychain queries fail closed if UI auth
# would block startup (crypto/apple/keychain_v2.mm). SessionRestoreInfobar
# stays disabled so a restored window is not covered by that infobar.
nohup "${launch_cmd[@]}" \
  >"$LOGDIR/chrome-out.log" 2>"$LOGDIR/chrome-err.log" &
echo $! >"$LOGDIR/chrome.pid"
echo "launched pid=$(cat "$LOGDIR/chrome.pid") proxy_mode=$PROXY_MODE udd=$UDD"

deadline=$((SECONDS + 90))
while (( SECONDS < deadline )); do
  if [[ -S "$SOCK" ]]; then
    if "$NODE" -e "const n=require('net');const s=n.createConnection(process.argv[1]);s.on('connect',()=>{s.end();process.exit(0)});s.on('error',()=>process.exit(1))" "$SOCK"; then
      echo "sock ready: $SOCK"
      exit 0
    fi
  fi
  sleep 0.4
done

echo "launch-browseokay-smoke: sock wait failed" >&2
tail -80 "$LOGDIR/chrome-err.log" 2>/dev/null || true
exit 1
