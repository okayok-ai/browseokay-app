#!/bin/bash
# Copyright 2026 okayok.ai
#
# notarize-dist.sh — notarize the Developer ID-signed Dist DMG and the
# zip that contains only Browseokay.app.
#
# This is not notarize.sh. That script re-signs a portable DMG through
# sign-portable.sh and must not be used on these two artifacts.
#
# Credentials are the same environment variables as notarize.sh:
#   BROWSEOKAY_NOTARY_KEY      path to the .p8 key
#   BROWSEOKAY_NOTARY_KEY_ID   App Store Connect key id
#   BROWSEOKAY_NOTARY_ISSUER   issuer UUID
# When the issuer is unset, scripts/notarize.local.env is sourced if that
# gitignored file exists. Nothing from those variables is written to stdout
# or stderr.
#
# Stapling is a separate step (xcrun stapler staple on the DMG). A zip
# cannot be stapled.
#
# Usage:
#   scripts/notarize-dist.sh --dmg <file.dmg> --zip <file.zip>

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

if [[ -z "${BROWSEOKAY_NOTARY_ISSUER:-}" && -f "$SCRIPT_DIR/notarize.local.env" ]]; then
  set -a
  # shellcheck disable=SC1091
  source "$SCRIPT_DIR/notarize.local.env"
  set +a
fi

DMG=""
ZIP=""
NOTARY_KEY="${BROWSEOKAY_NOTARY_KEY:-/Users/fuguoqiang/snapokay-cert/AuthKey_3626RB3MM9.p8}"
NOTARY_KEY_ID="${BROWSEOKAY_NOTARY_KEY_ID:-3626RB3MM9}"
NOTARY_ISSUER="${BROWSEOKAY_NOTARY_ISSUER:-}"
NOTARY_TIMEOUT="${BROWSEOKAY_NOTARY_TIMEOUT:-30m}"

log() { printf '[notarize-dist] %s\n' "$*"; }
die() { printf '[notarize-dist] ERROR: %s\n' "$*" >&2; exit 1; }

usage() {
  cat >&2 <<'U'
Usage: scripts/notarize-dist.sh --dmg <file.dmg> --zip <file.zip>

Submits both files to notarytool and waits. Does not staple.
Staple the DMG afterwards with: xcrun stapler staple <file.dmg>

Environment (same as notarize.sh; values are never printed):
  BROWSEOKAY_NOTARY_ISSUER   issuer UUID (required)
  BROWSEOKAY_NOTARY_KEY      .p8 path
  BROWSEOKAY_NOTARY_KEY_ID   API key id
  BROWSEOKAY_NOTARY_TIMEOUT  notarytool --wait timeout (default 30m)
U
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --dmg) DMG="$2"; shift 2 ;;
    --zip) ZIP="$2"; shift 2 ;;
    -h|--help) usage; exit 0 ;;
    *) die "unknown argument: $1 (see --help)" ;;
  esac
done

[[ -n "$DMG" && -f "$DMG" ]] || die "--dmg must be an existing file"
[[ -n "$ZIP" && -f "$ZIP" ]] || die "--zip must be an existing file"
[[ -f "$NOTARY_KEY" ]] || die "notary API key file is missing (set BROWSEOKAY_NOTARY_KEY)"
[[ -n "$NOTARY_ISSUER" ]] || die "BROWSEOKAY_NOTARY_ISSUER is not set"
[[ -n "$NOTARY_KEY_ID" ]] || die "BROWSEOKAY_NOTARY_KEY_ID is not set"

# Submit one file. Prints nothing about the key, key id, or issuer.
submit_one() {
  local file="$1" label="$2"
  local submit_json rc status submission_id
  submit_json="$(mktemp "${TMPDIR:-/tmp}/browseokay-notary.XXXXXX")"
  log "notarytool submit $label"
  set +e
  xcrun notarytool submit "$file" \
    --key "$NOTARY_KEY" --key-id "$NOTARY_KEY_ID" --issuer "$NOTARY_ISSUER" \
    --wait --timeout "$NOTARY_TIMEOUT" --output-format json >"$submit_json" 2>&1
  rc=$?
  set -e
  status="$(python3 - "$submit_json" <<'PY' 2>/dev/null || true
import json, sys
try:
    with open(sys.argv[1]) as f:
        data = json.load(f)
    print(data.get("status", ""))
except Exception:
    pass
PY
)"
  submission_id="$(python3 - "$submit_json" <<'PY' 2>/dev/null || true
import json, sys
try:
    with open(sys.argv[1]) as f:
        data = json.load(f)
    print(data.get("id", ""))
except Exception:
    pass
PY
)"
  if [[ "$rc" != "0" || "$status" != "Accepted" ]]; then
    printf '[notarize-dist] ERROR: notarytool rejected %s (rc=%s status=%s)\n' \
      "$label" "$rc" "${status:-unknown}" >&2
    if [[ -n "$submission_id" ]]; then
      printf '[notarize-dist] submission id: %s\n' "$submission_id" >&2
      xcrun notarytool log "$submission_id" \
        --key "$NOTARY_KEY" --key-id "$NOTARY_KEY_ID" --issuer "$NOTARY_ISSUER" 2>&1 |
        tail -n 60 >&2 || true
    else
      # notarytool's JSON has status text, not the API key.
      sed -n '1,20p' "$submit_json" >&2 || true
    fi
    rm -f "$submit_json"
    exit 1
  fi
  log "$label accepted"
  rm -f "$submit_json"
}

submit_one "$DMG" "dmg"
submit_one "$ZIP" "zip"
log "both submissions accepted; staple the DMG next"
