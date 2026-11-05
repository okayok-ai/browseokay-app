#!/bin/bash
# Copyright 2026 okayok.ai
#
# package-dist.sh — one-shot delivery packaging for the NON-component build.
#
# Why: the component-build `--self-contained` fallback has a KNOWN RENDER
# DEFECT (external HTTP(S) navigation never commits) and must not be shipped.
# The only supported distribution path is the out/Dist build
# (is_component_build=false, see chromium/src/out/args.dist.gn), which is
# self-contained by construction and needs no dylib copying/rpath rewriting.
#
# Steps:
#   1. refuse to run if out/Dist is missing / not non-component;
#   2. ditto a snapshot of out/Dist/Browseokay.app to /tmp (so later rebuilds
#      cannot change what gets shipped);
#   3. verify-bundle.sh against the snapshot (render smoke is a hard gate);
#   4. package-app.sh --app <snapshot> --out-dir release/  (NO --self-contained);
#   5. mount the produced DMG, run verify-bundle.sh + codesign + spctl on the
#      mounted app, then detach; print artifact paths/sha256.
#
# Usage:
#   scripts/package-dist.sh [--out-dir DIR] [--snapshot DIR] [--keep-snapshot]
#                           [--skip-render] [--dry-run]
#
# Requires: out/Dist already built (do not build here; the lead owns ninja).
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
APP_REPO="$(cd "$SCRIPT_DIR/.." && pwd)"
WORKSPACE="$(cd "$APP_REPO/.." && pwd)"
CHROMIUM_SRC="${CHROMIUM_SRC:-$WORKSPACE/chromium/src}"
DIST_APP="$CHROMIUM_SRC/out/Dist/Browseokay.app"
OUT_DIR="${BROWSEOKAY_RELEASE_DIR:-$WORKSPACE/release}"
SNAPSHOT="${BROWSEOKAY_DIST_SNAPSHOT:-/tmp/browseokay-dist-snapshot}"
KEEP_SNAPSHOT=0
SKIP_RENDER=0
DRY_RUN=0

log() { printf '[package-dist] %s\n' "$*"; }
die() { printf '[package-dist] ERROR: %s\n' "$*" >&2; exit 1; }

usage() {
  cat >&2 <<'U'
Usage: scripts/package-dist.sh [--out-dir DIR] [--snapshot DIR] [--keep-snapshot]
                               [--skip-render] [--dry-run]
  --out-dir DIR      DMG/ZIP output dir (default .../okayok/release)
  --snapshot DIR     snapshot dir (default /tmp/browseokay-dist-snapshot)
  --keep-snapshot    keep the snapshot after packaging
  --skip-render      pass --skip-render to verify-bundle (headless only)
  --dry-run          print commands/checks, do not package
U
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --out-dir) OUT_DIR="$2"; shift 2 ;;
    --snapshot) SNAPSHOT="$2"; shift 2 ;;
    --keep-snapshot) KEEP_SNAPSHOT=1; shift ;;
    --skip-render) SKIP_RENDER=1; shift ;;
    --dry-run) DRY_RUN=1; shift ;;
    -h|--help) usage; exit 0 ;;
    *) die "unknown argument: $1 (see --help)" ;;
  esac
done

[[ -d "$DIST_APP" ]] || die "missing $DIST_APP — build out/Dist first (lead runs gn gen/ninja)"

if [[ "$DRY_RUN" == "1" && ! -f "$DIST_APP/Contents/Info.plist" ]]; then
  log "dry-run: $DIST_APP is not complete yet (build in progress); printing planned commands"
  SNAPSHOT="${SNAPSHOT:-/tmp/browseokay-dist-snapshot}"
  OUT_DIR="${OUT_DIR:-$WORKSPACE/release}"
  cat <<D
rm -rf "$SNAPSHOT" && mkdir -p "$SNAPSHOT"
ditto "$DIST_APP" "$SNAPSHOT/Browseokay.app"
"$SCRIPT_DIR/verify-bundle.sh" --app "$SNAPSHOT/Browseokay.app" ${RENDER_FLAGS[*]:-}
"$SCRIPT_DIR/package-app.sh" --app "$SNAPSHOT/Browseokay.app" --out-dir "$OUT_DIR"
hdiutil attach -nobrowse -readonly "<out>/Browseokay-<version>.dmg"
"$SCRIPT_DIR/verify-bundle.sh" --app "<mount>/Browseokay.app" ${RENDER_FLAGS[*]:-}
codesign --verify --deep --strict "<mount>/Browseokay.app"
spctl -a -vvv -t exec "<mount>/Browseokay.app"
hdiutil detach "<mount>"
D
  exit 0
fi

[[ -f "$DIST_APP/Contents/Info.plist" ]] || die "not an app bundle: $DIST_APP"
# Guard: must not quietly package a component build.
if [[ -d "$DIST_APP/Contents/Frameworks" ]] && find "$DIST_APP/Contents/Frameworks" -maxdepth 1 -name '*.dylib' -print -quit | grep -q .; then
  die "$DIST_APP looks like a component build (top-level dylibs in Frameworks); out/Dist must be non-component"
fi

VERSION="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$DIST_APP/Contents/Info.plist" 2>/dev/null || echo unknown)"
RENDER_FLAGS=()
[[ "$SKIP_RENDER" == "1" ]] && RENDER_FLAGS+=(--skip-render)

log "input:    $DIST_APP (version $VERSION)"
log "snapshot: $SNAPSHOT"
log "output:   $OUT_DIR"

if [[ "$DRY_RUN" == "1" ]]; then
  cat <<D

# commands that would run:
rm -rf "$SNAPSHOT" && mkdir -p "$SNAPSHOT"
ditto "$DIST_APP" "$SNAPSHOT/Browseokay.app"
"$SCRIPT_DIR/verify-bundle.sh" --app "$SNAPSHOT/Browseokay.app" ${RENDER_FLAGS[*]:-}
"$SCRIPT_DIR/package-app.sh" --app "$SNAPSHOT/Browseokay.app" --out-dir "$OUT_DIR"
hdiutil attach -nobrowse -readonly "$OUT_DIR/Browseokay-$VERSION.dmg"
"$SCRIPT_DIR/verify-bundle.sh" --app "<mount>/Browseokay.app" ${RENDER_FLAGS[*]:-}
codesign --verify --deep --strict "<mount>/Browseokay.app"
spctl -a -vvv -t exec "<mount>/Browseokay.app"
hdiutil detach "<mount>"
D
  exit 0
fi

rm -rf "$SNAPSHOT"
mkdir -p "$SNAPSHOT"
ditto "$DIST_APP" "$SNAPSHOT/Browseokay.app"
log "snapshot ready"

log "== verify snapshot (render smoke is a hard gate) =="
"$SCRIPT_DIR/verify-bundle.sh" --app "$SNAPSHOT/Browseokay.app" ${RENDER_FLAGS[@]+"${RENDER_FLAGS[@]}"}

log "== package (no --self-contained: out/Dist is self-contained by construction) =="
"$SCRIPT_DIR/package-app.sh" --app "$SNAPSHOT/Browseokay.app" --out-dir "$OUT_DIR"

DMG="$OUT_DIR/Browseokay-$VERSION.dmg"
[[ -f "$DMG" ]] || die "package-app did not produce $DMG"

log "== mount + verify the packaged DMG =="
MP="$(hdiutil attach -nobrowse -readonly "$DMG" | awk -F'\t' '/\/Volumes\//{print $NF}' | tail -1)"
cleanup() {
  [[ -n "${MP:-}" ]] && hdiutil detach "$MP" >/dev/null 2>&1 || true
  [[ "$KEEP_SNAPSHOT" == "1" ]] || rm -rf "$SNAPSHOT"
}
trap cleanup EXIT
codesign --verify --deep --strict --verbose=2 "$MP/Browseokay.app"
spctl -a -vvv -t exec "$MP/Browseokay.app" 2>&1 | sed 's/^/  /' || true
"$SCRIPT_DIR/verify-bundle.sh" --app "$MP/Browseokay.app" ${RENDER_FLAGS[@]+"${RENDER_FLAGS[@]}"}

log "== artifacts =="
ls -lh "$OUT_DIR/Browseokay-$VERSION.dmg" "$OUT_DIR/Browseokay-$VERSION-mac.zip"
shasum -a 256 "$OUT_DIR/Browseokay-$VERSION.dmg" "$OUT_DIR/Browseokay-$VERSION-mac.zip"
log "done."
