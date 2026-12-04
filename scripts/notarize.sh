#!/bin/bash
# Copyright 2026 okayok.ai
#
# notarize.sh — Developer ID sign + notarize + staple the portable DMG.
#
# Input : a portable DMG (Browseokay/ folder with Browseokay.app + 518 dylibs),
#         typically release/Browseokay-<ver>-portable.dmg (ad-hoc) or a
#         previously signed DMG.
# Output: release/Browseokay-<ver>-portable<suffix>.dmg (default "-signed"),
#         signed with Developer ID + hardened runtime + secure timestamps, then
#         submitted to notarytool, stapled and Gatekeeper-validated. A signed
#         ZIP is produced as well (ZIP cannot be stapled; notarization is
#         recorded server-side only).
#
# Notary credentials (App Store Connect API key):
#   BROWSEOKAY_NOTARY_KEY      p8 path  (default /Users/fuguoqiang/snapokay-cert/AuthKey_3626RB3MM9.p8)
#   BROWSEOKAY_NOTARY_KEY_ID   key id   (default 3626RB3MM9)
#   BROWSEOKAY_NOTARY_ISSUER   issuer UUID — REQUIRED unless --skip-notarize.
#                              App Store Connect -> Users and Access -> Integrations.
#                              If unset, scripts/notarize.local.env is sourced
#                              when that gitignored file exists. An exported
#                              value wins over the file.
#   BROWSEOKAY_KEYCHAIN_PASSWORD  optional; only used for `security unlock-keychain`
#                              (never logged/reported).
#
# Usage:
#   scripts/notarize.sh --dmg <portable.dmg> [--out-dir DIR] [--suffix -signed]
#   scripts/notarize.sh --dmg <portable.dmg> --skip-notarize   # sign only
#   scripts/notarize.sh --dmg <signed.dmg> --skip-sign         # notarize existing signed DMG
#
# Steps:
#   1. unless --skip-sign: sign-portable.sh (deep-sign, verify, rebuild DMG/ZIP)
#   2. require issuer/key; notarytool submit --wait (JSON output)
#   3. on failure print the submission id + the command to fetch its log
#   4. stapler staple + stapler validate
#   5. mount the DMG, spctl checks (DMG + app), print final sha256/sizes
#
# Exit status: 0 on success; non-zero on signing/notarization/staple failure.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
APP_REPO="$(cd "$SCRIPT_DIR/.." && pwd)"
WORKSPACE="$(cd "$APP_REPO/.." && pwd)"

# Issuer has no default. Load the gitignored local file only when unset.
if [[ -z "${BROWSEOKAY_NOTARY_ISSUER:-}" && -f "$SCRIPT_DIR/notarize.local.env" ]]; then
  set -a
  # shellcheck disable=SC1091
  source "$SCRIPT_DIR/notarize.local.env"
  set +a
fi

INPUT_DMG=""
OUT_DIR="${BROWSEOKAY_RELEASE_DIR:-$WORKSPACE/release}"
SUFFIX="-signed"
SKIP_SIGN=0
SKIP_NOTARIZE=0
KEEP_STAGING=0

NOTARY_KEY="${BROWSEOKAY_NOTARY_KEY:-/Users/fuguoqiang/snapokay-cert/AuthKey_3626RB3MM9.p8}"
NOTARY_KEY_ID="${BROWSEOKAY_NOTARY_KEY_ID:-3626RB3MM9}"
NOTARY_ISSUER="${BROWSEOKAY_NOTARY_ISSUER:-}"
NOTARY_TIMEOUT="${BROWSEOKAY_NOTARY_TIMEOUT:-30m}"

log() { printf '[notarize] %s\n' "$*"; }
warn() { printf '[notarize] WARNING: %s\n' "$*" >&2; }
die() { printf '[notarize] ERROR: %s\n' "$*" >&2; exit 1; }

usage() {
  cat >&2 <<'U'
Usage: scripts/notarize.sh --dmg <portable.dmg> [options]

  --dmg PATH           portable DMG to sign and/or notarize
  --out-dir DIR        output dir for signed artifacts (default .../okayok/release)
  --suffix STR         output suffix (default "-signed")
  --skip-sign          do not sign; notarize the given DMG as-is
  --skip-notarize      only sign (delegate to sign-portable.sh)
  --keep-staging       keep staging dir (passed to sign-portable.sh)
  -h, --help

Environment (notary):
  BROWSEOKAY_NOTARY_ISSUER   issuer UUID (REQUIRED for notarization)
                             unset → scripts/notarize.local.env if present
  BROWSEOKAY_NOTARY_KEY      .p8 API key path
  BROWSEOKAY_NOTARY_KEY_ID   API key id
  BROWSEOKAY_NOTARY_TIMEOUT  notarytool wait timeout (default 30m)
  BROWSEOKAY_KEYCHAIN_PASSWORD  optional keychain unlock (not logged)
U
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --dmg) INPUT_DMG="$2"; shift 2 ;;
    --out-dir) OUT_DIR="$2"; shift 2 ;;
    --suffix) SUFFIX="$2"; shift 2 ;;
    --skip-sign) SKIP_SIGN=1; shift ;;
    --skip-notarize) SKIP_NOTARIZE=1; shift ;;
    --keep-staging) KEEP_STAGING=1; shift ;;
    -h|--help) usage; exit 0 ;;
    *) die "unknown argument: $1 (see --help)" ;;
  esac
done
[[ -n "$INPUT_DMG" ]] || die "--dmg is required"
[[ -f "$INPUT_DMG" ]] || die "DMG not found: $INPUT_DMG"
INPUT_DMG="$(cd "$(dirname "$INPUT_DMG")" && pwd)/$(basename "$INPUT_DMG")"

# --- sign only --------------------------------------------------------------
if [[ "$SKIP_NOTARIZE" == "1" ]]; then
  log "--skip-notarize: delegating to sign-portable.sh"
  args=(--dmg "$INPUT_DMG" --out-dir "$OUT_DIR" --suffix "$SUFFIX")
  [[ "$KEEP_STAGING" == "1" ]] && args+=(--keep-staging)
  exec "$SCRIPT_DIR/sign-portable.sh" "${args[@]}"
fi

# --- sign (unless already signed) ------------------------------------------
SIGNED_DMG=""
if [[ "$SKIP_SIGN" == "1" ]]; then
  SIGNED_DMG="$INPUT_DMG"
  log "--skip-sign: notarizing existing DMG: $SIGNED_DMG"
else
  if [[ -n "${BROWSEOKAY_KEYCHAIN_PASSWORD:-}" ]]; then
    security unlock-keychain -p "$BROWSEOKAY_KEYCHAIN_PASSWORD" login.keychain-db >/dev/null 2>&1 ||
      die "security unlock-keychain failed"
  fi
  sign_args=(--dmg "$INPUT_DMG" --out-dir "$OUT_DIR" --suffix "$SUFFIX")
  [[ "$KEEP_STAGING" == "1" ]] && sign_args+=(--keep-staging)
  log "== signing =="
  SIGN_LOG="$(mktemp "${TMPDIR:-/tmp}/browseokay-sign-log.XXXXXX")"
  trap 'rm -f "$SIGN_LOG"' EXIT
  "$SCRIPT_DIR/sign-portable.sh" "${sign_args[@]}" 2>&1 | tee "$SIGN_LOG"
  SIGN_RC="${PIPESTATUS[0]}"
  [[ "$SIGN_RC" == "0" ]] || die "sign-portable.sh failed (rc=$SIGN_RC); see output above"
  SIGNED_DMG="$(sed -n 's/^SIGNED_DMG=//p' "$SIGN_LOG" | tail -n 1)"
  [[ -n "$SIGNED_DMG" && -f "$SIGNED_DMG" ]] || die "sign-portable.sh did not report SIGNED_DMG"
  rm -f "$SIGN_LOG"
fi

# --- notarization preconditions --------------------------------------------
[[ -f "$NOTARY_KEY" ]] || die "notary API key not found: $NOTARY_KEY (set BROWSEOKAY_NOTARY_KEY)"
if [[ -z "$NOTARY_ISSUER" ]]; then
  cat >&2 <<EOF
[notarize] ERROR: BROWSEOKAY_NOTARY_ISSUER is not set.
[notarize]   Issuer ID is in App Store Connect -> Users and Access -> Integrations
[notarize]   (the UUID next to the API key). Then re-run, e.g.:
[notarize]     BROWSEOKAY_NOTARY_ISSUER=xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx \\
[notarize]       scripts/notarize.sh --dmg "$INPUT_DMG"
[notarize]   The signed DMG below is valid but NOT notarized:
[notarize]     $SIGNED_DMG
EOF
  exit 3
fi
log "notary key: $NOTARY_KEY (id $NOTARY_KEY_ID)"
log "issuer:     $NOTARY_ISSUER"

# --- submit -----------------------------------------------------------------
SUBMIT_JSON="$(mktemp "${TMPDIR:-/tmp}/browseokay-notary-submit.XXXXXX")"
trap 'rm -f "$SUBMIT_JSON"' EXIT
log "== notarytool submit --wait =="
set +e
xcrun notarytool submit "$SIGNED_DMG" \
  --key "$NOTARY_KEY" --key-id "$NOTARY_KEY_ID" --issuer "$NOTARY_ISSUER" \
  --wait --timeout "$NOTARY_TIMEOUT" --output-format json >"$SUBMIT_JSON" 2>&1
SUBMIT_RC=$?
set -e
SUBMISSION_ID="$(python3 - "$SUBMIT_JSON" <<'PY' 2>/dev/null || true
import json, sys
try:
    with open(sys.argv[1]) as f:
        data = json.load(f)
    print(data.get("id", ""))
except Exception:
    pass
PY
)"
SUBMIT_STATUS="$(python3 - "$SUBMIT_JSON" <<'PY' 2>/dev/null || true
import json, sys
try:
    with open(sys.argv[1]) as f:
        data = json.load(f)
    print(data.get("status", ""))
except Exception:
    pass
PY
)"
if [[ "$SUBMIT_RC" != "0" || "$SUBMIT_STATUS" != "Accepted" ]]; then
  printf '[notarize] notarytool submit FAILED (rc=%s status=%s)\n' "$SUBMIT_RC" "${SUBMIT_STATUS:-unknown}" >&2
  sed -n '1,40p' "$SUBMIT_JSON" | sed 's/^/         /' >&2
  if [[ -n "$SUBMISSION_ID" ]]; then
    printf '[notarize] submission id: %s\n' "$SUBMISSION_ID" >&2
    printf '[notarize] fetch log with:\n' >&2
    printf '  xcrun notarytool log %s --key "%s" --key-id %s --issuer "%s"\n' \
      "$SUBMISSION_ID" "$NOTARY_KEY" "$NOTARY_KEY_ID" "$NOTARY_ISSUER" >&2
    log "== notarytool log (last 60 lines) =="
    xcrun notarytool log "$SUBMISSION_ID" \
      --key "$NOTARY_KEY" --key-id "$NOTARY_KEY_ID" --issuer "$NOTARY_ISSUER" 2>&1 |
      tail -n 60 | sed 's/^/         /' >&2 || true
  else
    printf '[notarize] no submission id parsed from notarytool output\n' >&2
  fi
  exit 1
fi
log "notarytool: Accepted (id ${SUBMISSION_ID:-?})"
rm -f "$SUBMIT_JSON"

# --- staple + validate ------------------------------------------------------
log "== stapler staple =="
xcrun stapler staple "$SIGNED_DMG"
log "== stapler validate =="
xcrun stapler validate "$SIGNED_DMG"

# --- Gatekeeper checks ------------------------------------------------------
log "== Gatekeeper =="
log "spctl (DMG):"
spctl -a -vv -t open --context context:primary-signature "$SIGNED_DMG" 2>&1 | sed 's/^/  /' || true
MOUNT="$(mktemp -d "${TMPDIR:-/tmp}/browseokay-notary-mnt.XXXXXX")"
cleanup_mount() {
  [[ -n "${MOUNT:-}" ]] && hdiutil detach "$MOUNT" >/dev/null 2>&1 || true
  [[ -n "${MOUNT:-}" ]] && rmdir "$MOUNT" >/dev/null 2>&1 || true
}
trap cleanup_mount EXIT
hdiutil attach -nobrowse -readonly -mountpoint "$MOUNT" "$SIGNED_DMG" >/dev/null
APP_IN_DMG="$MOUNT/Browseokay/Browseokay.app"
if [[ -d "$APP_IN_DMG" ]]; then
  log "spctl (app inside notarized DMG):"
  spctl -a -vvv -t exec "$APP_IN_DMG" 2>&1 | sed 's/^/  /' || true
  log "codesign --verify --deep --strict (app):"
  codesign --verify --deep --strict --verbose=2 "$APP_IN_DMG" 2>&1 | tail -n 2 | sed 's/^/  /' || true
else
  warn "could not find Browseokay/Browseokay.app inside $SIGNED_DMG"
fi
hdiutil detach "$MOUNT" >/dev/null 2>&1 || true
rmdir "$MOUNT" >/dev/null 2>&1 || true
MOUNT=""
trap - EXIT

# --- final artifacts --------------------------------------------------------
log "== final artifacts (post-staple) =="
SIGNED_ZIP="${SIGNED_DMG%.dmg}-mac.zip"
ls -lh "$SIGNED_DMG" "$SIGNED_ZIP" 2>/dev/null || true
shasum -a 256 "$SIGNED_DMG" "$SIGNED_ZIP" 2>/dev/null || shasum -a 256 "$SIGNED_DMG"
log "done: signed + notarized + stapled: $SIGNED_DMG"
