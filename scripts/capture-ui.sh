#!/usr/bin/env bash
# Browseokay acceptance: capture windows of Browseokay or ego lite for UI
# comparison. Screenshots only: nothing is injected, launched or inspected
# inside either app; ego lite remains a black box.
#
# Window ids come from CoreGraphics (CGWindowListCopyWindowInfo); the app is
# brought to the front with AppleScript System Events (only when already
# running; this script never launches an app). Each window is saved with
# `screencapture -l <id> -o -x`, with a `screencapture -R` fallback.
#
# Output: /tmp/browseokay-ui/<target>-<label>-<n>-<slug>.png plus a manifest.
#
# Examples:
#   scripts/capture-ui.sh --target browseokay
#   scripts/capture-ui.sh --target ego-lite --no-activate
#   scripts/capture-ui.sh --target both --label after-fix
#   scripts/capture-ui.sh --target browseokay --list
#   scripts/capture-ui.sh --target browseokay --window-title "空间"
#
# Requirements: Screen Recording permission for the terminal (screencapture +
# window titles), Accessibility permission for System Events activation.
# Use --no-activate if activation is not wanted (e.g. during a UI comparison).

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# shellcheck source=verify-lib.sh
source "$SCRIPT_DIR/verify-lib.sh"

TARGET="browseokay"
OUT="${BROWSEOKAY_UI_OUT:-/tmp/browseokay-ui}"
LABEL="$(vl_stamp)"
WINDOW_TITLE=""
WINDOW_ID=""
INDEX=""
NO_ACTIVATE=0
LIST_ONLY=0
WAIT_AFTER_ACTIVATE="0.8"
MIN_W="${BROWSEOKAY_UI_MIN_W:-400}"
MIN_H="${BROWSEOKAY_UI_MIN_H:-300}"

usage() {
  cat <<'USAGE'
Usage: capture-ui.sh [options]

  --target TARGET      browseokay | ego-lite | both   (default: browseokay)
  --out DIR            output dir (default: $BROWSEOKAY_UI_OUT or /tmp/browseokay-ui)
  --label NAME         filename label (default: timestamp)
  --window-title TEXT  only windows whose title contains TEXT (case-insensitive)
  --window-id ID       capture exactly this window id
  --index N            capture only the Nth matching window (0-based)
  --min-size WxH       minimum window size to include (default: 400x300)
  --all-windows        include every layer-0 window (same as --min-size 0x0)
  --no-activate        do not bring the app to the front before capturing
  --list               list matching windows without capturing
  -h, --help           this help

Screenshots are written to OUT as TARGET-LABEL-N-SLUG.png; a JSON manifest
(OUT/LABEL-manifest.json) records window ids, titles, sizes and paths.
USAGE
}

vl_need_arg() {
  [[ $# -ge 2 && -n "${2:-}" ]] || vl_die "option $1 requires a value"
}

while (($#)); do
  case "$1" in
    --target)
      vl_need_arg "$@"
      TARGET="$2"
      shift 2
      ;;
    --out)
      vl_need_arg "$@"
      OUT="$2"
      shift 2
      ;;
    --label)
      vl_need_arg "$@"
      LABEL="$2"
      shift 2
      ;;
    --window-title)
      vl_need_arg "$@"
      WINDOW_TITLE="$2"
      shift 2
      ;;
    --window-id)
      vl_need_arg "$@"
      WINDOW_ID="$2"
      shift 2
      ;;
    --index)
      vl_need_arg "$@"
      INDEX="$2"
      shift 2
      ;;
    --min-size)
      vl_need_arg "$@"
      MIN_W="${2%%x*}"
      MIN_H="${2##*x}"
      [[ "$MIN_W" =~ ^[0-9]+$ && "$MIN_H" =~ ^[0-9]+$ ]] || vl_die "--min-size expects WxH, got: $2"
      shift 2
      ;;
    --all-windows)
      MIN_W=0
      MIN_H=0
      shift
      ;;
    --no-activate)
      NO_ACTIVATE=1
      shift
      ;;
    --list)
      LIST_ONLY=1
      shift
      ;;
    -h | --help)
      usage
      exit 0
      ;;
    *)
      vl_die "unknown option: $1 (see --help)"
      ;;
  esac
done

case "$TARGET" in
  browseokay | ego-lite | both) ;;
  *) vl_die "unknown --target: $TARGET (browseokay|ego-lite|both)" ;;
esac

command -v screencapture >/dev/null 2>&1 || vl_die "screencapture not found"
command -v swift >/dev/null 2>&1 || vl_die "swift not found (needed for window ids)"
vl_find_node >/dev/null
NODE="$VL_NODE"

mkdir -p "$OUT"

target_owner() {
  case "$1" in
    browseokay) printf '%s\n' "Browseokay" ;;
    ego-lite) printf '%s\n' "ego lite" ;;
  esac
}

target_labels() {
  case "$1" in
    browseokay) printf '%s\n' "browseokay" ;;
    ego-lite) printf '%s\n' "ego-lite" ;;
  esac
}

# Enumerate layer-0 windows for one owner. Prints TSV:
#   id  owner  onscreen  x  y  width  height  base64(title)
list_windows() {
  local owner="$1"
  VL_OWNER="$owner" swift -e '
import CoreGraphics
import Foundation

let ownerFilter = ProcessInfo.processInfo.environment["VL_OWNER"] ?? ""
let options: CGWindowListOption = [.optionAll, .excludeDesktopElements]
guard let raw = CGWindowListCopyWindowInfo(options, kCGNullWindowID) as? [[String: Any]] else {
  exit(2)
}
for window in raw {
  guard let owner = window[kCGWindowOwnerName as String] as? String, owner == ownerFilter else { continue }
  let layer = (window[kCGWindowLayer as String] as? NSNumber)?.intValue ?? -1
  if layer != 0 { continue }
  let number = (window[kCGWindowNumber as String] as? NSNumber)?.intValue ?? 0
  let onscreen = ((window[kCGWindowIsOnscreen as String] as? NSNumber)?.boolValue ?? false) ? 1 : 0
  let bounds = window[kCGWindowBounds as String] as? [String: Any] ?? [:]
  let x = (bounds["X"] as? NSNumber)?.doubleValue ?? 0
  let y = (bounds["Y"] as? NSNumber)?.doubleValue ?? 0
  let width = (bounds["Width"] as? NSNumber)?.doubleValue ?? 0
  let height = (bounds["Height"] as? NSNumber)?.doubleValue ?? 0
  let title = window[kCGWindowName as String] as? String ?? ""
  let encoded = Data(title.utf8).base64EncodedString()
  print("\(number)\t\(owner)\t\(onscreen)\t\(Int(x))\t\(Int(y))\t\(Int(width))\t\(Int(height))\t\(encoded)")
}
' 2>/dev/null || true
}

slugify() {
  printf '%s' "$1" | tr '[:upper:]' '[:lower:]' | tr -cs 'a-z0-9._-' '-' | sed -e 's/^-*//' -e 's/-*$//' | cut -c1-48
}

# Try to activate an already-running app. Never launches one: if System Events
# cannot see the process, the caller captures without activation.
activate_app() {
  local label="$1"
  case "$label" in
    browseokay) set -- "Browseokay" ;;
    ego-lite) set -- "ego lite" ;;
  esac
  local procname="$1"
  local out
  if out="$(osascript -e "
tell application \"System Events\"
  if not (exists process \"$procname\") then
    return \"not-running\"
  end if
  tell process \"$procname\" to set frontmost to true
  return \"activated\"
end tell
" 2>&1)"; then
    if [[ "$out" == "activated" ]]; then
      sleep "$WAIT_AFTER_ACTIVATE"
      return 0
    fi
    vl_log "$label: not running (and this script does not launch apps)"
    return 1
  fi
  vl_log "WARNING: could not activate $label via System Events: $(printf '%s' "$out" | head -1)"
  return 1
}

capture_one() {
  local id="$1" x="$2" y="$3" w="$4" h="$5" onscreen="$6" dest="$7"
  rm -f "$dest"
  if screencapture -l "$id" -o -x "$dest" 2>"$OUT/.capture.err" && [[ -s "$dest" ]]; then
    return 0
  fi
  if ((onscreen != 1)); then
    # -R would grab whatever is currently on that part of the screen instead of
    # the hidden window; never fake a capture for an off-screen window.
    vl_log "WARNING: screencapture -l $id failed for an off-screen window (not using -R)"
    return 1
  fi
  vl_log "WARNING: screencapture -l $id failed ($(head -1 "$OUT/.capture.err" 2>/dev/null)); trying -R"
  if ((w > 0 && h > 0)) && screencapture -x -R "${x},${y},${w},${h}" "$dest" 2>>"$OUT/.capture.err" && [[ -s "$dest" ]]; then
    return 0
  fi
  return 1
}

png_size() {
  local file="$1"
  sips -g pixelWidth -g pixelHeight "$file" 2>/dev/null \
    | awk '/pixelWidth/ {w = $2} /pixelHeight/ {h = $2} END {if (w && h) print w "x" h; else print "?"}'
}

MANIFEST_ROWS="$OUT/.manifest-$LABEL.tsv"
: >"$MANIFEST_ROWS"
CAPTURED=0
FAILED=0

capture_target() {
  local target="$1" label owner listing line
  label="$(target_labels "$target")"
  owner="$(target_owner "$target")"
  listing="$(list_windows "$owner")"
  if [[ -z "$listing" ]]; then
    vl_log "$label: no layer-0 windows found for owner '$owner'"
    vl_log "$label: is the app running? (this script never launches it)"
    vl_log "$label: if it is running, grant Screen Recording permission to this terminal"
    FAILED=$((FAILED + 1))
    return 1
  fi
  if ((NO_ACTIVATE == 0)) && ((LIST_ONLY == 0)); then
    activate_app "$label" || true
    sleep 0.2
    listing="$(list_windows "$owner")"
  fi

  local n=0 id win_owner onscreen x y w h b64 title matched=0
  vl_log "$label: ${MIN_W}x${MIN_H} minimum window size (use --all-windows to disable)"
  local needle_lc=""
  if [[ -n "$WINDOW_TITLE" ]]; then
    needle_lc="$(printf '%s' "$WINDOW_TITLE" | tr '[:upper:]' '[:lower:]')"
  fi
  while IFS=$'\t' read -r id win_owner onscreen x y w h b64; do
    [[ -n "$id" ]] || continue
    title="$(printf '%s' "$b64" | base64 -D 2>/dev/null || true)"
    if ((w < MIN_W || h < MIN_H)); then
      continue
    fi
    if [[ -n "$WINDOW_ID" && "$id" != "$WINDOW_ID" ]]; then
      continue
    fi
    if [[ -n "$needle_lc" ]]; then
      local title_lc
      title_lc="$(printf '%s' "$title" | tr '[:upper:]' '[:lower:]')"
      case "$title_lc" in
        *"$needle_lc"*) ;;
        *) continue ;;
      esac
    fi
    if [[ -n "$INDEX" && "$n" != "$INDEX" && -z "$WINDOW_ID" ]]; then
      n=$((n + 1))
      continue
    fi
    matched=$((matched + 1))
    if ((LIST_ONLY)); then
      printf '%-10s id=%-8s onscreen=%s %sx%s at %s,%s  %s\n' "$label" "$id" "$onscreen" "$w" "$h" "$x" "$y" "$title"
      n=$((n + 1))
      continue
    fi
    local slug dest status dims
    slug="$(slugify "${title:-window}")"
    [[ -n "$slug" ]] || slug="window"
    dest="$OUT/$label-$LABEL-$n-$slug.png"
    if capture_one "$id" "$x" "$y" "$w" "$h" "$onscreen" "$dest"; then
      status="ok"
      dims="$(png_size "$dest")"
      CAPTURED=$((CAPTURED + 1))
      vl_log "$label: captured window $id -> $dest ($dims, onscreen=$onscreen)"
      printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' \
        "$id" "$label" "$title" "$dest" "$dims" "$w" "$h" "$status" "$onscreen" >>"$MANIFEST_ROWS"
    else
      status="failed"
      dims="?"
      FAILED=$((FAILED + 1))
      vl_log "$label: FAILED to capture window $id '$title' (onscreen=$onscreen)"
      printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' \
        "$id" "$label" "$title" "" "$dims" "$w" "$h" "$status" "$onscreen" >>"$MANIFEST_ROWS"
    fi
    n=$((n + 1))
  done <<EOF
$listing
EOF

  if ((matched == 0)); then
    vl_log "$label: windows exist but none matched the filter"
    return 1
  fi
  return 0
}

if ((!LIST_ONLY)); then
  vl_log "output: $OUT"
fi

if [[ "$TARGET" == "both" ]]; then
  capture_target browseokay || true
  capture_target ego-lite || true
else
  capture_target "$TARGET" || true
fi

if ((LIST_ONLY)); then
  rm -f "$MANIFEST_ROWS" 2>/dev/null || true
  exit 0
fi

# Manifest: windowId, target, title, path, dims, windowWidth, windowHeight, status
"$NODE" -e '
const fs = require("node:fs");
const [rowsPath, outPath, target, label] = process.argv.slice(1);
const rows = [];
if (fs.existsSync(rowsPath)) {
  for (const line of fs.readFileSync(rowsPath, "utf8").split("\n")) {
    if (!line.trim()) continue;
    const [windowId, targetName, title, filePath, dims, windowWidth, windowHeight, status, onscreen] =
      line.split("\t");
    rows.push({
      windowId: Number(windowId),
      target: targetName,
      title: title || "",
      path: filePath || "",
      dims,
      windowWidth: Number(windowWidth),
      windowHeight: Number(windowHeight),
      status,
      onscreen: onscreen === "1",
    });
  }
}
const manifest = {
  capturedAt: new Date().toISOString(),
  target,
  label,
  screenshots: rows,
};
fs.writeFileSync(outPath, JSON.stringify(manifest, null, 2) + "\n");
' "$MANIFEST_ROWS" "$OUT/$LABEL-manifest.json" "$TARGET" "$LABEL"

rm -f "$OUT/.capture.err" 2>/dev/null || true

printf '\n== UI capture ==\n'
printf '  target:   %s\n' "$TARGET"
printf '  captured: %s\n' "$CAPTURED"
printf '  failed:   %s\n' "$FAILED"
printf '  out:      %s\n' "$OUT"
printf '  manifest: %s\n' "$OUT/$LABEL-manifest.json"
if ((CAPTURED > 0)); then
  printf '  files:\n'
  ls -1 "$OUT/$LABEL"-* 2>/dev/null | grep -E '\.png$' | sed 's/^/    /' || true
fi
if ((FAILED > 0)); then
  exit 1
fi
exit 0
