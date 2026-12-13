#!/bin/bash
# Copyright 2026 okayok.ai
#
# sign-portable.sh — Developer ID deep-signing for the portable distribution.
#
# Input : a portable DMG (contains a Browseokay/ folder with Browseokay.app and
#         the 518 sibling *.dylib files) OR a portable folder. The input is
#         copied to a staging directory first; the source (out/Release or the
#         original DMG) is never modified.
# Output: release/Browseokay-<version>-portable<suffix>.dmg (default suffix
#         "-signed") and ...-portable<suffix>-mac.zip, plus sha256.
#
# Signing (Developer ID Application, hardened runtime, secure timestamp):
#   1. nested .app bundles (Alerts/Renderer/GPU/Aperitif helpers), deepest first;
#      renderer/GPU helpers get the Chromium entitlements (allow-jit);
#   2. every other Mach-O: the 518 sibling dylibs, framework internals, the
#      bundled node, crashpad, etc. `node` gets allow-jit /
#      allow-unsigned-executable-memory / disable-library-validation;
#   3. .framework bundles, deepest first;
#   4. the outer Browseokay.app with the minimal app entitlements.
#
# Does NOT notarize (see notarize.sh for submit/staple). Notarization requires
# the signatures to carry a secure timestamp, which this script adds by default.
#
# Usage:
#   scripts/sign-portable.sh --dmg <portable.dmg> [--out-dir DIR] [--suffix -signed]
#   scripts/sign-portable.sh --portable-dir <dir> [--out-dir DIR] [...]
#     --dmg PATH            portable DMG to sign (recommended input)
#     --portable-dir DIR    portable folder (DIR contains Browseokay.app + dylibs,
#                           or DIR/Browseokay/...)
#     --out-dir DIR         output dir (default /Volumes/Data1/workspace/okayok/release)
#     --suffix STR          filename suffix (default "-signed")
#     --identity ID         signing identity (default: first "Developer ID Application")
#     --no-timestamp        codesign without secure timestamp (NOT notarizable;
#                           for offline smoke tests only)
#     --jobs N              parallel codesign for sibling dylibs (default 4)
#     --keep-staging        keep the staging folder
#     --skip-verify         skip codesign --verify/spctl after signing
#     -h, --help
#
# Environment:
#   BROWSEOKAY_SIGN_IDENTITY   same as --identity
#   BROWSEOKAY_RELEASE_DIR     same as --out-dir
#   BROWSEOKAY_SIGN_JOBS       same as --jobs
#   BROWSEOKAY_KEYCHAIN_PASSWORD  if set, unlock login.keychain-db for signing
#                                 (never pass this on the command line/history;
#                                  it is used only for `security unlock-keychain`)
#
# Exit status: 0 on success; non-zero on any signing/verification failure.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
APP_REPO="$(cd "$SCRIPT_DIR/.." && pwd)"
WORKSPACE="$(cd "$APP_REPO/.." && pwd)"
ENT_DIR="$SCRIPT_DIR/entitlements"

INPUT_DMG=""
INPUT_DIR=""
OUT_DIR="${BROWSEOKAY_RELEASE_DIR:-$WORKSPACE/release}"
SUFFIX="-signed"
IDENTITY="${BROWSEOKAY_SIGN_IDENTITY:-}"
SIGN_TIMESTAMP=1
SIGN_JOBS="${BROWSEOKAY_SIGN_JOBS:-4}"
KEEP_STAGING=0
SKIP_VERIFY=0

log() { printf '[sign-portable] %s\n' "$*"; }
warn() { printf '[sign-portable] WARNING: %s\n' "$*" >&2; }
die() { printf '[sign-portable] ERROR: %s\n' "$*" >&2; exit 1; }

usage() {
  cat >&2 <<'U'
Usage: scripts/sign-portable.sh --dmg <portable.dmg> | --portable-dir <dir>
       [--out-dir DIR] [--suffix -signed] [--identity ID] [--no-timestamp]
       [--jobs N] [--keep-staging] [--skip-verify]

  --dmg PATH            portable DMG (contains Browseokay/ folder)
  --portable-dir DIR    portable folder (app + sibling dylibs)
  --out-dir DIR         output dir (default .../okayok/release)
  --suffix STR          output filename suffix (default "-signed")
  --identity ID         Developer ID Application identity
  --no-timestamp        no secure timestamp (not notarizable; smoke tests only)
  --jobs N              parallel codesign for sibling dylibs (default 4)
  --keep-staging        keep staging dir
  --skip-verify         skip post-sign verification
  -h, --help
U
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --dmg) INPUT_DMG="$2"; shift 2 ;;
    --portable-dir) INPUT_DIR="$2"; shift 2 ;;
    --out-dir) OUT_DIR="$2"; shift 2 ;;
    --suffix) SUFFIX="$2"; shift 2 ;;
    --identity) IDENTITY="$2"; shift 2 ;;
    --no-timestamp) SIGN_TIMESTAMP=0; shift ;;
    --jobs) SIGN_JOBS="$2"; shift 2 ;;
    --keep-staging) KEEP_STAGING=1; shift ;;
    --skip-verify) SKIP_VERIFY=1; shift ;;
    -h|--help) usage; exit 0 ;;
    *) die "unknown argument: $1 (see --help)" ;;
  esac
done
[[ -n "$INPUT_DMG" || -n "$INPUT_DIR" ]] || die "pass --dmg <portable.dmg> or --portable-dir <dir> (see --help)"
[[ ! ( -n "$INPUT_DMG" && -n "$INPUT_DIR" ) ]] || die "pass only one of --dmg / --portable-dir"
[[ -n "$SUFFIX" ]] || die "--suffix must not be empty"

# --- resolve signing identity ------------------------------------------------
if [[ -z "$IDENTITY" ]]; then
  IDENTITY="$(security find-identity -v -p codesigning 2>/dev/null |
    sed -n 's/.*"\(Developer ID Application:.*\)"/\1/p' | head -n 1)"
fi
[[ -n "$IDENTITY" ]] || die "no Developer ID Application identity found; import the certificate or pass --identity"
if ! security find-identity -v -p codesigning 2>/dev/null | grep -Fq "$IDENTITY"; then
  die "identity not present in the keychain: $IDENTITY"
fi
log "identity: $IDENTITY"

# Optional keychain unlock. The password is only passed to `security` and is
# never echoed/written anywhere.
if [[ -n "${BROWSEOKAY_KEYCHAIN_PASSWORD:-}" ]]; then
  security unlock-keychain -p "$BROWSEOKAY_KEYCHAIN_PASSWORD" login.keychain-db >/dev/null 2>&1 ||
    die "security unlock-keychain failed"
  log "keychain unlocked (login.keychain-db)"
fi

# --- stage the portable folder ----------------------------------------------
STAGE="$(mktemp -d "${TMPDIR:-/tmp}/browseokay-sign-stage.XXXXXX")"
MOUNT=""
cleanup() {
  [[ -n "$MOUNT" ]] && hdiutil detach "$MOUNT" >/dev/null 2>&1 || true
  [[ -n "$MOUNT" ]] && rmdir "$MOUNT" >/dev/null 2>&1 || true
  if [[ "$KEEP_STAGING" == "1" ]]; then
    printf '[sign-portable] staging kept: %s\n' "$STAGE"
  else
    rm -rf "$STAGE"
  fi
}
trap cleanup EXIT

stage_from_dir() {
  local dir="$1" src
  if [[ -d "$dir/Browseokay/Browseokay.app" ]]; then
    src="$dir/Browseokay"
  elif [[ -d "$dir/Browseokay.app" ]]; then
    src="$dir"
  else
    die "not a portable folder (expected $dir/Browseokay/Browseokay.app or $dir/Browseokay.app): $dir"
  fi
  ditto "$src" "$STAGE/Browseokay"
}

if [[ -n "$INPUT_DMG" ]]; then
  [[ -f "$INPUT_DMG" ]] || die "DMG not found: $INPUT_DMG"
  MOUNT="$(mktemp -d "${TMPDIR:-/tmp}/browseokay-sign-mnt.XXXXXX")"
  hdiutil attach -nobrowse -readonly -mountpoint "$MOUNT" "$INPUT_DMG" >/dev/null ||
    die "failed to attach $INPUT_DMG"
  if [[ -d "$MOUNT/Browseokay/Browseokay.app" ]]; then
    ditto "$MOUNT/Browseokay" "$STAGE/Browseokay"
  elif [[ -d "$MOUNT/Browseokay.app" ]]; then
    ditto "$MOUNT" "$STAGE/Browseokay"
  else
    die "unexpected DMG layout: no Browseokay/Browseokay.app or Browseokay.app at root"
  fi
  hdiutil detach "$MOUNT" >/dev/null 2>&1 || true
  rmdir "$MOUNT" >/dev/null 2>&1 || true
  MOUNT=""
else
  [[ -d "$INPUT_DIR" ]] || die "portable dir not found: $INPUT_DIR"
  stage_from_dir "$INPUT_DIR"
fi

PORTABLE="$STAGE/Browseokay"
APP="$PORTABLE/Browseokay.app"
[[ -d "$APP" ]] || die "staged app missing: $APP"
VERSION="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$APP/Contents/Info.plist" 2>/dev/null || true)"
[[ -n "$VERSION" ]] || die "cannot read CFBundleShortVersionString from staged app"
DYLIB_COUNT="$(find "$PORTABLE" -maxdepth 1 -name '*.dylib' -type f | wc -l | tr -d ' ')"
[[ "$DYLIB_COUNT" -gt 0 ]] || die "portable staging has no sibling dylibs — is this really a portable package?"
log "staged: $PORTABLE ($DYLIB_COUNT sibling dylibs, version $VERSION)"
chmod -R u+w "$PORTABLE" 2>/dev/null || true

# --- signing helpers --------------------------------------------------------
TS_ARGS=()
[[ "$SIGN_TIMESTAMP" == "1" ]] && TS_ARGS+=(--timestamp)

codesign_one() {
  local path="$1" ent="$2"
  if [[ -n "$ent" && -f "$ent" ]]; then
    codesign --force --sign "$IDENTITY" --options runtime ${TS_ARGS[@]+"${TS_ARGS[@]}"} \
      --entitlements "$ent" "$path"
  else
    codesign --force --sign "$IDENTITY" --options runtime ${TS_ARGS[@]+"${TS_ARGS[@]}"} "$path"
  fi
}

entitlements_for_macho() {
  case "$1" in
    "$APP"/Contents/Helpers/browseokay-agent/node | "$PORTABLE"/node)
      printf '%s\n' "$ENT_DIR/browseokay-agent-node.plist" ;;
    *"Helper (Renderer)"* | *"Helper (Aperitif Renderer)"*)
      printf '%s\n' "$ENT_DIR/helper-renderer.plist" ;;
    *"Helper (GPU)"* | *"Helper (Aperitif GPU)"*)
      printf '%s\n' "$ENT_DIR/helper-gpu.plist" ;;
    *) printf '\n' ;;
  esac
}

entitlements_for_bundle() {
  case "$1" in
    *"Helper (Renderer).app" | *"Helper (Aperitif Renderer).app")
      printf '%s\n' "$ENT_DIR/helper-renderer.plist" ;;
    *"Helper (GPU).app" | *"Helper (Aperitif GPU).app")
      printf '%s\n' "$ENT_DIR/helper-gpu.plist" ;;
    *) printf '\n' ;;
  esac
}

is_macho() { file -b "$1" 2>/dev/null | grep -q 'Mach-O'; }

# 1. nested .app bundles, deepest first
log "signing nested .app bundles"
while IFS= read -r bundle; do
  [[ "$bundle" == "$APP" ]] && continue
  ent="$(entitlements_for_bundle "$bundle")"
  codesign_one "$bundle" "$ent"
done < <(find "$APP/Contents" -depth -name '*.app' -type d -print |
  awk -F/ '{print NF"\t"$0}' | sort -rn -k1,1 | cut -f2-)

# 2a. sibling dylibs (portable runtime, outside the app bundle) — parallel
log "signing $DYLIB_COUNT sibling dylibs (jobs=$SIGN_JOBS, timestamp=$SIGN_TIMESTAMP)"
if [[ "$SIGN_TIMESTAMP" == "1" ]]; then
  find "$PORTABLE" -maxdepth 1 -name '*.dylib' -type f -print0 |
    xargs -0 -n 1 -P "$SIGN_JOBS" codesign --force --sign "$IDENTITY" \
      --options runtime --timestamp
else
  find "$PORTABLE" -maxdepth 1 -name '*.dylib' -type f -print0 |
    xargs -0 -n 1 -P "$SIGN_JOBS" codesign --force --sign "$IDENTITY" \
      --options runtime
fi

# 2b. remaining Mach-O inside the app (skip main exec / helper-app execs)
log "signing app-internal Mach-O files"
while IFS= read -r macho; do
  [[ "$macho" == "$APP/Contents/MacOS/"* ]] && continue
  case "$macho" in
    *.app/Contents/MacOS/*) continue ;;
  esac
  ent="$(entitlements_for_macho "$macho")"
  codesign_one "$macho" "$ent"
done < <(
  roots=()
  for r in "$APP/Contents/MacOS" "$APP/Contents/Frameworks" "$APP/Contents/Helpers" "$APP/Contents/Library" "$APP/Contents/Resources/browseokay-agent"; do
    [[ -d "$r" ]] && roots+=("$r")
  done
  find ${roots[@]+"${roots[@]}"} -type f -print | while IFS= read -r f; do
    if is_macho "$f"; then
      printf '%s\t%s\n' "$(printf '%s\n' "$f" | awk -F/ '{print NF}')" "$f"
    fi
  done | sort -rn -k1,1 | cut -f2-
)

# 3. frameworks, deepest first
log "signing .framework bundles"
while IFS= read -r bundle; do
  codesign_one "$bundle" ""
done < <(find "$APP/Contents" -depth -name '*.framework' -type d -print |
  awk -F/ '{print NF"\t"$0}' | sort -rn -k1,1 | cut -f2-)

# 4. outer app, minimal entitlements
log "signing outer app"
codesign_one "$APP" "$ENT_DIR/browseokay-app-minimal.plist"

# --- verification -----------------------------------------------------------
if [[ "$SKIP_VERIFY" != "1" ]]; then
  log "codesign --verify --deep --strict Browseokay.app"
  codesign --verify --deep --strict --verbose=2 "$APP"

  log "verifying sibling dylib signatures"
  bad=0
  total=0
  while IFS= read -r f; do
    total=$((total + 1))
    codesign --verify --strict "$f" >/dev/null 2>&1 || {
      bad=$((bad + 1))
      warn "signature verify failed: $f"
    }
  done < <(find "$PORTABLE" -maxdepth 1 -name '*.dylib' -type f -print)
  [[ "$bad" == "0" ]] || die "$bad/$total sibling dylibs failed signature verification"
  log "sibling dylib signatures OK ($total)"

  log "codesign -dv Browseokay.app"
  codesign -dv --verbose=4 "$APP" 2>&1 | grep -E 'Identifier=|flags=|Authority=|TeamIdentifier=|Sealed Resources' \
    | sed 's/^/  /' || true
  log "spctl -a -vv Browseokay.app"
  spctl -a -vv "$APP" 2>&1 | sed 's/^/  /' || true
fi

# --- rebuild portable DMG/ZIP ----------------------------------------------
mkdir -p "$OUT_DIR"
DMG="$OUT_DIR/Browseokay-$VERSION-portable$SUFFIX.dmg"
ZIP="$OUT_DIR/Browseokay-$VERSION-portable$SUFFIX-mac.zip"
log "creating $DMG"
rm -f "$DMG"
hdiutil create -quiet -volname "Browseokay $VERSION" -srcfolder "$STAGE" -ov -format UDZO "$DMG"
hdiutil verify "$DMG" >/dev/null
log "creating $ZIP"
rm -f "$ZIP"
(cd "$STAGE" && zip -q -r -y "$ZIP" Browseokay)

log "== artifacts =="
ls -lh "$DMG" "$ZIP"
shasum -a 256 "$DMG" "$ZIP"
printf 'SIGNED_DMG=%s\nSIGNED_ZIP=%s\n' "$DMG" "$ZIP"
if [[ "$SIGN_TIMESTAMP" != "1" ]]; then
  warn "--no-timestamp used: these signatures are NOT notarizable"
fi
log "done (signed with Developer ID; not notarized — use notarize.sh for submit/staple)"
