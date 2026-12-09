#!/bin/bash
# Copyright 2026 okayok.ai
#
# stage-sherpa-onnx.sh — download, SHA-256 verify, and stage the official
# sherpa-onnx 2.x macOS arm64 shared libraries outside git so Chromium's
# third_party/sherpa_onnx/BUILD.gn can bundle them into
# Browseokay Framework.framework/Libraries/.
#
# Usage:
#   scripts/stage-sherpa-onnx.sh [--stage DIR] [--force]

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
APP_REPO="$(cd "$SCRIPT_DIR/.." && pwd)"
WORKSPACE="$(cd "$APP_REPO/.." && pwd)"

SHERPA_VERSION="2.0.3"
SHERPA_ARCHIVE="sherpa-onnx-v${SHERPA_VERSION}-osx-arm64-shared-no-tts-lib"
SHERPA_SHA256="fb8854a17d2abd0704217da577a555a6b4b949f509f54f6e5386ded7c74b8818"
SHERPA_URL="https://github.com/k2-fsa/sherpa-onnx/releases/download/v${SHERPA_VERSION}/${SHERPA_ARCHIVE}.tar.bz2"

STAGE_DIR="${BROWSEOKAY_SHERPA_STAGE:-$WORKSPACE/.stage/sherpa-onnx}"
FORCE=0

log() { printf '[stage-sherpa-onnx] %s\n' "$*"; }
die() { printf '[stage-sherpa-onnx] ERROR: %s\n' "$*" >&2; exit 1; }

while [[ $# -gt 0 ]]; do
  case "$1" in
    --stage) STAGE_DIR="$2"; shift 2 ;;
    --force) FORCE=1; shift ;;
    -h|--help)
      cat >&2 <<'EOF'
Usage: scripts/stage-sherpa-onnx.sh [--stage DIR] [--force]
Stages official sherpa-onnx macOS arm64 shared libraries into <stage>/lib/mac_arm64/
(default: /Volumes/Data1/workspace/okayok/.stage/sherpa-onnx).
EOF
      exit 0
      ;;
    *) die "unknown argument: $1" ;;
  esac
done

MANIFEST="$STAGE_DIR/manifest.json"
LIB_DIR="$STAGE_DIR/lib/mac_arm64"
LIB_SHERPA="$LIB_DIR/libsherpa-onnx-c-api.dylib"
LIB_ORT="$LIB_DIR/libonnxruntime.dylib"

if [[ "$FORCE" != "1" && -f "$MANIFEST" && -f "$LIB_SHERPA" && -f "$LIB_ORT" ]] &&
   grep -q "\"version\": \"${SHERPA_VERSION}\"" "$MANIFEST" &&
   grep -q "\"sha256\": \"${SHERPA_SHA256}\"" "$MANIFEST"; then
  log "already staged: $LIB_DIR (sherpa-onnx $SHERPA_VERSION)"
  exit 0
fi

CACHE_DIR="${TMPDIR:-/tmp}/browseokay-sherpa-cache"
mkdir -p "$CACHE_DIR"
TARBALL="$CACHE_DIR/${SHERPA_ARCHIVE}.tar.bz2"

verify_sha256() {
  local actual
  actual="$(shasum -a 256 "$1" | awk '{print $1}')"
  [[ "$actual" == "$SHERPA_SHA256" ]]
}

if [[ ! -f "$TARBALL" ]] || ! verify_sha256 "$TARBALL"; then
  log "downloading sherpa-onnx ${SHERPA_VERSION} from GitHub Releases"
  rm -f "$TARBALL.part"
  curl -fsSL --retry 3 -o "$TARBALL.part" "$SHERPA_URL" ||
    die "failed to download $SHERPA_URL"
  verify_sha256 "$TARBALL.part" ||
    die "SHA-256 mismatch for $TARBALL.part (expected $SHERPA_SHA256)"
  mv "$TARBALL.part" "$TARBALL"
fi

WORK="$(mktemp -d "${TMPDIR:-/tmp}/browseokay-sherpa-stage.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT

tar -xjf "$TARBALL" -C "$WORK" \
  "${SHERPA_ARCHIVE}/lib/libsherpa-onnx-c-api.dylib" \
  "${SHERPA_ARCHIVE}/lib/libonnxruntime.dylib" ||
  die "failed to extract dylibs from $TARBALL"

EXTRACTED_SHERPA="$WORK/${SHERPA_ARCHIVE}/lib/libsherpa-onnx-c-api.dylib"
EXTRACTED_ORT="$WORK/${SHERPA_ARCHIVE}/lib/libonnxruntime.dylib"
[[ -f "$EXTRACTED_SHERPA" && -f "$EXTRACTED_ORT" ]] ||
  die "extracted sherpa-onnx libraries are incomplete"

chmod 755 "$EXTRACTED_SHERPA" "$EXTRACTED_ORT"

# Rewrite install names so the two dylibs resolve cleanly inside the
# framework's Libraries/ directory without depending on @rpath, then ad-hoc
# re-sign because install_name_tool invalidates any prior signature on arm64.
install_name_tool -id "@loader_path/libonnxruntime.dylib" "$EXTRACTED_ORT"
install_name_tool -id "@loader_path/libsherpa-onnx-c-api.dylib" "$EXTRACTED_SHERPA"
install_name_tool -change "@rpath/libonnxruntime.dylib" "@loader_path/libonnxruntime.dylib" "$EXTRACTED_SHERPA"

xattr -cr "$EXTRACTED_SHERPA" "$EXTRACTED_ORT" 2>/dev/null || true
codesign --force --sign - "$EXTRACTED_ORT" >/dev/null
codesign --force --sign - "$EXTRACTED_SHERPA" >/dev/null

for lib in "$EXTRACTED_SHERPA" "$EXTRACTED_ORT"; do
  if otool -L "$lib" | grep -qE '@rpath|/Users/|/opt/'; then
    otool -L "$lib" >&2
    die "unexpected non-loader_path / host dependency in $lib"
  fi
done

mkdir -p "$LIB_DIR"
cp -f "$EXTRACTED_ORT" "$LIB_ORT"
cp -f "$EXTRACTED_SHERPA" "$LIB_SHERPA"

cat >"$MANIFEST" <<EOF
{
  "name": "sherpa-onnx",
  "version": "${SHERPA_VERSION}",
  "archive": "${SHERPA_ARCHIVE}.tar.bz2",
  "sha256": "${SHERPA_SHA256}",
  "url": "${SHERPA_URL}"
}
EOF

log "staged: $LIB_DIR (sherpa-onnx ${SHERPA_VERSION}, $(du -sh "$LIB_DIR" | awk '{print $1}'))"
