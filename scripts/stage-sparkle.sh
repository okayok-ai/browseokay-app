#!/bin/bash
# Copyright 2026 okayok.ai
#
# stage-sparkle.sh — download, SHA-256 verify, and stage the official
# Sparkle 2.x framework outside git so Chromium's chrome/BUILD.gn and
# scripts/package-app.sh can bundle Sparkle.framework into
# Browseokay.app/Contents/Frameworks/Sparkle.framework.
#
# Usage:
#   scripts/stage-sparkle.sh [--stage DIR] [--force]

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
APP_REPO="$(cd "$SCRIPT_DIR/.." && pwd)"
WORKSPACE="$(cd "$APP_REPO/.." && pwd)"

SPARKLE_VERSION="2.10.1"
SPARKLE_SHA256="1a856d2a9edb8e628de88121d7be04cf0e2167f8641650b78fca00b14244cf27"
SPARKLE_URL="https://github.com/sparkle-project/Sparkle/releases/download/${SPARKLE_VERSION}/Sparkle-${SPARKLE_VERSION}.tar.xz"

STAGE_DIR="${BROWSEOKAY_SPARKLE_STAGE:-$WORKSPACE/.stage/sparkle}"
FORCE=0

log() { printf '[stage-sparkle] %s\n' "$*"; }
die() { printf '[stage-sparkle] ERROR: %s\n' "$*" >&2; exit 1; }

while [[ $# -gt 0 ]]; do
  case "$1" in
    --stage) STAGE_DIR="$2"; shift 2 ;;
    --force) FORCE=1; shift ;;
    -h|--help)
      cat >&2 <<'EOF'
Usage: scripts/stage-sparkle.sh [--stage DIR] [--force]
Stages official Sparkle.framework into <stage>/Sparkle.framework
(default: /Volumes/Data1/workspace/okayok/.stage/sparkle).
EOF
      exit 0
      ;;
    *) die "unknown argument: $1" ;;
  esac
done

MANIFEST="$STAGE_DIR/manifest.json"
FRAMEWORK="$STAGE_DIR/Sparkle.framework"

if [[ "$FORCE" != "1" && -d "$FRAMEWORK" && -f "$MANIFEST" ]] &&
   grep -q "\"version\": \"${SPARKLE_VERSION}\"" "$MANIFEST" &&
   [[ -f "$FRAMEWORK/Versions/B/Sparkle" && -x "$FRAMEWORK/Versions/B/Autoupdate" ]]; then
  log "already staged: $FRAMEWORK (Sparkle $SPARKLE_VERSION)"
  exit 0
fi

CACHE_DIR="${TMPDIR:-/tmp}/browseokay-sparkle-cache"
mkdir -p "$CACHE_DIR"
TARBALL="$CACHE_DIR/Sparkle-${SPARKLE_VERSION}.tar.xz"

verify_sha256() {
  local actual
  actual="$(shasum -a 256 "$1" | awk '{print $1}')"
  [[ "$actual" == "$SPARKLE_SHA256" ]]
}

if [[ ! -f "$TARBALL" ]] || ! verify_sha256 "$TARBALL"; then
  log "downloading Sparkle ${SPARKLE_VERSION} from GitHub Releases"
  rm -f "$TARBALL.part"
  curl -fsSL --retry 3 -o "$TARBALL.part" "$SPARKLE_URL" ||
    die "failed to download $SPARKLE_URL"
  verify_sha256 "$TARBALL.part" ||
    die "SHA-256 mismatch for $TARBALL.part (expected $SPARKLE_SHA256)"
  mv "$TARBALL.part" "$TARBALL"
fi

WORK="$(mktemp -d "${TMPDIR:-/tmp}/browseokay-sparkle-stage.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT

tar -xJf "$TARBALL" -C "$WORK" Sparkle.framework ||
  die "failed to extract Sparkle.framework from $TARBALL"
[[ -f "$WORK/Sparkle.framework/Versions/B/Sparkle" ]] ||
  die "extracted Sparkle.framework is incomplete"
[[ -x "$WORK/Sparkle.framework/Versions/B/Autoupdate" ]] ||
  die "extracted Sparkle.framework is missing Autoupdate"
[[ -d "$WORK/Sparkle.framework/Versions/B/Updater.app" ]] ||
  die "extracted Sparkle.framework is missing Updater.app"

xattr -cr "$WORK/Sparkle.framework" 2>/dev/null || true

mkdir -p "$STAGE_DIR"
rm -rf "$FRAMEWORK"
ditto --rsrc "$WORK/Sparkle.framework" "$FRAMEWORK"

cat >"$MANIFEST" <<EOF
{
  "name": "Sparkle",
  "version": "${SPARKLE_VERSION}",
  "sha256": "${SPARKLE_SHA256}",
  "url": "${SPARKLE_URL}"
}
EOF

log "staged: $FRAMEWORK (Sparkle ${SPARKLE_VERSION}, $(du -sh "$FRAMEWORK" | awk '{print $1}'))"
