#!/usr/bin/env bash
# Shared helpers for the Browseokay acceptance harness.
#
# Sourced by:
#   scripts/run-ego-e2e.sh   official ego-browser real-browser E2E
#   scripts/run-smokes.sh    phase1-*.smoke.mjs suite
#   scripts/capture-ui.sh    window screenshots for UI comparison
#
# macOS / bash 3.2 compatible: no associative arrays, no mapfile, no ${var,,}.
# Never launches a GUI by itself; callers decide when that is allowed.
#
# Conventions:
#   * diagnostics go to stderr via vl_log, machine-readable values go to stdout.
#   * functions that need to return several values set VL_* variables instead.
#   * VL_NODE must be set by the caller (use vl_find_node).

if [[ "${BASH_SOURCE[0]}" == "$0" ]]; then
  echo "verify-lib.sh is meant to be sourced, not executed" >&2
  exit 2
fi

if [[ -n "${VL_LIB_LOADED:-}" ]]; then
  return 0
fi
VL_LIB_LOADED=1

VL_DEFAULT_APP_SRC="${CHROMIUM_SRC:-/Volumes/Data1/workspace/okayok/chromium/src}"
VL_DEFAULT_EGO_PKG="${EGO_BROWSER_PKG:-/Volumes/Data1/workspace/okayok/browseokay-agent/package/ego-browser}"

vl_log() {
  printf '[%s] %s\n' "$(date '+%H:%M:%S')" "$*" >&2
}

vl_die() {
  printf '[%s] FATAL: %s\n' "$(date '+%H:%M:%S')" "$*" >&2
  exit 1
}

vl_stamp() {
  date '+%Y%m%d-%H%M%S'
}

# Locate a usable node binary. Prints its path and sets VL_NODE.
# Call in the current shell (not via $(...)), so vl_die can abort the run.
vl_find_node() {
  local cand
  if [[ -n "${BROWSEOKAY_NODE:-}" ]]; then
    [[ -x "$BROWSEOKAY_NODE" ]] || vl_die "BROWSEOKAY_NODE is not executable: $BROWSEOKAY_NODE"
    VL_NODE="$BROWSEOKAY_NODE"
    printf '%s\n' "$VL_NODE"
    return 0
  fi
  if command -v node >/dev/null 2>&1; then
    VL_NODE="$(command -v node)"
    printf '%s\n' "$VL_NODE"
    return 0
  fi
  for cand in \
    "$HOME"/.nvm/versions/node/*/bin/node \
    /opt/homebrew/bin/node \
    /usr/local/bin/node \
    /usr/bin/node; do
    if [[ -x "$cand" ]]; then
      VL_NODE="$cand"
      printf '%s\n' "$VL_NODE"
      return 0
    fi
  done
  vl_die "node not found (set BROWSEOKAY_NODE or put node on PATH)"
}

vl_node_major() {
  "$1" -p 'process.versions.node.split(".")[0]'
}

# Default dev build; explicit --app/BROWSEOKAY_APP wins.
vl_default_app() {
  local cand
  for cand in \
    "${BROWSEOKAY_APP:-}" \
    "$VL_DEFAULT_APP_SRC/out/Release/Browseokay.app" \
    "$VL_DEFAULT_APP_SRC/out/Dist/Browseokay.app" \
    "/Applications/Browseokay.app"; do
    if [[ -n "$cand" && -d "$cand" ]]; then
      printf '%s\n' "$cand"
      return 0
    fi
  done
  printf '%s\n' "$VL_DEFAULT_APP_SRC/out/Release/Browseokay.app"
}

# Resolve an .app bundle or a Mach-O binary. Prints the executable path and sets
# VL_APP_BIN (executable) / VL_APP_BUNDLE (bundle dir or empty).
vl_resolve_app() {
  local input="$1" bin bundle
  [[ -e "$input" ]] || vl_die "app path does not exist: $input"
  if [[ -d "$input" && "$input" == *.app ]]; then
    bundle="$input"
  elif [[ "$input" == *.app/* ]]; then
    bundle="${input%%.app/*}.app"
  elif [[ -x "$input" ]]; then
    VL_APP_BUNDLE=""
    VL_APP_BIN="$input"
    printf '%s\n' "$input"
    return 0
  else
    vl_die "not a .app bundle or executable: $input"
  fi
  bin="$bundle/Contents/MacOS/Browseokay"
  if [[ ! -x "$bin" ]]; then
    bin="$(find "$bundle/Contents/MacOS" -maxdepth 1 -type f -perm -111 2>/dev/null | head -1)"
  fi
  [[ -n "$bin" && -x "$bin" ]] || vl_die "no executable under $bundle/Contents/MacOS"
  VL_APP_BUNDLE="$bundle"
  VL_APP_BIN="$bin"
  printf '%s\n' "$bin"
}

# Resolve the agent CLI (helper). "auto" searches the packaged locations from
# task-7 (Contents/Helpers/browseokay-agent/, Contents/Resources/...), then the
# in-repo helper. Prints the CLI path and sets VL_CLI_PATH.
vl_resolve_cli() {
  local requested="$1" bundle="$2" repo_root="$3" cand
  VL_CLI_PATH=""
  if [[ -n "${BROWSEOKAY_HELPER:-}" && "$requested" != "auto" ]]; then
    requested="$BROWSEOKAY_HELPER"
  fi
  if [[ "$requested" != "auto" ]]; then
    [[ -e "$requested" ]] || vl_die "agent CLI does not exist: $requested"
    [[ -x "$requested" ]] || vl_die "agent CLI is not executable: $requested"
    VL_CLI_PATH="$requested"
    printf '%s\n' "$VL_CLI_PATH"
    return 0
  fi
  if [[ -n "$bundle" ]]; then
    for cand in \
      "$bundle/Contents/Helpers/browseokay-agent/browseokay-browser" \
      "$bundle/Contents/Resources/browseokay-agent/browseokay-browser" \
      "$bundle/Contents/Resources/helper/browseokay-browser" \
      "$bundle/Contents/Helpers/browseokay-browser"; do
      if [[ -x "$cand" ]]; then
        VL_CLI_PATH="$cand"
        printf '%s\n' "$VL_CLI_PATH"
        return 0
      fi
    done
  fi
  cand="$repo_root/helper/browseokay-browser"
  [[ -x "$cand" ]] || vl_die "no agent CLI found (pass --cli PATH)"
  VL_CLI_PATH="$cand"
  printf '%s\n' "$VL_CLI_PATH"
}

# Node bundled with the packaged app, if any (task-7 layout). Empty otherwise.
vl_find_bundled_node() {
  local bundle="$1" cand
  [[ -n "$bundle" ]] || return 1
  for cand in \
    "$bundle/Contents/Helpers/browseokay-agent/node" \
    "$bundle/Contents/Helpers/browseokay-agent/bin/node" \
    "$bundle/Contents/Frameworks/node/bin/node"; do
    if [[ -x "$cand" ]]; then
      printf '%s\n' "$cand"
      return 0
    fi
  done
  return 1
}

vl_default_sock() {
  printf '%s\n' "$HOME/Library/Application Support/Browseokay/agent.sock"
}

# Enable the Local State master switch that starts AgentChannel on launch.
# The pref is browseokay.agent_channel.enabled (browseokay_agent_service.h),
# registered in Local State, default false.
vl_enable_agent_pref() {
  local node="$1"
  local udd="$2"
  local state="$udd/Local State"
  mkdir -p "$udd"
  "$node" -e '
const fs = require("node:fs");
const path = require("node:path");
const file = process.argv[1];
let data = {};
try {
  const raw = fs.readFileSync(file, "utf8");
  if (raw.trim()) data = JSON.parse(raw);
} catch (error) {
  if (error && error.code !== "ENOENT") {
    console.error(`warning: re-seeding unreadable Local State (${error.message})`);
  }
  data = {};
}
if (typeof data !== "object" || data === null || Array.isArray(data)) data = {};
data.browseokay = data.browseokay || {};
data.browseokay.agent_channel = data.browseokay.agent_channel || {};
data.browseokay.agent_channel.enabled = true;
fs.mkdirSync(path.dirname(file), { recursive: true });
fs.writeFileSync(file, JSON.stringify(data, null, 2) + "\n");
' "$state" || vl_die "failed to write agent pref into $state"
  "$node" -e '
const fs = require("node:fs");
const data = JSON.parse(fs.readFileSync(process.argv[1], "utf8"));
if (data?.browseokay?.agent_channel?.enabled !== true) {
  console.error("browseokay.agent_channel.enabled readback is not true");
  process.exit(1);
}
' "$state" || vl_die "agent pref readback failed: $state"
}

# True (exit 0) when something accepts connections on the unix socket.
vl_probe_socket() {
  local node="$1" sock="$2"
  [[ -S "$sock" ]] || return 1
  "$node" -e '
const net = require("node:net");
const sock = process.argv[1];
const client = net.createConnection(sock);
client.setTimeout(2000);
client.on("connect", () => { client.end(); process.exit(0); });
client.on("timeout", () => { client.destroy(); process.exit(1); });
client.on("error", () => process.exit(1));
' "$sock" 2>/dev/null
}

# Wait for the AgentChannel socket. Prints the socket that answered.
#   $1 node, $2 timeout seconds, $3 primary socket, [$4 fallback socket]
# $4 exists because pre-fix kernels hardcode ~/Library/.../agent.sock and
# ignore BROWSEOKAY_AGENT_SOCK; if only the fallback answers, it is returned so
# the helper can be pointed at the socket that actually exists.
vl_wait_socket() {
  local node="$1" timeout_s="$2" primary="$3" fallback="${4:-}"
  local deadline chosen="" last_note=0
  deadline=$((SECONDS + timeout_s))
  vl_log "waiting for agent socket: $primary${fallback:+ (fallback: $fallback)} (timeout ${timeout_s}s)"
  while ((SECONDS < deadline)); do
    if vl_probe_socket "$node" "$primary"; then
      chosen="$primary"
      break
    fi
    if [[ -n "$fallback" ]] && vl_probe_socket "$node" "$fallback"; then
      chosen="$fallback"
      vl_log "WARNING: app ignored BROWSEOKAY_AGENT_SOCK and listened on $fallback"
      break
    fi
    if [[ -n "${VL_APP_PID:-}" ]] && ! kill -0 "$VL_APP_PID" 2>/dev/null; then
      vl_log "app process $VL_APP_PID exited while waiting for the socket"
      return 3
    fi
    if (((SECONDS - last_note) >= 10)); then
      last_note=$SECONDS
      vl_log "still waiting (${SECONDS}s elapsed)"
    fi
    sleep 1
  done
  [[ -n "$chosen" ]] || return 1
  VL_SOCK="$chosen"
  printf '%s\n' "$chosen"
}

# Wait for the socket to stop accepting connections (previous app fully gone).
vl_wait_socket_gone() {
  local node="$1" sock="$2" timeout_s="${3:-15}"
  local deadline
  deadline=$((SECONDS + timeout_s))
  while ((SECONDS < deadline)); do
    vl_probe_socket "$node" "$sock" || return 0
    sleep 0.5
  done
  return 1
}

# Launch the app detached from SIGHUP (nohup) with an isolated profile.
# Prints the pid; sets VL_APP_PID.
vl_launch_app() {
  local bin="$1" udd="$2" logdir="$3"
  shift 3
  local -a cmd
  mkdir -p "$udd" "$logdir"
  cmd=("$bin" "--user-data-dir=$udd" "--no-first-run" "--no-default-browser-check")
  if (($#)); then
    cmd+=("$@")
  fi
  : >"$logdir/app.out.log"
  : >"$logdir/app.err.log"
  nohup "${cmd[@]}" >"$logdir/app.out.log" 2>"$logdir/app.err.log" &
  VL_APP_PID=$!
  printf '%s\n' "$VL_APP_PID"
}

# Terminate one app instance: its pid, children scoped to the isolated
# user-data-dir, and a stale socket if nothing answers on it.
# Never touches Browseokay instances outside this user-data-dir.
vl_stop_app() {
  local pid="${1:-}" udd="${2:-}" sock="${3:-}"
  local i=0
  if [[ -n "$pid" ]] && kill -0 "$pid" 2>/dev/null; then
    kill -TERM "$pid" 2>/dev/null || true
    while kill -0 "$pid" 2>/dev/null && ((i < 20)); do
      sleep 0.5
      i=$((i + 1))
    done
    kill -KILL "$pid" 2>/dev/null || true
  fi
  if [[ -n "$udd" ]]; then
    pkill -TERM -f -- "user-data-dir=$udd" 2>/dev/null || true
    sleep 0.5
    pkill -KILL -f -- "user-data-dir=$udd" 2>/dev/null || true
  fi
  if [[ -n "$sock" && -S "$sock" ]]; then
    if ! vl_probe_socket "${VL_NODE:-node}" "$sock"; then
      rm -f "$sock" 2>/dev/null || true
    fi
  fi
}

vl_tail_app() {
  local logdir="$1" lines="${2:-60}" f
  for f in "$logdir/app.err.log" "$logdir/app.out.log"; do
    [[ -s "$f" ]] || continue
    printf -- '--- tail -n %s %s ---\n' "$lines" "$f"
    tail -n "$lines" "$f" | sed 's/^/  /'
  done
}

# Remove a temp dir only when it is safely inside /tmp (or $TMPDIR).
vl_safe_rm_rf() {
  local path="$1"
  case "$path" in
    "" | "/" | "$HOME" | "$HOME/" | "/tmp" | "/tmp/" | "/Users")
      vl_log "refusing to remove unsafe path: '$path'"
      return 1
      ;;
  esac
  case "$path" in
    /tmp/* | "${TMPDIR:-/tmp}"*)
      rm -rf "$path"
      ;;
    *)
      vl_log "keeping $path (outside /tmp); remove it manually if needed"
      return 1
      ;;
  esac
}

# Write one flat JSON object. Usage: vl_write_json DEST key=value key=value...
# Integer-looking values for rc/passed/failed/skipped/duration_ms are coerced.
vl_write_json() {
  local dest="$1"
  shift
  "${VL_NODE:-node}" -e '
const fs = require("node:fs");
const [dest, ...pairs] = process.argv.slice(1);
const obj = { at: new Date().toISOString() };
for (const pair of pairs) {
  const at = pair.indexOf("=");
  const key = at === -1 ? pair : pair.slice(0, at);
  const value = at === -1 ? "" : pair.slice(at + 1);
  obj[key] = value;
}
for (const key of ["rc", "passed", "failed", "skipped", "total", "duration_ms", "window_count"]) {
  if (Object.prototype.hasOwnProperty.call(obj, key) && /^-?\d+$/.test(obj[key])) {
    obj[key] = Number(obj[key]);
  }
}
fs.writeFileSync(dest, JSON.stringify(obj, null, 2) + "\n");
' "$dest" "$@"
}

vl_sha() {
  if command -v shasum >/dev/null 2>&1; then
    shasum -a 256 "$1" | awk '{print $1}'
  elif command -v sha256sum >/dev/null 2>&1; then
    sha256sum "$1" | awk '{print $1}'
  else
    printf 'unavailable\n'
  fi
}

# True (exit 0) when the app binary was linked with the E2E AgentChannel
# switches (--browseokay-enable-agent-channel / --browseokay-agent-sock).
# Static check only: strings are searched in the executable and, for component
# builds / packaged bundles, in the linked dylibs. Old artifacts lack them and
# must fall back to seeding the Local State pref.
vl_app_switch_support() {
  local bin="$1" bundle="$2" outdir f
  if LC_ALL=C grep -a -m1 -q -F "browseokay-enable-agent-channel" "$bin" 2>/dev/null; then
    return 0
  fi
  if [[ -n "$bundle" ]]; then
    outdir="$(cd "$bundle/.." && pwd)"
    for f in "$outdir/libchrome_dll.dylib" "$outdir/libbrowser_ui_views.dylib"; do
      if [[ -f "$f" ]] && LC_ALL=C grep -a -m1 -q -F "browseokay-enable-agent-channel" "$f" 2>/dev/null; then
        return 0
      fi
    done
    while IFS= read -r f; do
      [[ -n "$f" ]] || continue
      if LC_ALL=C grep -a -m1 -q -F "browseokay-enable-agent-channel" "$f" 2>/dev/null; then
        return 0
      fi
    done < <(find "$bundle/Contents" -maxdepth 8 -type f \( -name "*.dylib" -o -perm -111 \) 2>/dev/null | head -60)
  fi
  return 1
}

# Split an upstream E2E log into per-case failure logs.
#   $1 log file, $2 out dir, $3 case-names file (one upstream name per line),
#   $4 optional app stderr log (tail appended to each failure log)
# Writes <out>/fail-<slug>.log and prints the failed case names (one per line).
# Keeps the helper stderr interleaved in the case block plus the app tail.
vl_e2e_failure_logs() {
  local node="${VL_NODE:-node}"
  "$node" -e '
const fs = require("node:fs");
const path = require("node:path");
const [logPath, outDir, namesPath, appErrPath] = process.argv.slice(1);
const known = new Set(
  fs.readFileSync(namesPath, "utf8").split("\n").map((s) => s.trim()).filter(Boolean),
);
const lines = fs.readFileSync(logPath, "utf8").split(/\r?\n/);
const blocks = new Map();
let current = null;
const failed = [];
const seen = new Set();
for (const line of lines) {
  const start = /^-- (.+)$/.exec(line);
  if (start && known.has(start[1])) {
    current = start[1];
    if (!blocks.has(current)) blocks.set(current, []);
  }
  const fail = /^\[FAIL\] (.+?) \(/.exec(line);
  if (fail) {
    const name = fail[1];
    // "cleanup" is the runner post-suite cleanup task, not a real case.
    if (name !== "cleanup" && !seen.has(name)) {
      seen.add(name);
      failed.push(name);
    }
  }
  if (current) blocks.get(current).push(line);
}
const appTail = appErrPath && fs.existsSync(appErrPath)
  ? fs.readFileSync(appErrPath, "utf8").split(/\r?\n/).slice(-40).join("\n")
  : "";
for (const name of failed) {
  const slug = name.replace(/[^A-Za-z0-9._-]+/g, "-").replace(/^-+|-+$/g, "") || "case";
  const dest = path.join(outDir, `fail-${slug}.log`);
  const block = blocks.get(name) || ["(no captured block for this case)"];
  const tail = block.slice(-180);
  const body = [
    `== case: ${name}`,
    `== log: ${logPath}`,
    ...tail,
    "",
    "== app stderr tail ==",
    appTail || "(empty)",
    "",
  ].join("\n");
  fs.writeFileSync(dest, body);
}
process.stdout.write(failed.join("\n"));
' "$1" "$2" "$3" "${4:-}" 2>/dev/null || true
}

# Filename-safe slug used for per-case failure logs.
vl_slug() {
  printf '%s' "$1" | tr -cs 'A-Za-z0-9._-' '-' | sed -e 's/^-*//' -e 's/-*$//'
}
