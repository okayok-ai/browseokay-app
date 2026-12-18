#!/bin/bash
# Copyright 2026 okayok.ai
#
# package-app.sh — turn a built Browseokay.app into an installable, signed
# (Apple Development + hardened runtime) DMG/ZIP for internal testers.
#
# What it does
#   1. ditto the app out of the build tree into a throwaway staging directory
#      (so signing never mutates out/ and the result is repeatable).
#   2. optionally make a component build self-contained (--self-contained).
#   3. refresh the bundled agent runtime from
#      scripts/stage-agent-runtime.sh (unless --use-build-runtime).
#   4. codesign deepest-first: every Mach-O in Frameworks/Helpers, then nested
#      .framework/.app bundles, then Browseokay.app itself. The bundled node
#      gets allow-jit/allow-unsigned-executable-memory, renderer/GPU helpers
#      get their Chromium entitlements. Hardened runtime is enabled.
#   5. verify the signature with codesign --verify --deep --strict.
#   6. build a UDZO DMG (plus a ZIP) in /Volumes/Data1/workspace/okayok/release/
#      and print codesign/spctl/shasum/size diagnostics.
#
# This machine has NO Developer ID certificate, so the result cannot be
# notarized and Gatekeeper will not accept it on another Mac. Internal testers
# must right-click → Open (or `xattr -dr com.apple.quarantine`). See
# fixes-package.md §limitations.
#
# Usage
#   scripts/package-app.sh [options]
#     --app PATH              built .app (default: out/Dist/Browseokay.app,
#                             falling back to out/Release/Browseokay.app)
#     --out-dir DIR           where the DMG/ZIP go (default: .../okayok/release)
#     --identity IDENTITY     codesign identity (default: BROWSEOKAY_SIGN_IDENTITY,
#                             else the first "Apple Development" identity)
#     --adhoc                 sign ad-hoc ("-") instead of with a certificate
#     --no-sign               skip signing (debugging only)
#     --no-dmg                sign + verify only, do not build DMG/ZIP
#     --self-contained        copy out/<build>/*.dylib into Contents/Frameworks
#                             and repair rpaths first. ARCHIVAL ONLY: the result
#                             has a KNOWN RENDER DEFECT (external HTTP(S)
#                             navigation never commits) and must NOT be
#                             delivered; use the out/Dist non-component build.
#     --use-build-runtime     do not refresh the agent runtime from staging
#     --require-build-runtime fail if the build did not bundle the runtime
#                             (instead of injecting it from staging)
#     --keep-staging          keep the temporary staging directory
#     --filename-suffix STR   suffix for the DMG/ZIP names (default
#                             "-selfcontained" when --self-contained is used)
#     --stage-dir DIR         agent runtime stage dir (default:
#                             .../okayok/.stage/browseokay-agent)
#     -h, --help
#
# Exit status: 0 when the packaged app verifies; non-zero otherwise.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
APP_REPO="$(cd "$SCRIPT_DIR/.." && pwd)"
WORKSPACE="$(cd "$APP_REPO/.." && pwd)"

CHROMIUM_SRC="${CHROMIUM_SRC:-$WORKSPACE/chromium/src}"
OUT_DIR="${BROWSEOKAY_RELEASE_DIR:-$WORKSPACE/release}"
ENT_DIR="$SCRIPT_DIR/entitlements"
STAGE_DIR="${BROWSEOKAY_AGENT_STAGE:-$WORKSPACE/.stage/browseokay-agent}"
PRODUCT_NAME="Browseokay"

APP_IN=""
IDENTITY="${BROWSEOKAY_SIGN_IDENTITY:-}"
ADHOC=0
DO_SIGN=1
DO_DMG=1
SELF_CONTAINED=0
FILENAME_SUFFIX=""
FILENAME_SUFFIX_SET=0
USE_BUILD_RUNTIME=0
REQUIRE_BUILD_RUNTIME=0
KEEP_STAGING=0

log() { printf '[package] %s\n' "$*"; }
warn() { printf '[package] WARNING: %s\n' "$*" >&2; }
die() {
  printf '[package] ERROR: %s\n' "$*" >&2
  exit 1
}

usage() {
  cat >&2 <<'EOF'
Usage: scripts/package-app.sh [options]

  --app PATH              built .app (default out/Dist/Browseokay.app, then out/Release)
  --out-dir DIR           DMG/ZIP output dir (default /Volumes/Data1/workspace/okayok/release)
  --identity IDENTITY     codesign identity (default: first "Apple Development" identity)
  --adhoc                 sign ad-hoc ("-")
  --no-sign               skip signing
  --no-dmg                sign + verify only
  --self-contained        ARCHIVAL ONLY (known render defect, do not ship):
                          copy component-build dylibs into the bundle first
  --use-build-runtime     keep the runtime that the build bundled (no staging refresh)
  --require-build-runtime fail instead of injecting the runtime when the build did not bundle it
  --keep-staging          keep the temporary staging directory
  --filename-suffix STR   suffix for the DMG/ZIP names (default "-selfcontained"
                          when --self-contained is passed)
  --stage-dir DIR         agent runtime stage dir
  -h, --help
EOF
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --app) APP_IN="$2"; shift 2 ;;
    --out-dir) OUT_DIR="$2"; shift 2 ;;
    --identity) IDENTITY="$2"; shift 2 ;;
    --stage-dir) STAGE_DIR="$2"; shift 2 ;;
    --adhoc) ADHOC=1; shift ;;
    --no-sign) DO_SIGN=0; shift ;;
    --no-dmg) DO_DMG=0; shift ;;
    --self-contained) SELF_CONTAINED=1; shift ;;
    --use-build-runtime) USE_BUILD_RUNTIME=1; shift ;;
    --require-build-runtime) REQUIRE_BUILD_RUNTIME=1; shift ;;
    --keep-staging) KEEP_STAGING=1; shift ;;
    --filename-suffix) FILENAME_SUFFIX="$2"; FILENAME_SUFFIX_SET=1; shift 2 ;;
    -h|--help) usage; exit 0 ;;
    *) die "unknown argument: $1 (see --help)" ;;
  esac
done

# The component fallback is an ARCHIVAL artifact: it has a known render defect
# (external navigation never commits), so label it so it can never be confused
# with the real non-component release DMG built from out/Dist.
if [[ "$SELF_CONTAINED" == "1" && "$FILENAME_SUFFIX_SET" == "0" ]]; then
  FILENAME_SUFFIX="-selfcontained"
fi

# --- locate the app ----------------------------------------------------------
if [[ -z "$APP_IN" ]]; then
  if [[ -d "$CHROMIUM_SRC/out/Dist/Browseokay.app" ]]; then
    APP_IN="$CHROMIUM_SRC/out/Dist/Browseokay.app"
  elif [[ -d "$CHROMIUM_SRC/out/Release/Browseokay.app" ]]; then
    APP_IN="$CHROMIUM_SRC/out/Release/Browseokay.app"
    warn "no out/Dist build; falling back to the component-build out/Release app"
  else
    die "no built app found (looked in out/Dist and out/Release); pass --app"
  fi
fi
[[ -d "$APP_IN" ]] || die "app not found: $APP_IN"
[[ -f "$APP_IN/Contents/Info.plist" ]] || die "not an app bundle: $APP_IN"

WORK="$(mktemp -d "${TMPDIR:-/tmp}/browseokay-package.XXXXXX")"
DMG_MOUNT=""
cleanup() {
  if [[ -n "$DMG_MOUNT" && -d "$DMG_MOUNT" ]]; then
    hdiutil detach -force "$DMG_MOUNT" >/dev/null 2>&1 || true
  fi
  if [[ "$KEEP_STAGING" == "1" ]]; then
    printf '[package] staging kept: %s\n' "$WORK"
  else
    rm -rf "$WORK"
  fi
}
trap cleanup EXIT

APP="$WORK/$PRODUCT_NAME.app"
log "input app:  $APP_IN"
log "staging:    $APP"

# --- copy out of the build tree ---------------------------------------------
ditto --rsrc --extattr "$APP_IN" "$APP"

plist_get() {
  /usr/libexec/PlistBuddy -c "Print :$1" "$APP/Contents/Info.plist" 2>/dev/null |
    tr -d '\r'
}

APP_EXEC="$(plist_get CFBundleExecutable)"
[[ -n "$APP_EXEC" ]] || APP_EXEC="$(basename "$APP_IN" .app)"
PRODUCT_SHORT="$(plist_get CFBundleName)"
[[ -n "$PRODUCT_SHORT" ]] || PRODUCT_SHORT="$PRODUCT_NAME"
VERSION="$(plist_get CFBundleShortVersionString)"
[[ -n "$VERSION" ]] || VERSION="0.0.0"
SAFE_VERSION="$(printf '%s' "$VERSION" | tr -c '0-9A-Za-z._-' '-')"

# --- optional: self-contained component-build fallback ----------------------
if [[ "$SELF_CONTAINED" == "1" ]]; then
  warn "ARCHIVAL ONLY: --self-contained has a KNOWN RENDER DEFECT (external"
  warn "HTTP(S) navigation never commits). Do not deliver this build; ship the"
  warn "non-component out/Dist app instead (verify-bundle render smoke will FAIL)."
  "$SCRIPT_DIR/make-self-contained.sh" \
    --app "$APP" \
    --dylib-dir "$(dirname "$APP_IN")" \
    --chromium-src "$CHROMIUM_SRC"
fi

# --- refresh / inject the bundled agent runtime -----------------------------
RUNTIME_HELPER="$APP/Contents/Helpers/browseokay-agent"
RUNTIME_RESOURCES="$APP/Contents/Resources/browseokay-agent"

if [[ "$USE_BUILD_RUNTIME" == "1" ]]; then
  if [[ ! -x "$RUNTIME_HELPER/node" ]]; then
    die "--use-build-runtime was passed but the build has no bundled node ($RUNTIME_HELPER/node)"
  fi
  log "agent runtime: using the one bundled by the build"
else
  log "agent runtime: staging fresh payload with stage-agent-runtime.sh"
  "$SCRIPT_DIR/stage-agent-runtime.sh" --stage "$STAGE_DIR" >/dev/null ||
    die "failed to stage the agent runtime"
  if [[ ! -x "$STAGE_DIR/Contents/Helpers/browseokay-agent/node" ]]; then
    die "staged runtime is incomplete: $STAGE_DIR"
  fi
  if [[ "$REQUIRE_BUILD_RUNTIME" == "1" && ! -x "$RUNTIME_HELPER/node" ]]; then
    die "build did not bundle the agent runtime and --require-build-runtime was passed"
  fi
  rm -rf "$RUNTIME_HELPER" "$RUNTIME_RESOURCES"
  mkdir -p "$APP/Contents/Helpers" "$APP/Contents/Resources"
  ditto "$STAGE_DIR/Contents/Helpers/browseokay-agent" "$RUNTIME_HELPER"
  ditto "$STAGE_DIR/Contents/Resources/browseokay-agent" "$RUNTIME_RESOURCES"
  log "agent runtime: refreshed from $STAGE_DIR"
fi

# Fail before signing if the payload is incomplete.
if [[ ! -x "$RUNTIME_HELPER/node" ]]; then
  die "agent runtime incomplete after refresh: $RUNTIME_HELPER/node is missing"
fi
if [[ ! -f "$RUNTIME_RESOURCES/index.js" || ! -f "$RUNTIME_RESOURCES/browseokay" ]]; then
  die "agent runtime incomplete after refresh: $RUNTIME_RESOURCES/{index.js,browseokay} missing"
fi

# --- refresh / inject Sparkle.framework (macOS auto-update) -----------------
SPARKLE_STAGE="${BROWSEOKAY_SPARKLE_STAGE:-$WORKSPACE/.stage/sparkle}"
SPARKLE_DEST="$APP/Contents/Frameworks/Sparkle.framework"
if [[ "$USE_BUILD_RUNTIME" == "1" && -f "$SPARKLE_DEST/Versions/B/Sparkle" ]]; then
  log "Sparkle.framework: using the one bundled by the build"
else
  log "Sparkle.framework: staging with stage-sparkle.sh"
  "$SCRIPT_DIR/stage-sparkle.sh" --stage "$SPARKLE_STAGE" >/dev/null ||
    die "failed to stage Sparkle.framework"
  [[ -f "$SPARKLE_STAGE/Sparkle.framework/Versions/B/Sparkle" ]] ||
    die "staged Sparkle.framework is incomplete: $SPARKLE_STAGE"
  rm -rf "$SPARKLE_DEST"
  mkdir -p "$APP/Contents/Frameworks"
  ditto --rsrc "$SPARKLE_STAGE/Sparkle.framework" "$SPARKLE_DEST"
  log "Sparkle.framework: embedded into Contents/Frameworks/Sparkle.framework"
fi
[[ -f "$SPARKLE_DEST/Versions/B/Sparkle" && -x "$SPARKLE_DEST/Versions/B/Autoupdate" ]] ||
  die "Sparkle.framework incomplete in app bundle: $SPARKLE_DEST"

# Bump bundle mtime so macOS LaunchServices / Dock invalidate cached icons on upgrade.
touch "$APP" "$APP/Contents/Info.plist"

# --- signing -----------------------------------------------------------------
find_identity() {
  if [[ "$ADHOC" == "1" ]]; then
    printf '%s\n' "-"
    return 0
  fi
  if [[ -n "$IDENTITY" ]]; then
    printf '%s\n' "$IDENTITY"
    return 0
  fi
  local found
  found="$(security find-identity -v -p codesigning 2>/dev/null |
    sed -n 's/.*"\(Apple Development:.*\)"/\1/p' | head -n 1)"
  if [[ -z "$found" ]]; then
    found="$(security find-identity -v -p codesigning 2>/dev/null |
      sed -n 's/.*"\(Developer ID Application:.*\)"/\1/p' | head -n 1)"
  fi
  if [[ -z "$found" ]]; then
    return 1
  fi
  printf '%s\n' "$found"
}

entitlements_for_macho() {
  local path="$1"
  case "$path" in
    */browseokay-agent/node) printf '%s\n' "$ENT_DIR/browseokay-agent-node.plist" ;;
    *"Helper (Renderer)"*|*"Helper (Aperitif Renderer)"*)
      printf '%s\n' "$ENT_DIR/helper-renderer.plist" ;;
    *"Helper (GPU)"*|*"Helper (Aperitif GPU)"*)
      printf '%s\n' "$ENT_DIR/helper-gpu.plist" ;;
    *) printf '\n' ;;
  esac
}

entitlements_for_bundle() {
  local bundle="$1"
  case "$bundle" in
    *"Helper (Renderer).app"|*"Helper (Aperitif Renderer).app")
      printf '%s\n' "$ENT_DIR/helper-renderer.plist" ;;
    *"Helper (GPU).app"|*"Helper (Aperitif GPU).app")
      printf '%s\n' "$ENT_DIR/helper-gpu.plist" ;;
    *) printf '\n' ;;
  esac
}

# Developer ID 公证要求安全时间戳。Apple Development / ad-hoc 保持原来的
# --timestamp=none，避免内部包的签名行为变掉。
TS_ARGS=(--timestamp=none)
# 登录钥匙串里有证书，但搜索列表里常堆着已经删掉的 runner 钥匙串。
# 不指定时 codesign 会报 errSecInternalComponent。
KC_ARGS=()

codesign_one() {
  local path="$1" ent="$2"
  if [[ -n "$ent" && -f "$ent" ]]; then
    codesign --force ${KC_ARGS[@]+"${KC_ARGS[@]}"} --sign "$SIGN_ID" --options runtime ${TS_ARGS[@]+"${TS_ARGS[@]}"} \
      --entitlements "$ent" "$path"
  else
    codesign --force ${KC_ARGS[@]+"${KC_ARGS[@]}"} --sign "$SIGN_ID" --options runtime ${TS_ARGS[@]+"${TS_ARGS[@]}"} "$path"
  fi
}

sign_app() {
  local macho ent bundle bent

  # Signing order matters for nested code: deepest first, and a bundle's
  # nested helpers must be signed before the bundle's own main binary is
  # validated. In particular codesign validates the helper .apps when it signs
  # "Browseokay Framework" itself, so the helper bundles go first.

  # 0. Nested .xpc bundles (e.g. Sparkle.framework/Versions/B/XPCServices/*.xpc),
  #    deepest first, before signing their parent frameworks or apps.
  while IFS= read -r bundle; do
    codesign_one "$bundle" ""
  done < <(
    find "$APP/Contents" -depth -name '*.xpc' -type d -print |
      awk -F/ '{print NF"\t"$0}' | sort -rn -k1,1 | cut -f2-
  )

  # 1. Nested .app bundles (renderer/GPU/alert helpers, Sparkle Updater.app),
  #    deepest first. This signs each helper's own executable with the matching
  #    entitlements.
  while IFS= read -r bundle; do
    [[ "$bundle" == "$APP" ]] && continue
    bent="$(entitlements_for_bundle "$bundle")"
    codesign_one "$bundle" "$bent"
  done < <(
    find "$APP/Contents" -depth -name '*.app' -type d -print |
      awk -F/ '{print NF"\t"$0}' | sort -rn -k1,1 | cut -f2-
  )

  # 2. Every remaining nested Mach-O, deepest first. Nested-code locations
  #    only: Contents/{MacOS,Frameworks,Helpers,Library}. The app executable and
  #    the helper-app / XPC executables are covered by their bundle signatures.
  while IFS= read -r macho; do
    [[ "$macho" == "$APP/Contents/MacOS/"* ]] && continue
    case "$macho" in
      *.app/Contents/MacOS/*) continue ;;  # signed in step 1
      *.xpc/Contents/MacOS/*) continue ;;  # signed in step 0
    esac
    ent="$(entitlements_for_macho "$macho")"
    codesign_one "$macho" "$ent"
  done < <(
    _macho_roots=()
    for _root in "$APP/Contents/MacOS" "$APP/Contents/Frameworks" \
      "$APP/Contents/Helpers" "$APP/Contents/Library" \
      "$APP/Contents/Resources/browseokay-agent"; do
      [[ -d "$_root" ]] && _macho_roots+=("$_root")
    done
    find ${_macho_roots[@]+"${_macho_roots[@]}"} -type f -print |
      while IFS= read -r f; do
        if file -b "$f" 2>/dev/null | grep -q 'Mach-O'; then
          printf '%s\t%s\n' "$(printf '%s\n' "$f" | awk -F/ '{print NF}')" "$f"
        fi
      done | sort -rn -k1,1 | cut -f2-
  )

  # 3. Frameworks, deepest first (their helper apps and libraries are signed).
  while IFS= read -r bundle; do
    bent="$(entitlements_for_bundle "$bundle")"
    codesign_one "$bundle" "$bent"
  done < <(
    find "$APP/Contents" -depth -name '*.framework' -type d -print |
      awk -F/ '{print NF"\t"$0}' | sort -rn -k1,1 | cut -f2-
  )

  # 4. The outer bundle. This seals everything above.
  codesign --force ${KC_ARGS[@]+"${KC_ARGS[@]}"} --sign "$SIGN_ID" --options runtime ${TS_ARGS[@]+"${TS_ARGS[@]}"} \
    --entitlements "$ENT_DIR/browseokay-app.plist" "$APP"
}

if [[ "$DO_SIGN" == "1" ]]; then
  SIGN_ID="$(find_identity)" || die "no code signing identity found; pass --identity or --adhoc"
  log "signing identity: $SIGN_ID"
  [[ "$SIGN_ID" == "-" ]] &&
    warn "ad-hoc signing: Gatekeeper will never accept this build on another Mac"
  NEED_TS=0
  if [[ "${BROWSEOKAY_SIGN_TIMESTAMP:-}" == "1" || "$SIGN_ID" == "Developer ID "* ]]; then
    NEED_TS=1
  elif [[ "$SIGN_ID" =~ ^[0-9A-Fa-f]{40}$ ]]; then
    _identities="$(security find-identity -v -p codesigning 2>/dev/null || true)"
    if grep -qiE "${SIGN_ID}[[:space:]]+\"Developer ID " <<< "$_identities"; then
      NEED_TS=1
    fi
  fi
  if [[ "$NEED_TS" == "1" ]]; then
    TS_ARGS=(--timestamp)
    log "secure timestamp: on (required for notarization)"
  else
    TS_ARGS=(--timestamp=none)
  fi
  if [[ "$SIGN_ID" != "-" && -f "${BROWSEOKAY_SIGN_KEYCHAIN:-$HOME/Library/Keychains/login.keychain-db}" ]]; then
    KC_ARGS=(--keychain "${BROWSEOKAY_SIGN_KEYCHAIN:-$HOME/Library/Keychains/login.keychain-db}")
    log "keychain: ${KC_ARGS[1]}"
  fi
  # Best effort: the builder's files can be read-only inside the framework
  # (e.g. gpu_shader_cache.bin), so a blanket xattr -cr may fail. Quarantine
  # attributes are what matter for Gatekeeper and they are not present on a
  # locally built .app.
  xattr -cr "$APP" >/dev/null 2>&1 || warn "could not strip all extended attributes (continuing)"
  sign_app
  log "codesign --verify --deep --strict"
  codesign --verify --deep --strict --verbose=2 "$APP"
  log "signature OK"
else
  warn "signing skipped (--no-sign); the app will not run under Gatekeeper"
fi

# --- diagnostics -------------------------------------------------------------
RUNTIME_SIZE="n/a"
if [[ -d "$RUNTIME_HELPER" ]]; then
  RUNTIME_SIZE="$(du -sh "$RUNTIME_HELPER" | awk '{print $1}')"
fi
APP_SIZE="$(du -sh "$APP" | awk '{print $1}')"

log "--- app -------------------------------------------------------------"
log "path:            $APP"
log "bundle id:       $(plist_get CFBundleIdentifier)"
log "version:         $VERSION"
log "executable:      $APP_EXEC"
log "app size:        $APP_SIZE"
log "agent runtime:   $RUNTIME_SIZE"

if [[ "$DO_SIGN" == "1" ]]; then
  log "--- codesign -dv --verbose=4 $PRODUCT_NAME.app ----------------------"
  codesign -dv --verbose=4 "$APP" 2>&1 | sed 's/^/  /' || true
  if [[ -x "$RUNTIME_HELPER/node" ]]; then
    log "--- codesign -dv --verbose=4 .../browseokay-agent/node ----------"
    codesign -dv --verbose=4 "$RUNTIME_HELPER/node" 2>&1 | sed 's/^/  /' || true
    log "--- node entitlements -------------------------------------------"
    codesign -d --entitlements :- "$RUNTIME_HELPER/node" 2>/dev/null |
      sed 's/^/  /' || true
  fi
  log "--- gatekeeper (expected to reject: no Developer ID / not notarized) --"
  spctl -a -vvv -t exec "$APP" 2>&1 | sed 's/^/  /' || true
fi

# --- DMG + ZIP ---------------------------------------------------------------
if [[ "$DO_DMG" != "1" ]]; then
  log "DMG/ZIP skipped (--no-dmg)"
  exit 0
fi

mkdir -p "$OUT_DIR"
DMG_PATH="$OUT_DIR/$PRODUCT_NAME-$SAFE_VERSION$FILENAME_SUFFIX.dmg"
ZIP_PATH="$OUT_DIR/$PRODUCT_NAME-$SAFE_VERSION$FILENAME_SUFFIX-mac.zip"
log "artifacts:       $(basename "$DMG_PATH") / $(basename "$ZIP_PATH")"

VOLNAME="$PRODUCT_SHORT v$VERSION"
if (( ${#VOLNAME} > 27 )); then
  VOLNAME="$PRODUCT_SHORT"
fi

RW_DMG="$WORK/rw.dmg"
DMG_BG="$APP_REPO/assets/dmg-background.tiff"
DSSTORE_WRITER="$SCRIPT_DIR/write-dmg-dsstore.py"
[[ -f "$DMG_BG" ]] || die "missing DMG background: $DMG_BG"
[[ -f "$DSSTORE_WRITER" ]] || die "missing DS_Store writer: $DSSTORE_WRITER"

APP_MB="$(du -sm "$APP" | awk '{print $1}')"
DMG_SIZE_MB=$(( APP_MB * 3 / 2 + 64 ))

log "creating styled DMG ($VOLNAME, ${DMG_SIZE_MB}m RW staging): $DMG_PATH"
rm -f "$DMG_PATH" "$ZIP_PATH" "$RW_DMG"
hdiutil create -quiet -ov -fs HFS+ -size "${DMG_SIZE_MB}m" -volname "$VOLNAME" "$RW_DMG"

mkdir -p "$WORK/mnt"
hdiutil attach "$RW_DMG" -mountpoint "$WORK/mnt" -nobrowse -noverify -noautoopen >/dev/null
DMG_MOUNT="$WORK/mnt"

ditto --rsrc --extattr "$APP" "$DMG_MOUNT/$PRODUCT_NAME.app"
ln -s /Applications "$DMG_MOUNT/Applications"

mkdir -p "$DMG_MOUNT/.background"
cp "$DMG_BG" "$DMG_MOUNT/.background/dmg-background.tiff"

SETFILE_BIN="$(command -v SetFile 2>/dev/null || xcrun --find SetFile 2>/dev/null || true)"
if [[ -f "$APP/Contents/Resources/app.icns" ]]; then
  cp "$APP/Contents/Resources/app.icns" "$DMG_MOUNT/.VolumeIcon.icns"
  if [[ -n "$SETFILE_BIN" ]]; then
    "$SETFILE_BIN" -a C "$DMG_MOUNT"
    "$SETFILE_BIN" -a V "$DMG_MOUNT/.VolumeIcon.icns"
  fi
fi
if [[ -n "$SETFILE_BIN" ]]; then
  "$SETFILE_BIN" -a V "$DMG_MOUNT/.background"
fi

python3 "$DSSTORE_WRITER" \
  --mount "$DMG_MOUNT" \
  --volname "$VOLNAME" \
  --background ".background/dmg-background.tiff" \
  --width 660 \
  --height 400 \
  --icon-size 150 \
  --item "$PRODUCT_NAME.app:175:180" \
  --item "Applications:485:180"

bless --folder "$DMG_MOUNT" >/dev/null 2>&1 || true
sync

DETACH_OK=0
for attempt in 1 2 3 4 5; do
  if hdiutil detach -quiet "$DMG_MOUNT" >/dev/null 2>&1; then
    DETACH_OK=1
    DMG_MOUNT=""
    break
  fi
  sleep 1
done
if [[ "$DETACH_OK" != "1" ]]; then
  hdiutil detach -force "$DMG_MOUNT" >/dev/null
  DMG_MOUNT=""
fi

hdiutil convert -quiet "$RW_DMG" -ov -format ULFO -o "$DMG_PATH"
hdiutil verify "$DMG_PATH" >/dev/null
log "creating ZIP: $ZIP_PATH"
ditto -c -k --sequesterRsrc --keepParent "$APP" "$ZIP_PATH"

log "--- artifacts -------------------------------------------------------"
log "DMG:  $DMG_PATH ($(du -sh "$DMG_PATH" | awk '{print $1}'))"
log "ZIP:  $ZIP_PATH ($(du -sh "$ZIP_PATH" | awk '{print $1}'))"
log "sha256:"
shasum -a 256 "$DMG_PATH" "$ZIP_PATH" | sed 's/^/  /'
log "done."
