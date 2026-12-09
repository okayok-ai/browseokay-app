#!/bin/bash
# Copyright 2026 okayok.ai
#
# verify-bundle.sh — assert that a Browseokay.app build is a movable,
# self-contained, internally-consistent app bundle.
#
# Hard checks (FAIL + non-zero exit):
#   * bundle structure + Info.plist (bundle id, product version, build version)
#   * self-containment: every Mach-O dependency and LC_RPATH must stay inside
#     the bundle (no absolute out/<config> paths, no rpath escaping the app)
#   * bundled agent runtime: Contents/Helpers/browseokay-agent/node runs,
#     browseokay works, the ego-browser SDK resolves and `skill` prints
#     the guide, manifest.json matches the node binary
#   * signature: codesign --verify --deep --strict when signed with a real
#     identity; hardened runtime bit; node has allow-jit
#   * the app actually launches far enough to print --version (unless
#     --skip-launch); this is what catches a component build that only works
#     inside out/<config>
#
# Soft checks (WARN, still exit 0 unless --require-notarized):
#   * Gatekeeper assessment (this build cannot pass without a Developer ID +
#     notarization — expected to be rejected)
#   * ad-hoc signature (no distribution identity)
#
# Usage
#   scripts/verify-bundle.sh [--app PATH] [--skip-launch] [--require-signed]
#                            [--expected-version-prefix 0.1.] [--quiet]
#     --app PATH                 .app to verify (default below)
#     --skip-launch              do not execute the app with --version
#     --require-signed           fail on an ad-hoc / unsigned bundle
#     --expected-version-prefix  expected CFBundleShortVersionString prefix
#                                (default "0.1.")
#     --quiet                    only print the summary + failures
#     -h, --help
#
# Exit status: 0 when every hard check passes, 1 otherwise.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
APP_REPO="$(cd "$SCRIPT_DIR/.." && pwd)"
WORKSPACE="$(cd "$APP_REPO/.." && pwd)"
CHROMIUM_SRC="${CHROMIUM_SRC:-$WORKSPACE/chromium/src}"
RELEASE_DIR="${BROWSEOKAY_RELEASE_DIR:-$WORKSPACE/release}"

APP=""
SKIP_LAUNCH=0
REQUIRE_SIGNED=0
QUIET=0
ALLOW_LEGACY_RPATHS=0
SKIP_RENDER=0
PORTABLE_DIR=""
EXPECTED_VERSION_PREFIX="${BROWSEOKAY_EXPECTED_VERSION_PREFIX:-0.1.}"

log() { [[ "$QUIET" == "1" ]] || printf '%s\n' "$*"; }
ok() {
  PASS=$((PASS + 1))
  [[ "$QUIET" == "1" ]] || printf '  [PASS] %s\n' "$*"
}
fail() {
  FAIL=$((FAIL + 1))
  printf '  [FAIL] %s\n' "$*"
}
warn() {
  WARN=$((WARN + 1))
  printf '  [WARN] %s\n' "$*"
}
section() { [[ "$QUIET" == "1" ]] || printf '\n== %s ==\n' "$*"; }

PASS=0
FAIL=0
WARN=0

usage() {
  cat >&2 <<'EOF'
Usage: scripts/verify-bundle.sh [--app PATH | --portable-dir DIR] [--skip-launch]
                                [--skip-render] [--require-signed]
                                [--allow-legacy-rpaths]
                                [--expected-version-prefix 0.1.] [--quiet]
  --app PATH                 .app to verify (default: out/Dist, then release DMG mount, then out/Release)
  --portable-dir DIR         portable layout: DIR contains Browseokay.app plus the
                             runtime *.dylib siblings (this is the ONLY supported
                             component distribution form; app alone is not movable)
  --skip-launch              skip the "app --version" launch test
  --require-signed           fail on ad-hoc / unsigned bundle
  --allow-legacy-rpaths      downgrade out-of-bundle LC_RPATH entries to WARN
                             (only for the component-build self-contained fallback)
  --skip-render              skip the real render smoke (launch + agent channel +
                             createTaskSpace/createTab/snapshot). Use only on
                             headless machines without a GUI session.
  --expected-version-prefix  expected CFBundleShortVersionString prefix (default 0.1.)
  --quiet                    only print the summary + failures
  -h, --help
EOF
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --app) APP="$2"; shift 2 ;;
    --skip-launch) SKIP_LAUNCH=1; shift ;;
    --require-signed) REQUIRE_SIGNED=1; shift ;;
    --allow-legacy-rpaths) ALLOW_LEGACY_RPATHS=1; shift ;;
    --skip-render) SKIP_RENDER=1; shift ;;
    --portable-dir) PORTABLE_DIR="$2"; shift 2 ;;
    --expected-version-prefix) EXPECTED_VERSION_PREFIX="$2"; shift 2 ;;
    --quiet) QUIET=1; shift ;;
    -h|--help) usage; exit 0 ;;
    *) printf '[verify] ERROR: unknown argument: %s\n' "$1" >&2; exit 2 ;;
  esac
done

if [[ -z "$APP" ]]; then
  if [[ -d "$CHROMIUM_SRC/out/Dist/Browseokay.app" ]]; then
    APP="$CHROMIUM_SRC/out/Dist/Browseokay.app"
  elif [[ -d "$CHROMIUM_SRC/out/Release/Browseokay.app" ]]; then
    APP="$CHROMIUM_SRC/out/Release/Browseokay.app"
  else
    APP="$RELEASE_DIR/Browseokay.app"
  fi
fi
if [[ -n "$PORTABLE_DIR" ]]; then
  [[ -d "$PORTABLE_DIR" ]] || {
    printf '[verify] ERROR: portable dir not found: %s\n' "$PORTABLE_DIR" >&2
    exit 2
  }
  PORTABLE_DIR="$(cd "$PORTABLE_DIR" && pwd)"
  APP="$PORTABLE_DIR/Browseokay.app"
fi
[[ -d "$APP" ]] || {
  printf '[verify] ERROR: app not found: %s\n' "$APP" >&2
  exit 2
}
[[ "$APP" == /* ]] || APP="$(cd "$(dirname "$APP")" && pwd)/$(basename "$APP")"

SCAN_ALLOWED_ROOT=""
[[ -n "$PORTABLE_DIR" ]] && SCAN_ALLOWED_ROOT="$PORTABLE_DIR"
PLIST="$APP/Contents/Info.plist"
MAIN_EXEC_DIR="$APP/Contents/MacOS"
RUNTIME_HELPER="$APP/Contents/Helpers/browseokay-agent"
RUNTIME_RESOURCES="$APP/Contents/Resources/browseokay-agent"
NODE_BIN="$RUNTIME_HELPER/node"

plist_get() {
  /usr/libexec/PlistBuddy -c "Print :$1" "$PLIST" 2>/dev/null | tr -d '\r'
}

BUNDLE_ID="$(plist_get CFBundleIdentifier)"
VERSION="$(plist_get CFBundleShortVersionString)"
BUILD_VERSION="$(plist_get CFBundleVersion)"
APP_EXEC="$(plist_get CFBundleExecutable)"
[[ -n "$APP_EXEC" ]] || APP_EXEC="$(basename "$APP" .app)"
MAIN_EXEC="$MAIN_EXEC_DIR/$APP_EXEC"

printf 'verify-bundle: %s\n' "$APP"
printf '  bundle id: %s\n' "$BUNDLE_ID"
printf '  version:   %s (build %s)\n' "$VERSION" "$BUILD_VERSION"
printf '  size:      %s\n' "$(du -sh "$APP" | awk '{print $1}')"

# ---------------------------------------------------------------------------
section "structure + Info.plist"
for path in "$PLIST" "$MAIN_EXEC" "$APP/Contents/Frameworks"; do
  if [[ -e "$path" ]]; then ok "exists: ${path#"$APP/"}"; else fail "missing: ${path#"$APP/"}"; fi
done
[[ -x "$MAIN_EXEC" ]] && ok "main executable is executable" || fail "main executable is not executable: $MAIN_EXEC"

if [[ -n "$PORTABLE_DIR" ]]; then
  PORTABLE_DYLIB_COUNT="$(find "$PORTABLE_DIR" -maxdepth 1 -name '*.dylib' -type f | wc -l | tr -d ' ')"
  if [[ "$PORTABLE_DYLIB_COUNT" -gt 0 ]]; then
    ok "portable layout: $PORTABLE_DYLIB_COUNT sibling dylib(s) next to Browseokay.app"
    if [[ "$PORTABLE_DYLIB_COUNT" -lt 100 ]]; then
      warn "suspiciously few sibling dylibs ($PORTABLE_DYLIB_COUNT); component build normally ships 500+"
    fi
  else
    fail "portable layout: no *.dylib siblings next to $APP (install the whole folder, not just the .app)"
  fi
fi

if [[ "$BUNDLE_ID" == "ai.okayok.browseokay" ]]; then
  ok "CFBundleIdentifier = $BUNDLE_ID"
else
  fail "unexpected CFBundleIdentifier: '$BUNDLE_ID' (expected ai.okayok.browseokay)"
fi

if [[ -n "$VERSION" && "$VERSION" == "$EXPECTED_VERSION_PREFIX"* ]]; then
  ok "CFBundleShortVersionString = $VERSION (product version, not the Chromium version)"
else
  fail "CFBundleShortVersionString = '$VERSION'; expected product version prefix '$EXPECTED_VERSION_PREFIX' (Chromium version is leaking into Info.plist — chrome/BUILD.gn product-version override not built?)"
fi
if [[ -n "$BUILD_VERSION" ]]; then
  ok "CFBundleVersion = $BUILD_VERSION"
else
  fail "CFBundleVersion is missing"
fi

SU_FEED_URL="$(plist_get SUFeedURL)"
SU_PUBLIC_ED_KEY="$(plist_get SUPublicEDKey)"
if [[ "$SU_FEED_URL" == "https://github.com/okayok-ai/browseokay-app/releases/latest/download/appcast.xml" ]]; then
  ok "SUFeedURL = $SU_FEED_URL"
else
  fail "unexpected SUFeedURL: '$SU_FEED_URL'"
fi
if [[ "$SU_PUBLIC_ED_KEY" == "uaOK2wO95KYlXTiE+3ZD/tlViMnPGdm3OnDCpB0nvQc=" ]]; then
  ok "SUPublicEDKey matches sign-appcast.sh"
else
  fail "unexpected SUPublicEDKey: '$SU_PUBLIC_ED_KEY'"
fi
if [[ -f "$APP/Contents/Frameworks/Sparkle.framework/Versions/B/Sparkle" &&
      -x "$APP/Contents/Frameworks/Sparkle.framework/Versions/B/Autoupdate" ]]; then
  ok "Sparkle.framework + Autoupdate bundled"
else
  fail "Sparkle.framework or Autoupdate missing in Contents/Frameworks"
fi
if ls "$APP"/Contents/Frameworks/"Browseokay Framework.framework"/Versions/*/Libraries/libsherpa-onnx-c-api.dylib >/dev/null 2>&1 &&
   ls "$APP"/Contents/Frameworks/"Browseokay Framework.framework"/Versions/*/Libraries/libonnxruntime.dylib >/dev/null 2>&1; then
  ok "sherpa-onnx + onnxruntime bundled in Framework/Libraries"
else
  fail "sherpa-onnx or onnxruntime missing in Framework/Libraries"
fi

# ---------------------------------------------------------------------------
section "self-containment (otool dependencies + LC_RPATH)"
SCAN_REPORT="$(mktemp "${TMPDIR:-/tmp}/browseokay-verify-otool.XXXXXX")"
trap 'rm -f "$SCAN_REPORT"' EXIT
python3 - "$APP" "$SCAN_ALLOWED_ROOT" >"$SCAN_REPORT" <<'PY'
"""Scan every Mach-O in the bundle.

Prints TSV:  MACHO <count>
             BAD_DEP <macho> <dep>
             BAD_RPATH <macho> <rpath> <resolved>
             ESCAPE <macho> <kind> <value>
"""
import os
import subprocess
import sys

app = os.path.abspath(sys.argv[1])
allowed_root = os.path.abspath(sys.argv[2]) if len(sys.argv) > 2 and sys.argv[2] else ""
contents = os.path.join(app, "Contents")
contents_prefix = contents + os.sep
allowed_prefix = (allowed_root + os.sep) if allowed_root else ""


def run(args):
    proc = subprocess.run(args, capture_output=True, text=True)
    return proc.stdout if proc.returncode == 0 else ""


def is_macho(path):
    return "Mach-O" in run(["file", "-b", path])


def macho_files(roots):
    """Return Mach-O files under the nested-code locations (batched `file`)."""
    candidates = []
    for root in roots:
        for dirpath, _dirnames, filenames in os.walk(root):
            for name in filenames:
                full = os.path.join(dirpath, name)
                if not os.path.islink(full):
                    candidates.append(full)
    result = []
    batch_size = 400
    for i in range(0, len(candidates), batch_size):
        batch = candidates[i : i + batch_size]
        proc = subprocess.run(["file", "-0"] + batch, capture_output=True, text=True)
        for line in proc.stdout.splitlines():
            if not line:
                continue
            # BSD file(1) prints "<path>\\0: <type>"; fall back to the classic
            # "<path>: <type>" form on implementations without -0 support.
            if "\0" in line:
                path, rest = line.split("\0", 1)
                kind = rest.lstrip(": ")
            elif ": " in line:
                path, kind = line.rsplit(": ", 1)
            else:
                continue
            if "Mach-O" in kind:
                result.append(path)
    return result


def deps(path):
    out = []
    for line in run(["otool", "-L", path]).splitlines():
        if not line.startswith("\t") and line.rstrip().endswith(":"):
            continue
        line = line.strip()
        if line:
            out.append(line.split(" (")[0])
    return out


def rpaths(path):
    out = []
    lines = run(["otool", "-l", path]).splitlines()
    for i, line in enumerate(lines):
        if line.strip() == "cmd LC_RPATH":
            for probe in lines[i + 1 : i + 4]:
                probe = probe.strip()
                if probe.startswith("path "):
                    out.append(probe[len("path ") :].split(" (offset")[0].strip())
                    break
    return out


def resolve(rpath, macho):
    base = os.path.dirname(os.path.abspath(macho))
    if rpath.startswith("@loader_path/"):
        return os.path.normpath(os.path.join(base, rpath[len("@loader_path/") :]))
    if rpath.startswith("@executable_path/"):
        return os.path.normpath(
            os.path.join(base, rpath[len("@executable_path/") :])
        )
    if rpath.startswith("@"):
        return ""
    return os.path.abspath(rpath)


roots = [
    os.path.join(contents, name)
    for name in ("MacOS", "Frameworks", "Helpers", "Library")
    if os.path.isdir(os.path.join(contents, name))
]
machos = macho_files(roots)

print("MACHO\t%d" % len(machos))
for macho in machos:
    rel = os.path.relpath(macho, app)
    for dep in deps(macho):
        if dep.startswith("/") and not dep.startswith(("/usr/lib/", "/System/")):
            print("BAD_DEP\t%s\t%s" % (rel, dep))
        elif dep.startswith("@rpath/") or dep.startswith("@loader_path/"):
            pass
    for rp in rpaths(macho):
        resolved = resolve(rp, macho)
        if not resolved:
            continue
        inside_app = resolved == contents or resolved.startswith(contents_prefix)
        inside_portable = bool(allowed_prefix) and (
            resolved == allowed_root or resolved.startswith(allowed_prefix)
        )
        if not inside_app and not inside_portable:
            print("BAD_RPATH\t%s\t%s\t%s" % (rel, rp, resolved))
PY

MACHO_COUNT="$(awk -F'\t' '$1 == "MACHO" {print $2}' "$SCAN_REPORT")"
BAD_DEP_COUNT="$(awk -F'\t' '$1 == "BAD_DEP"' "$SCAN_REPORT" | wc -l | tr -d ' ')"
BAD_RPATH_COUNT="$(awk -F'\t' '$1 == "BAD_RPATH"' "$SCAN_REPORT" | wc -l | tr -d ' ')"
log "scanned $MACHO_COUNT Mach-O file(s) in the bundle"
if [[ "$BAD_DEP_COUNT" == "0" ]]; then
  ok "no absolute dependencies outside /usr/lib or /System"
else
  fail "$BAD_DEP_COUNT dependency path(s) point outside the bundle:"
  awk -F'\t' '$1 == "BAD_DEP" {printf "         %s -> %s\n", $2, $3}' "$SCAN_REPORT" | sed -n '1,12p'
fi
if [[ "$BAD_RPATH_COUNT" == "0" ]]; then
  ok "no LC_RPATH escapes the bundle"
elif [[ "$ALLOW_LEGACY_RPATHS" == "1" ]]; then
  warn "$BAD_RPATH_COUNT vestigial LC_RPATH entr(ies) point at the build tree (component-build fallback; deps still resolve inside the bundle via @loader_path/. and @executable_path/../Frameworks)"
  awk -F'\t' '$1 == "BAD_RPATH" {printf "         %s: %s -> %s\n", $2, $3, $4}' "$SCAN_REPORT" | sed -n '1,12p'
else
  fail "$BAD_RPATH_COUNT LC_RPATH entr(ies) escape the bundle (out/<config> paths):"
  awk -F'\t' '$1 == "BAD_RPATH" {printf "         %s: %s -> %s\n", $2, $3, $4}' "$SCAN_REPORT" | sed -n '1,12p'
fi

# ---------------------------------------------------------------------------
section "bundled agent runtime"
runtime_fail_before="$FAIL"
for path in "$NODE_BIN" "$RUNTIME_RESOURCES/browseokay" "$RUNTIME_RESOURCES/cli.mjs" \
  "$RUNTIME_RESOURCES/index.js" "$RUNTIME_RESOURCES/agent-skills/ego-browser/SKILL.md" \
  "$RUNTIME_RESOURCES/ego-browser/SKILL.macos.md" "$RUNTIME_RESOURCES/manifest.json"; do
  if [[ -e "$path" ]]; then ok "exists: ${path#"$APP/"}"; else fail "missing: ${path#"$APP/"}"; fi
done
# Contents/Helpers only holds the Mach-O runtime plus symlinks to Resources
# (codesign rejects non-code files in a nested-code location).
for name in browseokay cli.mjs; do
  if [[ -L "$RUNTIME_HELPER/$name" && -e "$RUNTIME_HELPER/$name" ]]; then
    ok "symlink resolves: ${RUNTIME_HELPER#"$APP/"}/$name"
  else
    fail "missing/broken symlink: ${RUNTIME_HELPER#"$APP/"}/$name"
  fi
done

if [[ -x "$NODE_BIN" ]]; then
  ok "bundled node is executable"
  NODE_VERSION="$(env -u BROWSEOKAY_NODE "$NODE_BIN" --version 2>/dev/null || true)"
  case "$NODE_VERSION" in
    v22.*|v24.*) ok "bundled node runs: $NODE_VERSION (LTS)" ;;
    v[0-9]*)
      warn "bundled node runs: $NODE_VERSION (non-LTS; allowed for internal testing)" ;;
    *) fail "bundled node --version failed ('$NODE_VERSION')" ;;
  esac
  if [[ -f "$RUNTIME_RESOURCES/manifest.json" ]]; then
    MANIFEST_NODE="$(python3 - "$RUNTIME_RESOURCES/manifest.json" <<'PY' 2>/dev/null || true
import json
import sys
try:
    with open(sys.argv[1]) as f:
        print(json.load(f)["node"]["version"])
except Exception:
    pass
PY
)"
    if [[ "$MANIFEST_NODE" == "$NODE_VERSION" ]]; then
      ok "manifest.json node version matches binary ($NODE_VERSION)"
    else
      fail "manifest.json node version '$MANIFEST_NODE' != binary '$NODE_VERSION' (stale runtime?)"
    fi
  fi
else
  fail "bundled node missing or not executable: $NODE_BIN"
fi

HELPER_ENV=(env -u BROWSEOKAY_NODE -u BROWSEOKAY_SDK_PATH)
for LAUNCHER in "$RUNTIME_RESOURCES/browseokay" "$RUNTIME_HELPER/browseokay"; do
  [[ -e "$LAUNCHER" ]] || { fail "launcher missing: ${LAUNCHER#"$APP/"}"; continue; }
  if VERSION_OUT="$("${HELPER_ENV[@]}" "$LAUNCHER" --version 2>&1)"; then
    case "$VERSION_OUT" in
      browseokay\ *) ok "browseokay --version: $VERSION_OUT" ;;
      *) fail "unexpected browseokay --version output: $VERSION_OUT" ;;
    esac
  else
    fail "browseokay --version failed: $VERSION_OUT"
  fi
  if CLI_OUT="$(cd /tmp && "${HELPER_ENV[@]}" "$LAUNCHER" skill 2>&1 | head -n 3)"; then
    case "$CLI_OUT" in
      *browseokay*) ok "browseokay skill resolves the bundled SDK (${LAUNCHER#"$APP/"})" ;;
      *) fail "browseokay skill did not print the browseokay guide: $CLI_OUT" ;;
    esac
  else
    fail "browseokay skill failed"
  fi
done
if [[ -x "$NODE_BIN" && -f "$RUNTIME_RESOURCES/cli.mjs" ]]; then
  if DIRECT_OUT="$(env -u BROWSEOKAY_NODE -u BROWSEOKAY_SDK_PATH "$NODE_BIN" "$RUNTIME_RESOURCES/cli.mjs" --version 2>&1)"; then
    ok "node cli.mjs --version: $DIRECT_OUT"
  else
    fail "node cli.mjs --version failed: $DIRECT_OUT"
  fi
  if "$NODE_BIN" --check "$RUNTIME_RESOURCES/cli.mjs" >/dev/null 2>&1; then
    ok "helper modules parse with the bundled node"
  else
    fail "helper modules do not parse with the bundled node"
  fi
fi

# ---------------------------------------------------------------------------
section "signature + hardened runtime"
CODESIGN_INFO="$(codesign -dv --verbose=4 "$APP" 2>&1 || true)"
if printf '%s' "$CODESIGN_INFO" | grep -q 'Signature=adhoc\|flags=.*(adhoc'; then
  if [[ "$REQUIRE_SIGNED" == "1" ]]; then
    fail "app is ad-hoc signed (--require-signed)"
  else
    warn "app is ad-hoc signed (no distribution identity; expected for local builds)"
  fi
  SIGNED_REAL=0
else
  SIGNED_REAL=1
  if codesign --verify --deep --strict --verbose=2 "$APP" >/dev/null 2>&1; then
    ok "codesign --verify --deep --strict passes"
  else
    fail "codesign --verify --deep --strict failed"
  fi
  if printf '%s' "$CODESIGN_INFO" | grep -q 'flags=.*(.*runtime.*)'; then
    ok "hardened runtime is enabled (--options runtime)"
  else
    fail "hardened runtime bit is missing (sign with --options runtime)"
  fi
  if [[ -x "$NODE_BIN" ]]; then
    NODE_ENTS="$(codesign -d --entitlements :- "$NODE_BIN" 2>/dev/null || true)"
    if printf '%s' "$NODE_ENTS" | grep -q 'com.apple.security.cs.allow-jit'; then
      ok "bundled node has com.apple.security.cs.allow-jit"
    else
      fail "bundled node lacks com.apple.security.cs.allow-jit (JIT will crash under hardened runtime)"
    fi
    if codesign --verify --strict "$NODE_BIN" >/dev/null 2>&1; then
      ok "bundled node signature verifies"
    else
      fail "bundled node signature does not verify"
    fi
  fi
fi

# ---------------------------------------------------------------------------
section "launch test (app --version)"
if [[ "$SKIP_LAUNCH" == "1" ]]; then
  warn "launch test skipped (--skip-launch)"
elif [[ -x "$MAIN_EXEC" ]]; then
  LAUNCH_LOG="$(mktemp "${TMPDIR:-/tmp}/browseokay-launch.XXXXXX")"
  ( cd /tmp && "$MAIN_EXEC" --version >"$LAUNCH_LOG" 2>&1 ) &
  LAUNCH_PID=$!
  LAUNCH_MAX=60
  # Portable layout: the first launch validates 500+ Mach-O files (observed up
  # to ~178s on a cold install). Allow up to 6 minutes before failing.
  [[ -n "$PORTABLE_DIR" ]] && LAUNCH_MAX=720
  LAUNCH_WAIT=0
  while kill -0 "$LAUNCH_PID" 2>/dev/null && [[ "$LAUNCH_WAIT" -lt "$LAUNCH_MAX" ]]; do
    sleep 0.5
    LAUNCH_WAIT=$((LAUNCH_WAIT + 1))
  done
  if kill -0 "$LAUNCH_PID" 2>/dev/null; then
    kill -9 "$LAUNCH_PID" 2>/dev/null || true
    wait "$LAUNCH_PID" 2>/dev/null || true
    fail "app did not exit within $((LAUNCH_MAX / 2))s of --version (cold portable first launch can take minutes; re-run after warmup if this is a cold copy)"
  else
    LAUNCH_STATUS=0
    wait "$LAUNCH_PID" 2>/dev/null || LAUNCH_STATUS=$?
    LAUNCH_VERSION="$(grep -oE '^(Chromium|Browseokay) [0-9]+\.[0-9]+\.[0-9]+(\.[0-9]+)?' "$LAUNCH_LOG" |
      sed -n '1p')"
    if [[ "$LAUNCH_STATUS" == "0" && -n "$LAUNCH_VERSION" ]]; then
      ok "app launches and prints a version: $LAUNCH_VERSION"
    else
      fail "app --version failed (exit $LAUNCH_STATUS): $(head -n 3 "$LAUNCH_LOG" | tr '\n' ' ')"
      warn "if this is the component-build out/Release app, it is NOT movable; use out/Dist or scripts/make-self-contained.sh (internal testing only)"
    fi
  fi
  rm -f "$LAUNCH_LOG"
else
  fail "cannot launch test: $MAIN_EXEC is missing"
fi

# ---------------------------------------------------------------------------
section "render smoke (real navigation/commit gate)"
# A launching app is not a working browser. The component-build self-contained
# fallback launches, serves AgentChannel and then never commits a navigation
# (target URL set, document.readyState stays about:blank, CDP Page.navigate
# times out). This smoke drives the bundle's own helper over the real UDS
# channel and requires BOTH a data: URL and a loopback HTTP navigation to render
# observable content. FAIL here means "not installable as a browser".
if [[ "$SKIP_RENDER" == "1" ]]; then
  warn "render smoke skipped (--skip-render); NOT safe for delivery"
elif [[ ! -x "$MAIN_EXEC" || ! -x "$RUNTIME_RESOURCES/browseokay" || ! -x "$NODE_BIN" ]]; then
  fail "render smoke cannot run: main executable / bundled helper / node missing"
else
  RWORK="$(mktemp -d "${TMPDIR:-/tmp}/browseokay-render.XXXXXX")"
  RSOCK="$RWORK/agent.sock"
  (
    cd /tmp
    "$MAIN_EXEC" --user-data-dir="$RWORK/udd" --no-first-run \
      --no-default-browser-check --no-proxy-server \
      --browseokay-enable-agent-channel \
      --browseokay-agent-sock="$RSOCK" >"$RWORK/app.log" 2>&1
  ) &
  RENDER_APP_PID=$!
  RSOCK_OK=0
  RSOCK_TRIES=120
  [[ -n "$PORTABLE_DIR" ]] && RSOCK_TRIES=600
  for _ in $(seq 1 "$RSOCK_TRIES"); do
    if [[ -S "$RSOCK" ]]; then RSOCK_OK=1; break; fi
    kill -0 "$RENDER_APP_PID" 2>/dev/null || break
    sleep 0.5
  done
  if [[ "$RSOCK_OK" != "1" ]]; then
    fail "render smoke: agent socket did not appear (app exited?)"
    tail -n 8 "$RWORK/app.log" | sed 's/^/         /'
  else
    # Local loopback HTTP fixture. A data: URL only exercises the renderer; the
    # known fallback bug is a navigation that never commits over the network
    # stack, so the HTTP tab is the actual gate. 127.0.0.1 also keeps the test
    # independent of the internet and of any host proxy.
    mkdir -p "$RWORK/www"
    printf '%s' '<html><head><title>render-ok</title></head><body><h1>render-ok</h1></body></html>' >"$RWORK/www/index.html"
    RENDER_URL=""
    RENDER_PORT="$(python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); print(s.getsockname()[1]); s.close()' 2>/dev/null || true)"
    if [[ -z "$RENDER_PORT" ]]; then
      fail "render smoke: could not allocate a loopback HTTP port"
    else
      python3 -m http.server "$RENDER_PORT" --bind 127.0.0.1 --directory "$RWORK/www" >"$RWORK/http.log" 2>&1 &
      RENDER_HTTP_PID=$!
      RENDER_URL="http://127.0.0.1:$RENDER_PORT/"
      RENDER_HTTP_OK=0
      for _ in $(seq 1 40); do
        if curl -sf -o /dev/null --max-time 2 "$RENDER_URL"; then RENDER_HTTP_OK=1; break; fi
        sleep 0.25
      done
      if [[ "$RENDER_HTTP_OK" != "1" ]]; then
        fail "render smoke: loopback HTTP fixture did not start ($RENDER_URL)"
        RENDER_URL=""
      fi
    fi
    # External HTTPS navigation is the stage that catches the component-build
    # fallback regression: the tab URL is set but the document never commits.
    # Reachability is checked first so "no network" (warn/skip) is not confused
    # with "the browser is broken" (hard FAIL).
    RENDER_EXTERNAL_URL="${BROWSEOKAY_RENDER_EXTERNAL_URL:-https://example.com/}"
    if [[ -n "$RENDER_EXTERNAL_URL" ]]; then
      if ! curl -sf -o /dev/null --max-time 8 "$RENDER_EXTERNAL_URL"; then
        warn "render smoke: external URL unreachable ($RENDER_EXTERNAL_URL); external navigation stage skipped"
        RENDER_EXTERNAL_URL=""
      fi
    fi
    if [[ -n "$RENDER_URL" ]]; then
      cat >"$RWORK/smoke.mjs" <<'SMOKE_JS'
const stamp = Date.now();
const dump = (v) => { try { return JSON.stringify(v); } catch { return String(v); } };
const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

async function waitForRender(label, timeoutMs) {
  const deadline = Date.now() + timeoutMs;
  let last = "";
  let attempts = 0;
  while (Date.now() < deadline) {
    attempts += 1;
    try {
      const snap = await ego.snapshot({ scope: "full_page", maxResultLength: 8000 });
      const content = snap && typeof snap === "object" ? String(snap.content ?? "") : "";
      const tabsRes = await ego.listTabs();
      const tabs = tabsRes && Array.isArray(tabsRes.tabs) ? tabsRes.tabs : [];
      const tabDump = dump(tabs);
      last = content.slice(0, 200).replace(/\\s+/g, " ") + " | " + tabDump.slice(0, 400);
      if (content.includes("render-ok") || tabDump.includes("render-ok")) {
        console.log(label + "_OK", attempts, "attempt(s)");
        return { ok: true, last };
      }
    } catch (error) {
      last = `snapshot/listTabs error: ${String(error && error.message ? error.message : error)}`;
    }
    await sleep(500);
  }
  console.log(label + "_FAIL_LAST", last);
  return { ok: false, last };
}

const space = await ego.createTaskSpace(`render-smoke-${stamp}`);
console.log("SPACE", dump(space));
if (!space || space.error) {
  console.error("RENDER_FAIL: createTaskSpace failed");
  process.exit(1);
}
if (typeof space.id !== "number" && typeof space.id !== "string") {
  console.error("RENDER_FAIL: createTaskSpace returned no id");
  process.exit(1);
}
ego.useTaskSpace(space.id);

// 1. data: URL - renderer-side commit sanity. A real page takes a couple of
// seconds before the accessibility snapshot exposes its text, so poll.
const dataTab = await ego.createTab(
  "data:text/html,<html><head><title>render-ok</title></head>" +
    "<body><h1 id='h'>render-ok</h1></body></html>",
);
console.log("DATA_TAB", dump(dataTab));
const dataResult = await waitForRender("DATA", 20000);
if (!dataResult.ok) {
  console.error("RENDER_FAIL: data: URL did not render its content");
  process.exit(1);
}

// 2. loopback HTTP URL - the navigation/commit gate (known fallback failure:
// target URL set but the document never commits, CDP Page.navigate times out).
const httpUrl = process.env.RENDER_SMOKE_URL;
console.log("HTTP_URL", httpUrl);
try {
  const tab = await ego.createTab(httpUrl);
  console.log("HTTP_TAB", dump(tab));
} catch (error) {
  console.log("HTTP_CREATE_TAB_ERROR", String(error && error.message ? error.message : error));
}
const httpResult = await waitForRender("HTTP", 30000);
if (!httpResult.ok) {
  console.error("RENDER_FAIL: loopback HTTP navigation never committed (snapshot/tabs do not contain render-ok)");
  process.exit(1);
}

// 3. External HTTPS URL - the gate for the component-build fallback regression
// (URL is set on the target but the document never commits). The stage is
// skipped only when the harness cannot reach the URL at all (network absent).
const externalUrl = process.env.RENDER_EXTERNAL_URL || "";
if (externalUrl) {
  console.log("EXTERNAL_URL", externalUrl);
  try {
    const tab = await ego.createTab(externalUrl);
    console.log("EXTERNAL_TAB", dump(tab));
  } catch (error) {
    console.log("EXTERNAL_CREATE_TAB_ERROR", String(error && error.message ? error.message : error));
  }
  const deadline = Date.now() + 30000;
  let extOk = false;
  let extLast = "";
  while (Date.now() < deadline) {
    try {
      const snap = await ego.snapshot({ scope: "full_page", maxResultLength: 8000 });
      const content = snap && typeof snap === "object" ? String(snap.content ?? "") : "";
      const tabsRes = await ego.listTabs();
      const tabs = tabsRes && Array.isArray(tabsRes.tabs) ? tabsRes.tabs : [];
      const tabDump = dump(tabs);
      const trimmed = content.replace(/\s+/g, " ").trim();
      extLast = trimmed.slice(0, 200) + " | " + tabDump.slice(0, 400);
      const committed = (trimmed.length > 0 && trimmed !== "root") || tabDump.includes("Example");
      if (committed) {
        extOk = true;
        break;
      }
    } catch (error) {
      extLast = `snapshot/listTabs error: ${String(error && error.message ? error.message : error)}`;
    }
    await sleep(500);
  }
  if (!extOk) {
    console.log("EXTERNAL_FAIL_LAST", extLast);
    console.error("RENDER_FAIL: external URL navigation never committed (document stayed blank/root)");
    process.exit(1);
  }
  console.log("EXTERNAL_OK");
} else {
  console.log("EXTERNAL_SKIPPED");
}
console.log("RENDER_OK");
SMOKE_JS
      (
        cd /tmp
        BROWSEOKAY_AGENT_SOCK="$RSOCK" RENDER_SMOKE_URL="$RENDER_URL" \
          RENDER_EXTERNAL_URL="$RENDER_EXTERNAL_URL" \
          "$RUNTIME_RESOURCES/browseokay" nodejs <"$RWORK/smoke.mjs" >"$RWORK/helper.log" 2>&1
      ) &
      RENDER_HELPER_PID=$!
      RENDER_WAIT=0
      RENDER_MAX=240
      [[ -n "$PORTABLE_DIR" ]] && RENDER_MAX=600
      while kill -0 "$RENDER_HELPER_PID" 2>/dev/null && [[ "$RENDER_WAIT" -lt "$RENDER_MAX" ]]; do
        sleep 0.5
        RENDER_WAIT=$((RENDER_WAIT + 1))
      done
      if kill -0 "$RENDER_HELPER_PID" 2>/dev/null; then
        kill -9 "$RENDER_HELPER_PID" 2>/dev/null || true
        wait "$RENDER_HELPER_PID" 2>/dev/null || true
        fail "render smoke timed out (navigation never committed?)"
        tail -n 14 "$RWORK/helper.log" | sed 's/^/         /'
      else
        RENDER_STATUS=0
        wait "$RENDER_HELPER_PID" 2>/dev/null || RENDER_STATUS=$?
        if [[ "$RENDER_STATUS" == "0" ]] && grep -q '^RENDER_OK' "$RWORK/helper.log"; then
          ok "render smoke: data: URL + loopback HTTP + external HTTPS navigation all committed and rendered"
        else
          fail "render smoke failed (exit $RENDER_STATUS): navigation did not commit/observe render-ok"
          grep -E 'RENDER_FAIL|DATA_|HTTP_|LAST|Error' "$RWORK/helper.log" |
            sed -n '1,14p' | sed 's/^/         /'
        fi
      fi
    fi
  fi
  kill -TERM "$RENDER_APP_PID" 2>/dev/null || true
  for _ in $(seq 1 30); do
    kill -0 "$RENDER_APP_PID" 2>/dev/null || break
    sleep 0.5
  done
  kill -9 "$RENDER_APP_PID" 2>/dev/null || true
  wait "$RENDER_APP_PID" 2>/dev/null || true
  if [[ -n "${RENDER_HTTP_PID:-}" ]]; then
    kill -9 "$RENDER_HTTP_PID" 2>/dev/null || true
    wait "$RENDER_HTTP_PID" 2>/dev/null || true
  fi
  # Chromium helpers carry the isolated user-data-dir in their command line.
  pkill -9 -f "$RWORK" 2>/dev/null || true
  rm -rf "$RWORK"
fi


# ---------------------------------------------------------------------------
section "Gatekeeper (informational)"
SPCTL_OUT="$(spctl -a -vvv -t exec "$APP" 2>&1 || true)"
if printf '%s' "$SPCTL_OUT" | grep -q 'accepted'; then
  ok "Gatekeeper accepts the app"
else
  warn "Gatekeeper rejects the app (expected: no Developer ID certificate, no notarization)"
  printf '%s\n' "$SPCTL_OUT" | head -n 3 | sed 's/^/         /'
fi

# ---------------------------------------------------------------------------
printf '\n== summary ==\n'
printf '  PASS: %d   WARN: %d   FAIL: %d\n' "$PASS" "$WARN" "$FAIL"
printf '  app:     %s\n' "$APP"
printf '  runtime: %s\n' "$(du -sh "$RUNTIME_HELPER" 2>/dev/null | awk '{print $1}')"
printf '  node:    %s\n' "${NODE_VERSION:-missing}"
if [[ -n "$PORTABLE_DIR" ]]; then
  printf '  portable dir: %s (%s sibling dylibs)\n' "$PORTABLE_DIR" "${PORTABLE_DYLIB_COUNT:-?}"
fi
if [[ "$FAIL" != "0" ]]; then
  printf 'verify-bundle: FAILED\n'
  exit 1
fi
printf 'verify-bundle: OK'
[[ "$SIGNED_REAL" == "0" ]] && printf ' (ad-hoc signed: local/internal use only)'
printf '\n'
