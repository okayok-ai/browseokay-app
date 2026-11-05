#!/usr/bin/env bash
# Browseokay acceptance: run the official ego-browser real-browser E2E suite
# against a Browseokay.app build through the local helper (AgentChannel UDS).
#
# What it does:
#   1. preflight: app/helper/node/npm/E2E package checks (static, no GUI)
#   2. seeds the isolated profile's Local State with
#      browseokay.agent_channel.enabled=true (AgentChannel is default-off)
#   3. launches Browseokay with --user-data-dir (nohup, isolated profile);
#      E2E default is --no-proxy-server (fixture is 127.0.0.1/localhost; system
#      proxies such as Clash can stall local loads). Use --proxy-mode inherit
#      to keep the system proxy + a loopback bypass list.
#   4. waits for ~/Library/Application Support/Browseokay/agent.sock
#   5. runs the upstream E2E runner with EGO_BROWSER_REAL_E2E_CLI=<helper>,
#      EGO_BROWSER_REAL_E2E_FORCE=1 and EGO_BROWSER_REAL_E2E_ONLY=<JSON array>
#   6. records PASS/FAIL, logs and failure tails under /tmp/browseokay-e2e/
#   7. stops the app it started and clears a stale socket (never touches other
#      Browseokay instances or the user's profile)
#
# Examples:
#   scripts/run-ego-e2e.sh --check
#   scripts/run-ego-e2e.sh --app out/Release/Browseokay.app
#   scripts/run-ego-e2e.sh --cases '["navigation","keyboard"]' --keep
#   scripts/run-ego-e2e.sh --cases '["page-dialogs","page-download"]' --keep
#   scripts/run-ego-e2e.sh --all --out /tmp/browseokay-e2e-full
#
# Case names are the upstream names ("navigation helpers", ...), or the aliases
# listed by --list-cases. Without --cases the default is navigation+keyboard.
#
# Note: the current kernel hardcodes the socket path (agent_channel_server.cc
# DefaultSocketPath) and ignores BROWSEOKAY_AGENT_SOCK. Pass --sock only when
# the build under test supports an override; otherwise the script falls back to
# the default path and points the helper at whatever actually answered.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
# shellcheck source=verify-lib.sh
source "$SCRIPT_DIR/verify-lib.sh"

EGO_PKG="${EGO_BROWSER_PKG:-$VL_DEFAULT_EGO_PKG}"
OUT="${BROWSEOKAY_E2E_OUT:-/tmp/browseokay-e2e}"
APP_INPUT=""
CLI_INPUT=""
NODE_INPUT=""
UDD=""
SOCK=""
CASES_RAW=""
CASES_GIVEN=0
KEEP=0
KEEP_UDD=0
SKIP_BUILD=0
SKIP_HELPER_PROBE=0
CHECK_ONLY=0
LIST_CASES=0
LIST_ALIASES=0
BOOT_TIMEOUT=180
LOOPBACK_BYPASS=1
AGENT_MODE="${BROWSEOKAY_E2E_AGENT_MODE:-auto}"
PROXY_MODE="${BROWSEOKAY_E2E_PROXY_MODE:-off}"
NO_PREREQ="${BROWSEOKAY_E2E_NO_PREREQ:-0}"
APP_ARGS=()

usage() {
  cat <<'USAGE'
Usage: run-ego-e2e.sh [options] [-- extra chromium flags]

  --app PATH        Browseokay .app bundle or Mach-O binary
                    (default: $BROWSEOKAY_APP, out/Release, out/Dist,
                    /Applications/Browseokay.app)
  --cli PATH|auto   agent helper CLI (default: repo helper/browseokay-browser;
                    auto = packaged locations inside the app bundle)
  --node PATH       node binary (default: BROWSEOKAY_NODE, then PATH)
  --cases JSON      JSON array of cases/aliases, e.g. '["navigation","keyboard"]'
                    (default when omitted: environment initialization,
                    task spaces and control, navigation helpers,
                    keyboard and file helpers, keyboard regression,
                    Page keyboard interface)
                    For subset runs the prerequisite case "environment
                    initialization" is prepended automatically (it creates the
                    task space other cases reuse); --no-prereq disables that.
  --all             run the complete upstream suite (no ONLY filter)
  --keep            EGO_BROWSER_REAL_E2E_KEEP=1 (keep task spaces after the run)
  --udd PATH        isolated --user-data-dir (default: OUT/udd)
  --sock PATH       expected agent.sock (default: $BROWSEOKAY_AGENT_SOCK or
                    ~/Library/Application Support/Browseokay/agent.sock)
  --out DIR         output dir (default: $BROWSEOKAY_E2E_OUT or /tmp/browseokay-e2e)
  --boot-timeout S  seconds to wait for the agent socket (default: 180)
  --skip-build      reuse the existing SDK build (EGO_BROWSER_REUSE_BUILD=1)
  --skip-helper-probe
                    skip the helper user-script probe (dynamic import check)
  --no-prereq       do not auto-add the "environment initialization" case
  --proxy-mode MODE off | inherit (default: off)
                    off = launch with --no-proxy-server (the E2E fixture is
                    127.0.0.1/localhost; system proxies such as Clash/TUN can
                    stall local loads)
                    inherit = system proxy + --proxy-bypass-list=127.0.0.1;localhost
  --no-loopback-bypass
                    inherit mode only: do not add the loopback bypass list
  --agent-mode MODE auto | switch | local-state (default: auto)
                    auto: use --browseokay-enable-agent-channel +
                    --browseokay-agent-sock when the build has them (strings
                    probe), else seed the Local State pref and use the default
                    socket. switch/local-state force one path.
  --keep-udd        keep the isolated profile after the run
  --check           preflight only: validate everything, launch nothing
  --list-cases      print upstream case names and exit
  --list-aliases    print friendly aliases and exit
  -h, --help        this help

Environment:
  BROWSEOKAY_APP, BROWSEOKAY_HELPER, BROWSEOKAY_NODE, BROWSEOKAY_AGENT_SOCK,
  EGO_BROWSER_PKG, BROWSEOKAY_E2E_OUT, EGO_BROWSER_REAL_E2E_ONLY (pass-through)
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
    --node)
      vl_need_arg "$@"
      NODE_INPUT="$2"
      shift 2
      ;;
    --cases)
      vl_need_arg "$@"
      CASES_RAW="$2"
      CASES_GIVEN=1
      shift 2
      ;;
    --all)
      CASES_GIVEN=1
      CASES_RAW="__ALL__"
      shift
      ;;
    --keep)
      KEEP=1
      shift
      ;;
    --udd)
      vl_need_arg "$@"
      UDD="$2"
      shift 2
      ;;
    --sock)
      vl_need_arg "$@"
      SOCK="$2"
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
    --skip-build)
      SKIP_BUILD=1
      shift
      ;;
    --skip-helper-probe)
      SKIP_HELPER_PROBE=1
      shift
      ;;
    --no-prereq)
      NO_PREREQ=1
      shift
      ;;
    --proxy-mode)
      vl_need_arg "$@"
      PROXY_MODE="$2"
      shift 2
      ;;
    --no-loopback-bypass)
      LOOPBACK_BYPASS=0
      shift
      ;;
    --agent-mode)
      vl_need_arg "$@"
      AGENT_MODE="$2"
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
    --list-cases)
      LIST_CASES=1
      shift
      ;;
    --list-aliases)
      LIST_ALIASES=1
      shift
      ;;
    -h | --help)
      usage
      exit 0
      ;;
    --)
      shift
      APP_ARGS=("$@")
      break
      ;;
    *)
      vl_die "unknown option: $1 (see --help)"
      ;;
  esac
done

case "$PROXY_MODE" in
  off | inherit) ;;
  *) vl_die "unknown --proxy-mode: $PROXY_MODE (off|inherit)" ;;
esac

if [[ -n "$NODE_INPUT" ]]; then
  export BROWSEOKAY_NODE="$NODE_INPUT"
fi
vl_find_node >/dev/null
NODE="$VL_NODE"

if ((LIST_CASES || LIST_ALIASES)); then
  if ((LIST_CASES)); then
    "$NODE" --input-type=module -e '
import { pathToFileURL } from "node:url";
const mod = await import(pathToFileURL(process.argv[1]).href);
for (const testCase of mod.e2eCases) console.log(testCase.name);
' "$EGO_PKG/scripts/real-browser-e2e/cases/index.mjs"
  fi
  if ((LIST_ALIASES)); then
    cat <<'ALIASES'
navigation        navigation helpers
keyboard          keyboard and file helpers + keyboard regression + Page keyboard interface
observation       observation helpers
pointer           pointer and scroll helpers
environment       environment initialization
helper            helper surface
task-space        task spaces and control + TaskSpace profile selection + v2 cross-space routing
profile           TaskSpace profile selection
runtime           wait/fetch/cdp/js/help + runtime regression
labels            page labels (create/restore/close/hard stop)
snapshot          all Page snapshot* cases + snapshot workflow
refs              page refs across rounds / partial snapshots / dialogs / actions / uploads
page-dialogs      Page JavaScript dialog handling + refs in dialog workflows
page-download     all Page download cases (incl. concurrent + PDF viewer)
action            page actions: popups, idle fail-fast, hit target, motion, drag, actionability
keyboard          keyboard surface (same as above)
popup             popup adoption/receipts/waiter/delayed popup
workers           dedicated worker/audio worklet/shared worker/service worker
all               every upstream case
ALIASES
  fi
  exit 0
fi

vl_log "repo: $ROOT"
vl_log "node: $NODE ($("$NODE" --version))"

# ---------------------------------------------------------------------------
# Resolve app + CLI
# ---------------------------------------------------------------------------
if [[ -z "$APP_INPUT" ]]; then
  APP_INPUT="$(vl_default_app)"
fi
vl_log "app: $APP_INPUT"
vl_resolve_app "$APP_INPUT" >/dev/null
APP_BIN="$VL_APP_BIN"
APP_BUNDLE="$VL_APP_BUNDLE"
APP_BIN_MTIME="$(stat -f '%Sm' -t '%Y-%m-%d %H:%M:%S' "$APP_BIN" 2>/dev/null || echo unknown)"
APP_BIN_SIZE="$(stat -f '%z' "$APP_BIN" 2>/dev/null || echo unknown)"

if [[ -z "$CLI_INPUT" ]]; then
  CLI_INPUT="${BROWSEOKAY_HELPER:-auto}"
fi
vl_resolve_cli "$CLI_INPUT" "$APP_BUNDLE" "$ROOT" >/dev/null
CLI="$VL_CLI_PATH"

if [[ -z "${BROWSEOKAY_NODE:-}" && -n "$APP_BUNDLE" ]]; then
  if BUNDLED_NODE="$(vl_find_bundled_node "$APP_BUNDLE")"; then
    vl_log "using node bundled with the app: $BUNDLED_NODE"
    export BROWSEOKAY_NODE="$BUNDLED_NODE"
  fi
fi

if [[ -z "$UDD" ]]; then
  UDD="$OUT/udd"
fi
mkdir -p "$OUT" "$OUT/logs"

DEFAULT_SOCK="$(vl_default_sock)"
SOCK_EXPLICIT=0
if [[ -n "$SOCK" ]]; then
  SOCK_EXPLICIT=1
elif [[ -n "${BROWSEOKAY_AGENT_SOCK:-}" ]]; then
  SOCK_EXPLICIT=1
  SOCK="$BROWSEOKAY_AGENT_SOCK"
fi

# Does the build know the E2E AgentChannel switches? Static strings probe:
# old artifacts only have the Local State pref, new ones also accept
# --browseokay-enable-agent-channel / --browseokay-agent-sock.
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

if [[ -z "$SOCK" ]]; then
  if ((SWITCH_SUPPORT)); then
    # one socket per isolated profile: no clash with the real user socket
    SOCK="$UDD/agent.sock"
  else
    SOCK="$DEFAULT_SOCK"
  fi
elif ((!SWITCH_SUPPORT)) && [[ "$SOCK" != "$DEFAULT_SOCK" ]]; then
  vl_log "WARNING: this build has no --browseokay-agent-sock; a custom socket path cannot be honored"
  vl_log "         falling back to the default socket $DEFAULT_SOCK"
  SOCK="$DEFAULT_SOCK"
fi
vl_log "agent channel mode: $AGENT_MODE (switch support: $SWITCH_SUPPORT), socket: $SOCK"

# ---------------------------------------------------------------------------
# Preflight (static; never launches the GUI)
# ---------------------------------------------------------------------------
PREFLIGHT_FAILURES=()


# The upstream E2E source evaluated by the helper starts with
# `await import("node:fs/promises")`. The helper's CLI wraps that source in a
# vm.Script; without an importModuleDynamically hook the whole corpus fails with
# ERR_VM_DYNAMIC_IMPORT_CALLBACK_MISSING before touching the browser. Catch that
# class of failure here (a dumb UDS test double is enough: the script only
# imports node builtins and never reaches an RPC).
check_helper_script_eval() {
  local sdk="$EGO_PKG/dist/out/index.js"
  if [[ ! -f "$sdk" ]]; then
    vl_log "building the E2E SDK for the helper probe"
    if ! (cd "$EGO_PKG" && npm run build >/dev/null 2>&1); then
      PREFLIGHT_FAILURES+=("E2E SDK build failed: (cd $EGO_PKG && npm run build)")
      return 0
    fi
  fi
  local dir sock pid deadline out rc
  dir="$(mktemp -d "${TMPDIR:-/tmp}/browseokay-helper-probe.XXXXXX")"
  sock="$dir/agent.sock"
  "$NODE" -e '
const net = require("node:net");
const server = net.createServer((socket) => {
  socket.on("data", () => {});
  socket.on("error", () => {});
});
server.listen(process.argv[1]);
setTimeout(() => process.exit(0), 60000);
' "$sock" >/dev/null 2>&1 &
  pid=$!
  deadline=$((SECONDS + 10))
  while ((SECONDS < deadline)) && [[ ! -S "$sock" ]]; do
    sleep 0.1
  done
  if [[ ! -S "$sock" ]]; then
    kill "$pid" 2>/dev/null || true
    rm -rf "$dir"
    PREFLIGHT_FAILURES+=("helper probe server could not listen on a temp socket")
    return 0
  fi
  local probe_src='const fs = await import("node:fs");
console.log("dyn-import-ok:" + (typeof fs.readFileSync));
'
  rc=0
  out="$(printf '%s' "$probe_src" |
    BROWSEOKAY_AGENT_SOCK="$sock" "$CLI" nodejs --sdk-path "$sdk" 2>&1)" || rc=$?
  kill "$pid" 2>/dev/null || true
  wait "$pid" 2>/dev/null || true
  rm -rf "$dir"
  if ((rc != 0)) || ! printf '%s' "$out" | grep -q 'dyn-import-ok:function'; then
    printf '%s\n' "$out" | tail -n 12 >&2
    PREFLIGHT_FAILURES+=(
      "helper cannot evaluate upstream E2E user scripts: dynamic import in the script body fails (ERR_VM_DYNAMIC_IMPORT_CALLBACK_MISSING). helper/cli.mjs wraps the source in vm.Script; pass { importModuleDynamically: vm.constants.USE_MAIN_CONTEXT_DEFAULT_LOADER } (node >= 22) or switch to vm.SourceTextModule. Every E2E case fails before the browser is touched until this is fixed; use --skip-helper-probe to bypass."
    )
    return 0
  fi
  vl_log "helper script-eval probe OK (dynamic import inside the user script)"
}

preflight() {
  local major
  major="$(vl_node_major "$NODE")"
  if (( major < 22 )); then
    vl_die "node $("$NODE" --version) is too old; the EGO SDK requires node >= 22"
  fi
  command -v npm >/dev/null 2>&1 || vl_die "npm not found (the E2E runner runs 'npm run build')"
  [[ -f "$EGO_PKG/scripts/run-real-browser-e2e.mjs" ]] ||
    vl_die "E2E runner missing: $EGO_PKG/scripts/run-real-browser-e2e.mjs"
  [[ -f "$EGO_PKG/scripts/real-browser-e2e/cases/index.mjs" ]] ||
    vl_die "E2E cases missing: $EGO_PKG/scripts/real-browser-e2e/cases/index.mjs"
  # The runner rebuilds dist/out itself; node_modules must be complete for build.
  local dep
  for dep in esbuild rollup typescript "@rollup/plugin-typescript" "@rollup/plugin-node-resolve"; do
    [[ -d "$EGO_PKG/node_modules/$dep" ]] ||
      vl_die "E2E package dependency missing: $EGO_PKG/node_modules/$dep (run npm ci there)"
  done
  if [[ ! -f "$EGO_PKG/dist/out/index.js" ]]; then
    vl_log "WARNING: $EGO_PKG/dist/out/index.js not built yet; the runner rebuilds it first"
  fi
  # Helper must at least answer --version (pure node, no app needed).
  local cli_out
  if ! cli_out="$("$CLI" --version 2>&1)"; then
    vl_log "agent CLI output:"
    printf '%s\n' "$cli_out" | tail -n 20 >&2
    vl_die "agent CLI failed: $CLI --version"
  fi
  vl_log "agent CLI: $CLI ($(printf '%s' "$cli_out" | head -1))"
  if ((SKIP_HELPER_PROBE == 0)); then
    check_helper_script_eval
  fi
  # Prove the Local State pref fallback works on a throwaway profile (used by
  # old builds and as the retry path when the switch launch fails).
  local probe_udd="$OUT/preflight-udd"
  vl_safe_rm_rf "$probe_udd" >/dev/null 2>&1 || true
  vl_enable_agent_pref "$NODE" "$probe_udd"
  "$NODE" -e '
const fs = require("node:fs");
const data = JSON.parse(fs.readFileSync(process.argv[1], "utf8"));
process.exit(data?.browseokay?.agent_channel?.enabled === true ? 0 : 1);
' "$probe_udd/Local State" || vl_die "Local State pref seeding verification failed"
  vl_safe_rm_rf "$probe_udd" >/dev/null 2>&1 || true
  vl_log "pref seeding probe OK (fallback path): browseokay.agent_channel.enabled=true"
  vl_log "app binary: $APP_BIN (${APP_BIN_SIZE} bytes, mtime $APP_BIN_MTIME)"
  if ((SWITCH_SUPPORT)); then
    vl_log "agent channel: switches detected -> --browseokay-enable-agent-channel --browseokay-agent-sock=$SOCK"
  else
    vl_log "agent channel: build lacks the E2E switches (old artifact) -> Local State pref, socket $SOCK"
  fi
  if [[ -n "$APP_BUNDLE" ]]; then
    vl_log "app bundle: $APP_BUNDLE"
    if [[ ! -x "$APP_BUNDLE/Contents/Helpers/browseokay-agent/node" ]]; then
      vl_log "note: app bundle has no embedded node/helper yet (packaging task-7); using repo helper"
    fi
  fi
  if vl_probe_socket "$NODE" "$SOCK"; then
    vl_log "WARNING: something is already listening on $SOCK"
    if (( ! CHECK_ONLY )); then
      vl_die "another Browseokay instance owns $SOCK; quit it or pass --sock/--agent-mode with a supported override"
    fi
  elif [[ -S "$SOCK" ]]; then
    vl_log "note: stale socket file at $SOCK (the app removes it on bind)"
  fi
  if ((SWITCH_SUPPORT)) && [[ "$SOCK" != "$DEFAULT_SOCK" ]]; then
    if vl_probe_socket "$NODE" "$DEFAULT_SOCK"; then
      vl_log "note: default socket $DEFAULT_SOCK is in use by another instance; this run uses $SOCK and never touches it"
    fi
  fi
  if ((${#PREFLIGHT_FAILURES[@]})); then
    local failure
    for failure in "${PREFLIGHT_FAILURES[@]}"; do
      vl_log "BLOCKING: $failure"
    done
    vl_die "${#PREFLIGHT_FAILURES[@]} blocking preflight issue(s); nothing was launched"
  fi
}

# ---------------------------------------------------------------------------
# Case selection
# ---------------------------------------------------------------------------
CASES=()
ADD_ALL=0
add_case() {
  local name="$1" i
  for ((i = 0; i < ${#CASES[@]}; i++)); do
    if [[ "${CASES[i]}" == "$name" ]]; then
      return 0
    fi
  done
  CASES+=("$name")
}

expand_alias() {
  case "$1" in
    all) ADD_ALL=1 ;;
    navigation | nav) add_case "navigation helpers" ;;
    keyboard | kbd)
      add_case "keyboard and file helpers"
      add_case "keyboard regression"
      add_case "Page keyboard interface"
      ;;
    observation | observe) add_case "observation helpers" ;;
    pointer) add_case "pointer and scroll helpers" ;;
    environment | env) add_case "environment initialization" ;;
    helper | helpers | surface) add_case "helper surface" ;;
    task-space | taskspace | space)
      add_case "task spaces and control"
      add_case "TaskSpace profile selection"
      add_case "v2 cross-space routing"
      ;;
    profile | profiles) add_case "TaskSpace profile selection" ;;
    runtime)
      add_case "wait, fetch, cdp, js, help"
      add_case "runtime regression"
      ;;
    events | isolation) add_case "target-scoped event isolation" ;;
    labels | page-labels)
      add_case "page labels: create"
      add_case "page labels: restore and reuse"
      add_case "page labels: close and do not reuse"
      add_case "page labels: persist before hard stop"
      add_case "page labels: restore after hard stop"
      add_case "page inventory and budget"
      add_case "page adoption and release"
      ;;
    snapshot)
      add_case "Page snapshot locator quality"
      add_case "Page snapshot iframe viewport"
      add_case "Page snapshot subtree"
      add_case "Page auto-scroll past a wheel trap"
      add_case "Page snapshot viewport overflow hint"
      add_case "Page snapshot lazy iframe"
      add_case "Page snapshot sibling iframes"
      add_case "Page snapshot nested iframes"
      add_case "Page snapshot replaced iframe"
      add_case "snapshot workflow"
      ;;
    refs | ref)
      add_case "Page ref identity across partial snapshots"
      add_case "Page refs across rounds: prepare"
      add_case "Page refs across rounds: resume"
      add_case "Page refs in dialog workflows"
      add_case "Page refs after failed actions: prepare"
      add_case "Page refs after failed actions: resume"
      add_case "Page refs after upload: prepare"
      add_case "Page refs after upload: resume"
      ;;
    page-dialogs | dialogs | dialog) add_case "Page JavaScript dialog handling" ;;
    page-download | download | downloads)
      add_case "Page download lifecycle"
      add_case "Concurrent TaskSpace downloads"
      add_case "Concurrent Page downloads: slow response"
      add_case "Page Chromium PDF viewer download"
      add_case "Page download across rounds: prepare"
      add_case "Page download across rounds: resume"
      ;;
    action | actions | page-action)
      add_case "Page action popup receipts"
      add_case "Page action idle fail-fast"
      add_case "Page click hit target"
      add_case "Page action motion tolerance"
      add_case "Page drag and canvas drawing"
      add_case "Page actionability"
      add_case "v1 and v2 action parity"
      ;;
    popup | popups)
      add_case "page actions and popup adoption"
      add_case "Page action popup receipts"
      add_case "Page popup waiter and URL diagnostic"
      add_case "Page delayed popup: schedule"
      add_case "Page delayed popup: resume"
      ;;
    workers | worker)
      add_case "Page dedicated Worker startup"
      add_case "Page AudioWorklet startup"
      add_case "Page SharedWorker startup"
      add_case "Page Service Worker startup"
      ;;
    *) add_case "$1" ;;
  esac
}

expand_cases() {
  local raw="$1"
  local tokens i
  if [[ "$raw" == "__ALL__" ]]; then
    ADD_ALL=1
    return 0
  fi
  # Accept a JSON array (preferred), a single exact name, or a comma list.
  tokens="$("$NODE" -e '
const raw = process.argv[1];
const trimmed = raw.trim();
if (!trimmed) process.exit(1);
if (trimmed.startsWith("[")) {
  let parsed;
  try { parsed = JSON.parse(trimmed); } catch (error) {
    console.error("bad JSON: " + error.message);
    process.exit(2);
  }
  if (!Array.isArray(parsed) || parsed.some((x) => typeof x !== "string" || !x.trim())) {
    console.error("expected a JSON array of non-empty strings");
    process.exit(2);
  }
  for (const name of parsed) console.log(name.trim());
} else {
  for (const name of trimmed.split(",")) if (name.trim()) console.log(name.trim());
}
' "$raw")" || vl_die "invalid --cases value: $raw"
  while IFS= read -r token; do
    [[ -n "$token" ]] || continue
    expand_alias "$token"
  done <<EOF
$tokens
EOF
}

CASES_LIST="$("$NODE" --input-type=module -e '
import { pathToFileURL } from "node:url";
const mod = await import(pathToFileURL(process.argv[1]).href);
for (const testCase of mod.e2eCases) console.log(testCase.name);
' "$EGO_PKG/scripts/real-browser-e2e/cases/index.mjs")" || vl_die "failed to load upstream E2E case list"

validate_cases() {
  local name="$1"
  if ! printf '%s\n' "$CASES_LIST" | grep -Fxq -- "$name"; then
    vl_log "unknown E2E case: '$name'"
    vl_log "run '$0 --list-cases' for upstream names, '$0 --list-aliases' for aliases"
    vl_die "invalid case selection"
  fi
}

resolve_case_selection() {
  ONLY_JSON=""
  if ((CASES_GIVEN)); then
    expand_cases "$CASES_RAW"
  elif [[ -n "${EGO_BROWSER_REAL_E2E_ONLY:-}" ]]; then
    vl_log "using EGO_BROWSER_REAL_E2E_ONLY from the environment"
    ONLY_JSON="$EGO_BROWSER_REAL_E2E_ONLY"
    return 0
  else
    # Baseline order agreed with lead: environment creates/selects the task
    # space first, then control/task-space helpers, then the nav/keyboard cases.
    expand_cases '["environment initialization","task spaces and control","navigation helpers","keyboard and file helpers","keyboard regression","Page keyboard interface"]'
  fi
  if ((ADD_ALL)); then
    ONLY_JSON=""
    return 0
  fi
  ((${#CASES[@]})) || vl_die "case selection is empty"
  local name
  for name in "${CASES[@]}"; do
    validate_cases "$name"
  done
  ONLY_JSON="$("$NODE" -e 'process.stdout.write(JSON.stringify(process.argv.slice(1)))' "${CASES[@]}")"
}

resolve_case_selection

# Upstream cases share one task space per run: "environment initialization"
# creates it (useOrCreateTaskSpace) and resets the fixture. Selecting only
# later cases without it makes dependent cases fail with "task space not found"
# / missing fixture state before any product code is exercised, so add it as a
# prerequisite for every subset run.
if ((NO_PREREQ == 0)) && [[ -n "$ONLY_JSON" ]]; then
  HAS_ENV_CASE="$("$NODE" -e '
const arr = JSON.parse(process.argv[1]);
process.stdout.write(arr.includes("environment initialization") ? "1" : "0");
' "$ONLY_JSON")" || vl_die "invalid EGO_BROWSER_REAL_E2E_ONLY JSON: $ONLY_JSON"
  if [[ "$HAS_ENV_CASE" != "1" ]]; then
    ONLY_JSON="$("$NODE" -e '
const arr = JSON.parse(process.argv[1]);
arr.unshift("environment initialization");
process.stdout.write(JSON.stringify(arr));
' "$ONLY_JSON")"
    vl_log "prerequisite prepended: environment initialization (skip with --no-prereq)"
  fi
fi

# ---------------------------------------------------------------------------
# Preflight run
# ---------------------------------------------------------------------------
preflight

if ((CHECK_ONLY)); then
  printf '\n== PREFLIGHT OK (nothing launched) ==\n'
  printf 'app:        %s\n' "$APP_BIN"
  printf 'cli:        %s\n' "$CLI"
  printf 'node:       %s\n' "$NODE"
  printf 'ego pkg:    %s\n' "$EGO_PKG"
  printf 'udd:        %s\n' "$UDD"
  printf 'sock:       %s\n' "$SOCK"
  if ((SWITCH_SUPPORT)); then
    printf 'channel:    switch (--browseokay-enable-agent-channel --browseokay-agent-sock=%s)\n' "$SOCK"
  else
    printf 'channel:    local-state pref (build lacks the E2E switches), default socket\n'
  fi
  printf 'sock src:   %s\n' "$([[ $SOCK_EXPLICIT -eq 1 ]] && echo "explicit --sock/BROWSEOKAY_AGENT_SOCK" || echo "auto (per-UDD when switches exist)")"
  printf 'out:        %s\n' "$OUT"
  printf 'proxy:      %s\n' "$PROXY_MODE"
  printf 'boot wait:  %ss\n' "$BOOT_TIMEOUT"
  printf 'cases:      %s\n' "${ONLY_JSON:-<all>}"
  printf 'launch:     %s --user-data-dir=%s --no-first-run --no-default-browser-check' "$APP_BIN" "$UDD"
  if [[ "$PROXY_MODE" == "inherit" ]] && ((LOOPBACK_BYPASS)); then
    printf ' --proxy-bypass-list=127.0.0.1;localhost'
  elif [[ "$PROXY_MODE" == "off" ]]; then
    printf ' --no-proxy-server'
  fi
  if ((SWITCH_SUPPORT)); then
    printf ' --browseokay-enable-agent-channel --browseokay-agent-sock=%s' "$SOCK"
  fi
  if ((${#APP_ARGS[@]})); then
    printf ' %s' "${APP_ARGS[@]}"
  fi
  printf '\n'
  printf 'env:        EGO_BROWSER_REAL_E2E_CLI=%s EGO_BROWSER_REAL_E2E_FORCE=1' "$CLI"
  if [[ -n "$ONLY_JSON" ]]; then
    printf ' EGO_BROWSER_REAL_E2E_ONLY=%s' "$ONLY_JSON"
  fi
  printf ' BROWSEOKAY_AGENT_SOCK=%s\n' "$SOCK"
  exit 0
fi

# ---------------------------------------------------------------------------
# Run
# ---------------------------------------------------------------------------
# The E2E fixture server listens on 127.0.0.1/localhost. System proxies
# (Clash/TUN) can stall those local loads, so the default is --no-proxy-server.
# --proxy-mode inherit keeps the system proxy plus a loopback bypass list (the
# behavior the app has in normal use). The chosen mode and every launch flag are
# printed in the log for debugging.
DEFAULT_APP_FLAGS=()
if [[ "$PROXY_MODE" == "inherit" ]]; then
  if ((LOOPBACK_BYPASS)); then
    DEFAULT_APP_FLAGS+=("--proxy-bypass-list=127.0.0.1;localhost")
  fi
else
  DEFAULT_APP_FLAGS+=("--no-proxy-server")
fi

LOG="$OUT/e2e-$(vl_stamp).log"
APP_LOG_DIR="$OUT/logs"
SUMMARY="$OUT/summary.json"
START_SECONDS=$SECONDS
VL_APP_PID=""

cleanup() {
  local code=$?
  trap - EXIT INT TERM
  if [[ -n "$VL_APP_PID" ]]; then
    vl_log "stopping app pid $VL_APP_PID"
    vl_stop_app "$VL_APP_PID" "$UDD" "$SOCK"
    VL_APP_PID=""
  fi
  if ((KEEP_UDD == 0)); then
    vl_safe_rm_rf "$UDD" >/dev/null 2>&1 || true
  else
    vl_log "keeping user-data-dir: $UDD"
  fi
  exit "$code"
}
trap cleanup EXIT
trap 'exit 130' INT TERM

# Fresh isolated profile unless --keep-udd (repeatable runs).
if ((KEEP_UDD == 0)) && [[ -e "$UDD" ]]; then
  vl_safe_rm_rf "$UDD" >/dev/null 2>&1 || vl_die "could not clear isolated profile: $UDD"
fi

FALLBACK_SOCK=""
if [[ "$SOCK" != "$DEFAULT_SOCK" ]]; then
  FALLBACK_SOCK="$DEFAULT_SOCK"
fi

LAUNCH_FLAGS=()
if ((${#DEFAULT_APP_FLAGS[@]})); then
  LAUNCH_FLAGS+=("${DEFAULT_APP_FLAGS[@]}")
fi
if ((SWITCH_SUPPORT)); then
  LAUNCH_FLAGS+=("--browseokay-enable-agent-channel" "--browseokay-agent-sock=$SOCK")
fi
if ((${#APP_ARGS[@]})); then
  LAUNCH_FLAGS+=("${APP_ARGS[@]}")
fi

launch_now() {
  vl_log "launching: $APP_BIN --user-data-dir=$UDD ${LAUNCH_FLAGS[*]:-}"
  if ((${#LAUNCH_FLAGS[@]})); then
    vl_launch_app "$APP_BIN" "$UDD" "$APP_LOG_DIR" "${LAUNCH_FLAGS[@]}" >/dev/null
  else
    vl_launch_app "$APP_BIN" "$UDD" "$APP_LOG_DIR" >/dev/null
  fi
  vl_log "app pid: $VL_APP_PID"
}

stop_current_app() {
  if [[ -n "${VL_APP_PID:-}" ]]; then
    vl_stop_app "$VL_APP_PID" "$UDD" ""
    VL_APP_PID=""
  fi
}

e2e_channel_failed() {
  vl_log "AgentChannel socket did not appear within ${BOOT_TIMEOUT}s"
  vl_tail_app "$APP_LOG_DIR" 80 >&2 || true
  if [[ -s "$UDD/Local State" ]]; then
    vl_log "Local State pref:"
    "$NODE" -e '
const fs = require("node:fs");
const data = JSON.parse(fs.readFileSync(process.argv[1], "utf8"));
console.log(JSON.stringify(data.browseokay ?? null));
' "$UDD/Local State" >&2 || true
  fi
  vl_log "channel method attempted: $CHANNEL_METHOD"
  vl_log "possible causes: (1) build predates the AgentChannel pref gate/switch,"
  vl_log "                 (2) the app crashed at startup (see log tail above),"
  vl_log "                 (3) a keychain/permission dialog is blocking startup,"
  vl_log "                 (4) another Browseokay instance owns the socket,"
  vl_log "                 (5) --browseokay-enable-agent-channel exists but the socket"
  vl_log "                     override does not (check strings probe result above)."
  vl_die "E2E aborted before running any case"
}

CHANNEL_METHOD=""
if ((SWITCH_SUPPORT)); then
  CHANNEL_METHOD="switch"
  vl_log "agent channel: switch mode (--browseokay-enable-agent-channel --browseokay-agent-sock=$SOCK)"
  launch_now
else
  CHANNEL_METHOD="local-state"
  vl_log "agent channel: Local State pref mode (build lacks the E2E switches)"
  vl_enable_agent_pref "$NODE" "$UDD"
  vl_log "agent channel enabled in: $UDD/Local State"
  launch_now
fi

if ! WAITED_SOCK="$(vl_wait_socket "$NODE" "$BOOT_TIMEOUT" "$SOCK" "$FALLBACK_SOCK")"; then
  if ((SWITCH_SUPPORT)); then
    vl_log "switch launch produced no agent socket; retrying with the Local State pref fallback"
    cp -f "$APP_LOG_DIR/app.err.log" "$APP_LOG_DIR/app-first-attempt.err.log" 2>/dev/null || true
    cp -f "$APP_LOG_DIR/app.out.log" "$APP_LOG_DIR/app-first-attempt.out.log" 2>/dev/null || true
    stop_current_app
    vl_enable_agent_pref "$NODE" "$UDD"
    CHANNEL_METHOD="switch+local-state-fallback"
    launch_now
    if ! WAITED_SOCK="$(vl_wait_socket "$NODE" "$BOOT_TIMEOUT" "$SOCK" "$FALLBACK_SOCK")"; then
      e2e_channel_failed
    fi
  else
    e2e_channel_failed
  fi
fi
if [[ "$WAITED_SOCK" != "$SOCK" ]]; then
  vl_log "app listened on $WAITED_SOCK instead of $SOCK (socket override not honored by this build)"
  SOCK="$WAITED_SOCK"
  case "$CHANNEL_METHOD" in
    switch) CHANNEL_METHOD="switch+default-socket" ;;
    switch+local-state-fallback) CHANNEL_METHOD="switch+local-state+default-socket" ;;
  esac
fi
vl_log "agent socket ready: $SOCK (channel: $CHANNEL_METHOD)"

: >"$LOG"
{
  printf '== browseokay acceptance: ego real-browser E2E ==\n'
  printf 'started:   %s\n' "$(date '+%Y-%m-%d %H:%M:%S %z')"
  printf 'app:       %s\n' "$APP_BIN"
  printf 'app mtime: %s (%s bytes)\n' "$APP_BIN_MTIME" "$APP_BIN_SIZE"
  printf 'cli:       %s\n' "$CLI"
  printf 'node:      %s\n' "$NODE"
  printf 'ego pkg:   %s\n' "$EGO_PKG"
  printf 'udd:       %s\n' "$UDD"
  printf 'channel:   %s\n' "$CHANNEL_METHOD"
  printf 'proxy:     %s\n' "$PROXY_MODE"
  printf 'flags:     %s\n' "${LAUNCH_FLAGS[*]:-}"
  printf 'sock:      %s\n' "$SOCK"
  printf 'cases:     %s\n' "${ONLY_JSON:-<all>}"
} >>"$LOG"

# ---------------------------------------------------------------------------
# Official E2E runner
# ---------------------------------------------------------------------------
export EGO_BROWSER_REAL_E2E_CLI="$CLI"
export EGO_BROWSER_REAL_E2E_FORCE=1
export BROWSEOKAY_AGENT_SOCK="$SOCK"
export BROWSEOKAY_NODE="$NODE"
if [[ -n "$ONLY_JSON" ]]; then
  export EGO_BROWSER_REAL_E2E_ONLY="$ONLY_JSON"
else
  unset EGO_BROWSER_REAL_E2E_ONLY || true
fi
if ((KEEP)); then
  export EGO_BROWSER_REAL_E2E_KEEP=1
fi
if ((SKIP_BUILD)); then
  export EGO_BROWSER_REUSE_BUILD=1
fi
export PATH="$(dirname "$(command -v npm)"):$(dirname "$NODE"):$PATH"

rm -f "$OUT"/fail-*.log 2>/dev/null || true
vl_log "running: cd $EGO_PKG && $NODE scripts/run-real-browser-e2e.mjs"
set +e
(
  cd "$EGO_PKG"
  "$NODE" scripts/run-real-browser-e2e.mjs
) 2>&1 | tee -a "$LOG"
RC=${PIPESTATUS[0]}
set -e

DURATION_MS=$(((SECONDS - START_SECONDS) * 1000))
PASSED=0
TOTAL=0
FAILED=0
FAILED_CASES=""
SUMMARY_LINE="$(grep -E '^  Passed: ' "$LOG" | tail -1 || true)"
FAILED_LINE="$(grep -E '^  Failed: ' "$LOG" | tail -1 || true)"
if [[ -n "$SUMMARY_LINE" ]]; then
  TOTAL="$(printf '%s\n' "$SUMMARY_LINE" | sed -E 's/.*Passed: +([0-9]+)\/([0-9]+).*/\2/')"
  PASSED="$(printf '%s\n' "$SUMMARY_LINE" | sed -E 's/.*Passed: +([0-9]+)\/([0-9]+).*/\1/')"
fi
if [[ -n "$FAILED_LINE" ]]; then
  FAILED="$(printf '%s\n' "$FAILED_LINE" | sed -E 's/.*Failed: +([0-9]+)\/.*/\1/')"
fi
FAILED_CASES="$(awk '
  /^  Failures:/ { in_failures = 1; next }
  in_failures == 1 && /^    - / { sub(/^    - /, ""); print; next }
  in_failures == 1 && !/^    - / && !/^$/ { in_failures = 0 }
' "$LOG")"

# Per-case failure logs: runner log is split into case blocks so each failing
# case gets /tmp/browseokay-e2e/fail-<case>.log with its helper stderr and the
# app stderr tail (lead asked for these when reporting failures).
FAILED_NAMES=""
printf '%s\n' "$CASES_LIST" >"$OUT/.case-names.txt"
if [[ -s "$LOG" ]]; then
  FAILED_NAMES="$(vl_e2e_failure_logs "$LOG" "$OUT" "$OUT/.case-names.txt" "$APP_LOG_DIR/app.err.log")"
fi
if [[ -n "$FAILED_NAMES" ]]; then
  FAILED_CASES="$FAILED_NAMES"
  if ((FAILED == 0)); then
    FAILED="$(printf '%s\n' "$FAILED_NAMES" | grep -c . || true)"
  fi
fi

if [[ -z "$SUMMARY_LINE" ]]; then
  vl_log "the E2E runner produced no summary line (infrastructure failure?)"
  tail -n 120 "$LOG" > "$OUT/failure-tail.log" 2>/dev/null || true
  vl_tail_app "$APP_LOG_DIR" 60 >&2 || true
fi
if ((RC != 0 && FAILED > 0)); then
  {
    printf '== failure tail (%s) ==\n' "$(date '+%Y-%m-%d %H:%M:%S')"
    tail -n 160 "$LOG"
    printf '\n== app stderr tail ==\n'
    tail -n 60 "$APP_LOG_DIR/app.err.log" 2>/dev/null || true
  } >"$OUT/failure-tail.log" 2>/dev/null || true
fi

vl_write_json "$SUMMARY" \
  "app=$APP_BIN" \
  "app_mtime=$APP_BIN_MTIME" \
  "cli=$CLI" \
  "node=$NODE" \
  "ego_pkg=$EGO_PKG" \
  "udd=$UDD" \
  "agent_mode=$AGENT_MODE" \
  "switch_support=$SWITCH_SUPPORT" \
  "channel_method=$CHANNEL_METHOD" \
  "proxy_mode=$PROXY_MODE" \
  "app_flags=${LAUNCH_FLAGS[*]:-}" \
  "sock=$SOCK" \
  "cases=${ONLY_JSON:-<all>}" \
  "rc=$RC" \
  "passed=$PASSED" \
  "failed=$FAILED" \
  "total=$TOTAL" \
  "duration_ms=$DURATION_MS" \
  "failed_cases=$FAILED_CASES" \
  "log=$LOG" \
  "at_end=$(date '+%Y-%m-%d %H:%M:%S %z')" || vl_log "WARNING: could not write $SUMMARY"

cp -f "$LOG" "$OUT/last-run.log" 2>/dev/null || true

VERDICT="FAIL"
if ((RC == 0 && FAILED == 0)) && [[ -n "$SUMMARY_LINE" ]]; then
  VERDICT="PASS"
fi

printf '\n== Browseokay E2E result: %s ==\n' "$VERDICT"
printf '  app:       %s\n' "$APP_BIN"
printf '  cases:     %s\n' "${ONLY_JSON:-<all>}"
if [[ -n "$SUMMARY_LINE" ]]; then
  printf '  passed:    %s/%s\n' "$PASSED" "$TOTAL"
  printf '  failed:    %s\n' "$FAILED"
  if [[ -n "$FAILED_CASES" ]]; then
    printf '  failures:\n%s\n' "$(printf '%s\n' "$FAILED_CASES" | sed 's/^/    - /')"
  fi
else
  printf '  summary:   missing (runner crashed before its summary)\n'
fi
printf '  duration:  %ss\n' "$((DURATION_MS / 1000))"
printf '  log:       %s\n' "$LOG"
if ((RC != 0)); then
  printf '  failures:  %s/failure-tail.log\n' "$OUT"
fi
printf '  socket:    %s\n' "$SOCK"
printf '  channel:   %s\n' "$CHANNEL_METHOD"
if [[ -n "$FAILED_NAMES" ]]; then
  printf '  failure logs:\n'
  while IFS= read -r failed_name; do
    [[ -n "$failed_name" ]] || continue
    printf '    %s/fail-%s.log\n' "$OUT" "$(vl_slug "$failed_name")"
  done <<EOF
$FAILED_NAMES
EOF
fi

if ((FAILED > 0)); then
  printf '\n--- failure tail (last 80 lines of %s) ---\n' "$LOG"
  tail -n 80 "$LOG"
elif ((RC != 0)); then
  printf '\n--- runner tail (last 120 lines of %s) ---\n' "$LOG"
  tail -n 120 "$LOG"
fi

if ((RC == 0)) && [[ -n "$SUMMARY_LINE" ]] && ((FAILED == 0)); then
  exit 0
fi
exit 1
