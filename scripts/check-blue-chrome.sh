#!/usr/bin/env bash
# Blue-chrome pixel check (UI acceptance gate).
#
# Compares the top chrome band of an agent-controlled screenshot against the
# ego lite reference: expects a visibly blue gradient (B > R/G) and/or a small
# per-channel delta to the ego reference in the same band.
#
# Examples:
#   scripts/check-blue-chrome.sh --shot /tmp/browseokay-ui/ui-final/ui-ui-final-agent-chrome.png
#   scripts/check-blue-chrome.sh /tmp/.../shot.png --json
#   scripts/check-blue-chrome.sh --shot shot.png --ref /path/to/ego-ref.webp
#
# Default reference:
#   /Volumes/Data1/workspace/review-browseokay/ego-refs/18b8f07621491f7d9ce638806456adcfd00b3657a779233a54da6ca59706e084
#
# Exit code: 0 PASS, 1 FAIL, 2 usage/load error.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

DEFAULT_REF="/Volumes/Data1/workspace/review-browseokay/ego-refs/18b8f07621491f7d9ce638806456adcfd00b3657a779233a54da6ca59706e084"
SHOT=""
REF=""
PASSTHROUGH=()

usage() {
  cat <<'USAGE'
Usage: check-blue-chrome.sh --shot FILE [options]

  --shot FILE         agent-chrome screenshot to check (required; PNG/WebP)
  --ref FILE          ego reference image (default: review-browseokay/ego-refs/...)
  --json              print the full metrics as JSON
  --min-blue-frac N   minimum bluish pixel fraction (default: 0.45)
  --min-blue-bias N   minimum B-R mean bias (default: 12)
  --max-ref-delta N   max per-channel mean delta vs the ego ref (default: 45)
  --band y0,y1,x0,x1  top-band sample fractions (default: 0.015,0.10,0.06,0.94)
  -h, --help          this help

Exit: 0 = PASS, 1 = FAIL, 2 = usage/load error.
USAGE
}

while (($#)); do
  case "$1" in
    --shot)
      [[ $# -ge 2 && -n "${2:-}" ]] || { echo "option --shot requires a value" >&2; exit 2; }
      SHOT="$2"
      shift 2
      ;;
    --ref)
      [[ $# -ge 2 && -n "${2:-}" ]] || { echo "option --ref requires a value" >&2; exit 2; }
      REF="$2"
      shift 2
      ;;
    --json | --min-blue-frac | --min-blue-bias | --max-ref-delta | --band)
      PASSTHROUGH+=("$1")
      case "$1" in
        --json)
          shift
          ;;
        *)
          [[ $# -ge 2 && -n "${2:-}" ]] || { echo "option $1 requires a value" >&2; exit 2; }
          PASSTHROUGH+=("$2")
          shift 2
          ;;
      esac
      ;;
    -h | --help)
      usage
      exit 0
      ;;
    -*)
      echo "unknown option: $1 (see --help)" >&2
      exit 2
      ;;
    *)
      [[ -z "$SHOT" ]] || { echo "unexpected extra argument: $1" >&2; exit 2; }
      SHOT="$1"
      shift
      ;;
  esac
done

[[ -n "$SHOT" ]] || { usage >&2; exit 2; }
[[ -f "$SHOT" ]] || { echo "screenshot not found: $SHOT" >&2; exit 2; }
command -v swift >/dev/null 2>&1 || { echo "swift not found (required to decode pixels)" >&2; exit 2; }

if [[ -z "$REF" ]]; then
  if [[ -f "$DEFAULT_REF" ]]; then
    REF="$DEFAULT_REF"
  fi
fi
if [[ -n "$REF" && ! -f "$REF" ]]; then
  echo "reference not found: $REF (continuing without reference)" >&2
  REF=""
fi

ARGS=(--shot "$SHOT")
[[ -n "$REF" ]] && ARGS+=(--ref "$REF")
ARGS+=("${PASSTHROUGH[@]+"${PASSTHROUGH[@]}"}")

exec swift "$SCRIPT_DIR/blue-chrome-check.swift" "${ARGS[@]}"
