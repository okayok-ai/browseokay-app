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
#     browseokay-browser works, the ego-browser SDK resolves and `skill` prints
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
Usage: scripts/verify-bundle.sh [--app PATH] [--skip-launch] [--require-signed]
                                [--expected-version-prefix 0.1.] [--quiet]
  --app PATH                 .app to verify (default: out/Dist, then release DMG mount, then out/Release)
  --skip-launch              skip the "app --version" launch test
  --require-signed           fail on ad-hoc / unsigned bundle
  --allow-legacy-rpaths      downgrade out-of-bundle LC_RPATH entries to WARN
                             (only for the component-build self-contained fallback)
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
[[ -d "$APP" ]] || {
  printf '[verify] ERROR: app not found: %s\n' "$APP" >&2
  exit 2
}
[[ "$APP" == /* ]] || APP="$(cd "$(dirname "$APP")" && pwd)/$(basename "$APP")"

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

# ---------------------------------------------------------------------------
section "self-containment (otool dependencies + LC_RPATH)"
SCAN_REPORT="$(mktemp "${TMPDIR:-/tmp}/browseokay-verify-otool.XXXXXX")"
trap 'rm -f "$SCAN_REPORT"' EXIT
python3 - "$APP" >"$SCAN_REPORT" <<'PY'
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
contents = os.path.join(app, "Contents")
contents_prefix = contents + os.sep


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
    for line in run(["otool", "-L", path]).splitlines()[1:]:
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
        if resolved != contents and not resolved.startswith(contents_prefix):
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
for path in "$NODE_BIN" "$RUNTIME_RESOURCES/browseokay-browser" "$RUNTIME_RESOURCES/cli.mjs" \
  "$RUNTIME_RESOURCES/index.js" "$RUNTIME_RESOURCES/agent-skills/ego-browser/SKILL.md" \
  "$RUNTIME_RESOURCES/ego-browser/SKILL.macos.md" "$RUNTIME_RESOURCES/manifest.json"; do
  if [[ -e "$path" ]]; then ok "exists: ${path#"$APP/"}"; else fail "missing: ${path#"$APP/"}"; fi
done
# Contents/Helpers only holds the Mach-O runtime plus symlinks to Resources
# (codesign rejects non-code files in a nested-code location).
for name in browseokay-browser cli.mjs; do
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
for LAUNCHER in "$RUNTIME_RESOURCES/browseokay-browser" "$RUNTIME_HELPER/browseokay-browser"; do
  [[ -e "$LAUNCHER" ]] || { fail "launcher missing: ${LAUNCHER#"$APP/"}"; continue; }
  if VERSION_OUT="$("${HELPER_ENV[@]}" "$LAUNCHER" --version 2>&1)"; then
    case "$VERSION_OUT" in
      browseokay-browser\ *) ok "browseokay-browser --version: $VERSION_OUT" ;;
      *) fail "unexpected browseokay-browser --version output: $VERSION_OUT" ;;
    esac
  else
    fail "browseokay-browser --version failed: $VERSION_OUT"
  fi
  if CLI_OUT="$(cd /tmp && "${HELPER_ENV[@]}" "$LAUNCHER" skill 2>&1 | head -n 3)"; then
    case "$CLI_OUT" in
      *ego-browser*) ok "browseokay-browser skill resolves the bundled SDK (${LAUNCHER#"$APP/"})" ;;
      *) fail "browseokay-browser skill did not print the ego-browser guide: $CLI_OUT" ;;
    esac
  else
    fail "browseokay-browser skill failed"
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
  LAUNCH_WAIT=0
  while kill -0 "$LAUNCH_PID" 2>/dev/null && [[ "$LAUNCH_WAIT" -lt 60 ]]; do
    sleep 0.5
    LAUNCH_WAIT=$((LAUNCH_WAIT + 1))
  done
  if kill -0 "$LAUNCH_PID" 2>/dev/null; then
    kill -9 "$LAUNCH_PID" 2>/dev/null || true
    wait "$LAUNCH_PID" 2>/dev/null || true
    fail "app did not exit within 30s of --version"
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
if [[ "$FAIL" != "0" ]]; then
  printf 'verify-bundle: FAILED\n'
  exit 1
fi
printf 'verify-bundle: OK'
[[ "$SIGNED_REAL" == "0" ]] && printf ' (ad-hoc signed: local/internal use only)'
printf '\n'
