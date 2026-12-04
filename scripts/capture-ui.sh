#!/usr/bin/env bash
# Browseokay acceptance: capture windows of Browseokay or ego lite for UI
# comparison. Screenshots only: nothing is injected or inspected inside either
# app; ego lite remains a black box.
#
# Two modes:
#   * window mode (default): capture windows of an already-running app.
#   * --ui-suite APP: launch an isolated Browseokay instance, build the UI
#     acceptance scenes with the bundled helper (agent-controlled task space),
#     capture the three comparison shots (task pill / Space overview / agent
#     chrome), then clean up. This is the only mode that launches the app.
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
#   scripts/capture-ui.sh --ui-suite "$APP" --label ui-final      # 3-shot suite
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
WINDOW_PID=""
UI_SUITE_APP=""
UI_SUITE_CLI=""
UI_SUITE_LABEL=""
UI_BOOT_TIMEOUT=500
UI_SKIP_OVERVIEW=0
UI_KEEP_UDD=0
UI_CHROME_W=1252
UI_CHROME_H=836
UI_BOOKMARK_BAR=1
UI_CHROME_POS_X=20
UI_CHROME_POS_Y=60
UI_CUR_PID=""
UI_CUR_UDD=""
UI_CUR_SOCK=""
UI_CLEANUP_DONE=0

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
  --pid PID            only capture windows owned by this process id (stable
                       when other Browseokay instances are running)
  --list               list matching windows without capturing
  --ui-suite APP       UI acceptance suite: launch APP (bundle/binary) with an
                       isolated UDD/socket, build scenes with the bundled
                       helper, capture pill/overview/agent-chrome screenshots,
                       then clean up. Implies --target browseokay.
  --cli PATH           helper CLI for --ui-suite (default: bundled helper)
  --boot-timeout SEC   app boot/socket wait for --ui-suite (default: 500)
  --skip-overview      --ui-suite: skip the Space overview scene
  --keep-udd           --ui-suite: keep the isolated profile for debugging
  --chrome-size WxH    --ui-suite: agent window size in css (default: 1252x836,
                       matching the ego reference 2504x1673 @2x)
  --no-bookmark-bar    --ui-suite: do not toggle the bookmarks bar (default on)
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
    --pid)
      vl_need_arg "$@"
      WINDOW_PID="$2"
      shift 2
      ;;
    --ui-suite)
      vl_need_arg "$@"
      UI_SUITE_APP="$2"
      shift 2
      ;;
    --cli)
      vl_need_arg "$@"
      UI_SUITE_CLI="$2"
      shift 2
      ;;
    --boot-timeout)
      vl_need_arg "$@"
      UI_BOOT_TIMEOUT="$2"
      shift 2
      ;;
    --skip-overview)
      UI_SKIP_OVERVIEW=1
      shift
      ;;
    --keep-udd)
      UI_KEEP_UDD=1
      shift
      ;;
    --chrome-size)
      vl_need_arg "$@"
      UI_CHROME_W="${2%%x*}"
      UI_CHROME_H="${2##*x}"
      [[ "$UI_CHROME_W" =~ ^[0-9]+$ && "$UI_CHROME_H" =~ ^[0-9]+$ ]] || vl_die "--chrome-size expects WxH, got: $2"
      shift 2
      ;;
    --no-bookmark-bar)
      UI_BOOKMARK_BAR=0
      shift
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

if [[ -n "$UI_SUITE_APP" ]]; then
  TARGET="browseokay"
  UI_SUITE_LABEL="$LABEL"
fi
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
  local pid_filter="${2:-${WINDOW_PID:-0}}"
  VL_OWNER="$owner" VL_OWNER_PID="$pid_filter" swift -e '
import CoreGraphics
import Foundation

let ownerFilter = ProcessInfo.processInfo.environment["VL_OWNER"] ?? ""
let pidFilter = Int(ProcessInfo.processInfo.environment["VL_OWNER_PID"] ?? "0") ?? 0
let options: CGWindowListOption = [.optionAll, .excludeDesktopElements]
guard let raw = CGWindowListCopyWindowInfo(options, kCGNullWindowID) as? [[String: Any]] else {
  exit(2)
}
for window in raw {
  guard let owner = window[kCGWindowOwnerName as String] as? String, owner == ownerFilter else { continue }
  let ownerPid = (window[kCGWindowOwnerPID as String] as? NSNumber)?.intValue ?? 0
  if pidFilter > 0 && ownerPid != pidFilter { continue }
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

# ---------------------------------------------------------------------------
# --ui-suite: three UI acceptance shots (pill / Space overview / agent chrome)
# ---------------------------------------------------------------------------
ui_flag_supported() { # app_bin bundle flag_literal
  local bin="$1" bundle="$2" flag="$3" f outdir
  if grep -a -m1 -q -F "$flag" "$bin" 2>/dev/null; then
    return 0
  fi
  [[ -n "$bundle" ]] || return 1
  outdir="$(cd "$bundle/.." && pwd)"
  for f in "$outdir/libchrome_dll.dylib" \
    "$bundle/Contents/Frameworks/Browseokay Framework.framework/Versions/Current/Browseokay Framework"; do
    if [[ -f "$f" ]] && grep -a -m1 -q -F "$flag" "$f" 2>/dev/null; then
      return 0
    fi
  done
  while IFS= read -r f; do
    [[ -n "$f" ]] || continue
    if grep -a -m1 -q -F "$flag" "$f" 2>/dev/null; then
      return 0
    fi
  done < <(find "$bundle/Contents" -maxdepth 4 -type f \( -name "*.dylib" -o -perm -111 \) 2>/dev/null | head -40)
  return 1
}

ui_pick_window() { # pid needle -> prints TSV line of best matching window
  local pid="$1" needle="$2" listing line id owner onscreen x y w h b64 title tlc
  listing="$(list_windows Browseokay "$pid")"
  [[ -n "$listing" ]] || return 1
  local best="" best_area=0 fallback="" fallback_area=0
  while IFS=$'\t' read -r id owner onscreen x y w h b64; do
    [[ -n "$id" ]] || continue
    title="$(printf '%s' "$b64" | base64 -D 2>/dev/null || true)"
    local area=$((w * h))
    if [[ -n "$needle" ]]; then
      tlc="$(printf '%s' "$title" | tr '[:upper:]' '[:lower:]')"
      case "$tlc" in
        *"$needle"*) ;;
        *) continue ;;
      esac
      printf '%s\t%s\t%s\t%s\t%s\t%s\n' "$id" "$onscreen" "$x" "$y" "$w" "$h"
      return 0
    fi
    if ((area > best_area)); then
      best="$id	$onscreen	$x	$y	$w	$h"
      best_area=$area
    fi
    if [[ "$onscreen" == "1" ]] && ((area > fallback_area)); then
      fallback="$id	$onscreen	$x	$y	$w	$h"
      fallback_area=$area
    fi
  done <<EOF
$listing
EOF
  if [[ -n "$fallback" ]]; then
    printf '%s\n' "$fallback"
    return 0
  fi
  if [[ -n "$best" ]]; then
    printf '%s\n' "$best"
    return 0
  fi
  return 1
}

ui_wait_window() { # pid needle timeout_s -> TSV line
  local pid="$1" needle="$2" timeout_s="$3" deadline line
  deadline=$((SECONDS + timeout_s))
  while ((SECONDS < deadline)); do
    if line="$(ui_pick_window "$pid" "$needle")"; then
      printf '%s\n' "$line"
      return 0
    fi
    sleep 1
  done
  return 1
}

# The Space overview is a frameless TYPE_POPUP widget: CGWindowName is empty
# (no tab/page title). Prefer an explicit title match, then a full-size on-screen
# window with an empty title.
ui_pick_overview_window() { # pid timeout_s -> TSV line
  local pid="$1" timeout_s="$2" deadline listing id owner onscreen x y w h b64 title tlc
  deadline=$((SECONDS + timeout_s))
  while ((SECONDS < deadline)); do
    listing="$(list_windows Browseokay "$pid")"
    while IFS=$'\t' read -r id owner onscreen x y w h b64; do
      [[ -n "$id" ]] || continue
      title="$(printf '%s' "$b64" | base64 -D 2>/dev/null || true)"
      tlc="$(printf '%s' "$title" | tr '[:upper:]' '[:lower:]')"
      case "$tlc" in
        *空间* | *spaces*)
          printf '%s\t%s\t%s\t%s\t%s\t%s\n' "$id" "$onscreen" "$x" "$y" "$w" "$h"
          return 0
          ;;
      esac
    done <<EOF
$listing
EOF
    while IFS=$'\t' read -r id owner onscreen x y w h b64; do
      [[ -n "$id" ]] || continue
      [[ "$onscreen" == "1" ]] || continue
      ((w >= 800 && h >= 500)) || continue
      title="$(printf '%s' "$b64" | base64 -D 2>/dev/null || true)"
      [[ -z "$title" ]] || continue
      printf '%s\t%s\t%s\t%s\t%s\t%s\n' "$id" "$onscreen" "$x" "$y" "$w" "$h"
      return 0
    done <<EOF
$listing
EOF
    # In-window Spaces Manager WebUI renders inside the startup browser window.
    while IFS=$'\t' read -r id owner onscreen x y w h b64; do
      [[ -n "$id" ]] || continue
      [[ "$onscreen" == "1" ]] || continue
      ((w >= 800 && h >= 500)) || continue
      title="$(printf '%s' "$b64" | base64 -D 2>/dev/null || true)"
      tlc="$(printf '%s' "$title" | tr '[:upper:]' '[:lower:]')"
      case "$tlc" in
        *"new tab"* | *"新标签页"* | *"browseokay"* | *"about:blank"*)
          printf '%s\t%s\t%s\t%s\t%s\t%s\n' "$id" "$onscreen" "$x" "$y" "$w" "$h"
          return 0
          ;;
      esac
    done <<EOF
$listing
EOF
    sleep 1
  done
  return 1
}

ui_capture_line() { # tsv_line dest
  local line="$1" dest="$2" id onscreen x y w h
  IFS=$'\t' read -r id onscreen x y w h <<EOF
$line
EOF
  [[ -n "$id" ]] || return 1
  capture_one "$id" "$x" "$y" "$w" "$h" "$onscreen" "$dest" || return 1
  [[ -s "$dest" ]] || return 1
  printf '%s\t%s\t%s\t%s\t%s\n' "$id" "$x" "$y" "$w" "$h"
  return 0
}

ui_crop_pill() { # src dest window_width_css
  local src="$1" dest="$2" winw="$3" dims pw ph scale cw ch ox oy
  dims="$(sips -g pixelWidth -g pixelHeight "$src" 2>/dev/null)"
  pw="$(printf '%s\n' "$dims" | awk '/pixelWidth/ {print $2; exit}')"
  ph="$(printf '%s\n' "$dims" | awk '/pixelHeight/ {print $2; exit}')"
  [[ -n "$pw" && -n "$ph" && -n "$winw" ]] || return 1
  scale=$((pw / winw))
  ((scale >= 1)) || scale=1
  cw=$((440 * scale))
  ch=$((120 * scale))
  ox=$(((pw - cw) / 2))
  oy=$((ph - (30 + 62 + 18) * scale))
  ((ox >= 0)) || ox=0
  ((oy >= 0)) || oy=0
  sips -c "$ch" "$cw" --cropOffset "$oy" "$ox" "$src" --out "$dest" >/dev/null 2>&1 || return 1
  [[ -s "$dest" ]]
}

ui_open_overview_via_menu() { # pid
  local pid="$1" out
  [[ -n "$pid" ]] || return 1
  out="$(osascript -e "
tell application \"System Events\"
  set targetProc to first process whose unix id is $pid
  set frontmost of targetProc to true
  delay 0.6
  tell targetProc
    set found to \"NO\"
    repeat with mb in menu bar items of menu bar 1
      try
        repeat with mi in menu items of menu 1 of mb
          try
            if (name of mi as string) contains \"空间管理器\" then
              click mi
              set found to \"clicked\"
              exit repeat
            end if
          end try
        end repeat
      end try
      if found is \"clicked\" then exit repeat
    end repeat
    return found
  end tell
end tell
" 2>&1 || true)"
  [[ "$out" == "clicked" ]]
}

# CopyFromSurface only returns content for windows that are not fully occluded.
# Stagger the peer windows (parity's /tmp/bk-ui-tile.sh approach) so at least one
# Space window stays visible next to the overview popup during the 3s retry.
ui_tile_windows() { # pid width_css height_css
  local pid="$1" w="$2" h="$3" out
  [[ -n "$pid" && -n "$w" && -n "$h" ]] || return 1
  out="$(osascript -e "
tell application \"System Events\"
  set targetProc to first process whose unix id is $pid
  set frontmost of targetProc to true
  delay 0.3
  tell targetProc
    set n to 0
    repeat with win in windows
      try
        if (size of win) is {$w, $h} then
          set position of win to {60 + n * 110, 60 + n * 90}
          set n to n + 1
        end if
      end try
    end repeat
    return n
  end tell
end tell
" 2>&1 || true)"
  [[ "$out" =~ ^[0-9]+$ ]] || return 1
  vl_log "ui-suite: staggered $out peer windows for thumbnail capture"
  return 0
}

# Match the ego reference framing: 1252x836 css (2504x1673 @2x) with the
# browser window as wide as possible, and (for the blue-chrome comparison)
# the bookmarks bar visible. Both steps are best effort.
ui_setup_agent_window() { # pid width_css height_css
  local pid="$1" w="$2" h="$3" out
  [[ -n "$pid" ]] || return 1
  out="$(osascript -e "
tell application \"System Events\"
  set targetProc to first process whose unix id is $pid
  set frontmost of targetProc to true
  delay 0.5
  tell targetProc
    set targetWindow to missing value
    repeat with win in windows
      try
        if (name of win as string) contains \"example\" then
          set targetWindow to win
          exit repeat
        end if
      end try
    end repeat
    if targetWindow is missing value then
      set targetWindow to window 1
    end if
    set position of targetWindow to {$UI_CHROME_POS_X, $UI_CHROME_POS_Y}
    set size of targetWindow to {$w, $h}
    if $UI_BOOKMARK_BAR is 1 then
      keystroke \"b\" using {command down, shift down}
    end if
    return \"ok\"
  end tell
end tell
" 2>&1 || true)"
  if [[ "$out" != "ok" ]]; then
    vl_log "WARNING: could not resize agent window (${w}x${h}): $(printf '%s' "$out" | head -1)"
    return 1
  fi
  sleep 1
  vl_log "ui-suite: agent window framed at ${w}x${h} css (position $UI_CHROME_POS_X,$UI_CHROME_POS_Y, bookmark bar=$UI_BOOKMARK_BAR)"
  return 0
}

ui_write_manifest() { # rowsfile dest base-label
  local rows="$1" dest="$2" label="$3"
  "$NODE" -e '
const fs = require("node:fs");
const [rowsPath, outPath, label] = process.argv.slice(1);
const rows = [];
if (fs.existsSync(rowsPath)) {
  for (const line of fs.readFileSync(rowsPath, "utf8").split("\n")) {
    if (!line.trim()) continue;
    const [scene, windowId, title, filePath, dims, width, height, status, note] = line.split("\t");
    rows.push({
      scene,
      windowId: Number(windowId) || 0,
      title: title || "",
      path: filePath || "",
      dims,
      windowWidth: Number(width) || 0,
      windowHeight: Number(height) || 0,
      status,
      note: note || "",
    });
  }
}
fs.writeFileSync(outPath, JSON.stringify({
  capturedAt: new Date().toISOString(),
  suite: "ui",
  label,
  screenshots: rows,
}, null, 2) + "\n");
' "$rows" "$dest" "$label"
}

ui_launch_now() { # bin udd logdir [flags...]
  local bin="$1" udd="$2" logdir="$3"
  shift 3
  if (($#)); then
    vl_launch_app "$bin" "$udd" "$logdir" "$@" >/dev/null
  else
    vl_launch_app "$bin" "$udd" "$logdir" >/dev/null
  fi
}

run_ui_suite() {
  local app_input="$1"
  local udd scenes_js rows cleanup_done=0
  local app_cli app_sdk switch_support=0 sock default_sock launch_flags=()
  local scene_status=() scene_note=()

  vl_resolve_app "$app_input" >/dev/null
  local app_bin="$VL_APP_BIN" app_bundle="$VL_APP_BUNDLE"
  [[ -n "$app_bundle" ]] || vl_die "--ui-suite expects an .app bundle (got binary: $app_bin)"

  if [[ -n "$UI_SUITE_CLI" ]]; then
    app_cli="$UI_SUITE_CLI"
  else
    for app_cli in \
      "$app_bundle/Contents/Resources/browseokay-agent/browseokay-browser" \
      "$app_bundle/Contents/Helpers/browseokay-agent/browseokay-browser" \
      "$SCRIPT_DIR/../helper/browseokay-browser"; do
      [[ -x "$app_cli" ]] && break
    done
  fi
  [[ -x "$app_cli" ]] || vl_die "helper CLI not found (use --cli)"
  for app_sdk in \
    "$app_bundle/Contents/Resources/browseokay-agent/index.js" \
    "${EGO_BROWSER_PKG:-$VL_DEFAULT_EGO_PKG}/dist/out/index.js"; do
    [[ -f "$app_sdk" ]] && break
  done
  [[ -f "$app_sdk" ]] || vl_die "bundled SDK index.js not found (looked in app bundle and ego-browser package)"

  if [[ -z "${BROWSEOKAY_NODE:-}" ]]; then
    if BUNDLED_NODE="$(vl_find_bundled_node "$app_bundle")"; then
      export BROWSEOKAY_NODE="$BUNDLED_NODE"
      vl_log "ui-suite: using node bundled with the app: $BUNDLED_NODE"
    fi
  fi
  if vl_app_switch_support "$app_bin" "$app_bundle"; then
    switch_support=1
  fi
  default_sock="$(vl_default_sock)"
  udd="$OUT/.ui-suite-udd-$(vl_stamp)"
  vl_safe_rm_rf "$udd" >/dev/null 2>&1 || true
  mkdir -p "$udd" "$OUT"
  if ((switch_support)); then
    sock="$udd/agent.sock"
    launch_flags=("--browseokay-enable-agent-channel" "--browseokay-agent-sock=$sock")
  else
    sock="$default_sock"
    vl_enable_agent_pref "$NODE" "$udd"
  fi
  local ui_pid="" ui_sock="$sock"
  UI_CUR_PID=""
  UI_CUR_UDD="$udd"
  UI_CUR_SOCK="$ui_sock"

  ui_suite_cleanup() {
    local code=$?
    if ((UI_CLEANUP_DONE)); then
      return 0
    fi
    UI_CLEANUP_DONE=1
    trap - EXIT INT TERM
    if [[ -n "$UI_CUR_PID" ]]; then
      vl_stop_app "$UI_CUR_PID" "$UI_CUR_UDD" "$UI_CUR_SOCK"
      UI_CUR_PID=""
    fi
    if ((UI_KEEP_UDD == 0)); then
      vl_safe_rm_rf "$UI_CUR_UDD" >/dev/null 2>&1 || true
    else
      vl_log "ui-suite: keeping UDD $UI_CUR_UDD"
    fi
    exit "$code"
  }
  trap ui_suite_cleanup EXIT INT TERM

  local base_label="$UI_SUITE_LABEL"
  rows="$OUT/.ui-suite-manifest-$base_label.tsv"
  : >"$rows"
  local failed_shots=0
  local chrome_img="$OUT/ui-$base_label-agent-chrome.png"
  local pill_img="$OUT/ui-$base_label-pill.png"
  local overview_img="$OUT/ui-$base_label-overview.png"

  vl_log "ui-suite: launching isolated app for agent-controlled scene"
  ui_launch_now "$app_bin" "$udd" "$OUT/.ui-suite-logs" ${launch_flags[@]+"${launch_flags[@]}"}
  ui_pid="$VL_APP_PID"
  UI_CUR_PID="$ui_pid"
  if ! WAITED="$(vl_wait_socket "$NODE" "$UI_BOOT_TIMEOUT" "$sock" "$default_sock")"; then
    vl_tail_app "$OUT/.ui-suite-logs" 60 >&2 || true
    vl_die "ui-suite: agent socket did not appear within ${UI_BOOT_TIMEOUT}s"
  fi
  ui_sock="$WAITED"
  UI_CUR_SOCK="$ui_sock"

  scenes_js="$OUT/.ui-suite-scenes-$base_label.mjs"
  cat >"$scenes_js" <<'SCENE_EOF'
const names = ["UI Check", "UI Check 2", "UI Check 3"];
let last = null;
for (const name of names) {
  const task = await taskSpace(name);
  last = task;
  const page = task.page("p1");
  try {
    await page.goto("https://example.com", { waitUntil: "domcontentloaded", timeout: 20000 });
  } catch (error) {
    console.log("goto-warn " + name + ": " + String(error && error.message || error).slice(0, 120));
  }
}
ego.useTaskSpace(last.spaceId);
await ego.setAgentTaskState("Checking the task pill");
console.log("SCENE_OK spaces=" + names.length + " selected=" + last.spaceId + " name=" + last.name);
SCENE_EOF
  if ! BROWSEOKAY_AGENT_SOCK="$ui_sock" timeout 180 "$app_cli" nodejs --sdk-path "$app_sdk" \
    <"$scenes_js" >"$OUT/.ui-suite-helper.log" 2>&1; then
    vl_log "ui-suite: helper scene setup failed:"
    tail -20 "$OUT/.ui-suite-helper.log" >&2 || true
    vl_die "ui-suite: could not build the UI Check task spaces"
  fi
  grep -q "SCENE_OK" "$OUT/.ui-suite-helper.log" ||
    vl_log "WARNING: helper scene output missing SCENE_OK (continuing)"
  ui_setup_agent_window "$ui_pid" "$UI_CHROME_W" "$UI_CHROME_H" || true
  sleep 0.8

  local chrome_line chrome_meta winw
  if chrome_line="$(ui_wait_window "$ui_pid" "example" 20)"; then
    if chrome_meta="$(ui_capture_line "$chrome_line" "$chrome_img")"; then
      IFS=$'\t' read -r _id _x _y winw _hh <<EOF
$chrome_meta
EOF
      if ui_crop_pill "$chrome_img" "$pill_img" "$winw"; then
        scene_status+=("pill=ok")
      else
        scene_status+=("pill=failed")
        failed_shots=$((failed_shots + 1))
      fi
      local chrome_title chrome_id chrome_dims
      chrome_id="$(printf '%s' "$chrome_line" | cut -f1)"
      chrome_title="$(list_windows Browseokay "$ui_pid" | awk -F'\t' -v id="$chrome_id" '$1 == id {print $8}' | head -1 | base64 -D 2>/dev/null || true)"
      chrome_dims="$(png_size "$chrome_img")"
      printf 'agent-chrome\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' \
        "$chrome_id" "$chrome_title" "$chrome_img" "$chrome_dims" "$winw" "$_hh" ok "" >>"$rows"
      printf 'pill\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' \
        "$chrome_id" "pill-crop" "$pill_img" "$(png_size "$pill_img")" "$winw" "$_hh" ok "" >>"$rows"
      scene_status+=("agent-chrome=ok")
      vl_log "ui-suite: agent chrome + pill captured ($chrome_dims)"
    else
      scene_status+=("agent-chrome=failed")
      failed_shots=$((failed_shots + 1))
    fi
  else
    scene_status+=("agent-chrome=failed")
    failed_shots=$((failed_shots + 1))
    vl_log "ui-suite: agent-controlled window (example.com) not found"
  fi

  vl_stop_app "$ui_pid" "$udd" "$ui_sock"
  ui_pid=""
  UI_CUR_PID=""

  if ((UI_SKIP_OVERVIEW == 0)); then
    vl_log "ui-suite: relaunching with Space overview scene"
    local overview_flags=("${launch_flags[@]}")
    local flag_supported=0
    if ui_flag_supported "$app_bin" "$app_bundle" "browseokay-show-space-overview"; then
      flag_supported=1
      overview_flags+=("--browseokay-show-space-overview")
    else
      vl_log "WARNING: app build lacks --browseokay-show-space-overview; will try the menu fallback"
    fi
    ui_launch_now "$app_bin" "$udd" "$OUT/.ui-suite-logs" ${overview_flags[@]+"${overview_flags[@]}"}
    ui_pid="$VL_APP_PID"
    UI_CUR_PID="$ui_pid"
    if ! WAITED="$(vl_wait_socket "$NODE" "$UI_BOOT_TIMEOUT" "$sock" "$default_sock")"; then
      vl_log "ui-suite: socket did not appear for overview relaunch"
      scene_status+=("overview=failed")
      failed_shots=$((failed_shots + 1))
    else
      ui_sock="$WAITED"
      UI_CUR_SOCK="$ui_sock"
      # The flag fires 3s after the first tab strip exists and needs a live
      # Space window at fire time (space_overview_view.cc: CreateSpaceOverviewButton).
      # Create one immediately so the delayed task always has a target.
      cat >"$OUT/.ui-suite-overview-space.mjs" <<'OVERVIEW_SPACE_EOF'
const names = ["UI Check A", "UI Check B", "UI Check C"];
for (const name of names) {
  const task = await taskSpace(name);
  try {
    await task.page("p1").goto("https://example.com", { waitUntil: "domcontentloaded", timeout: 15000 });
  } catch (error) {
    console.log("overview-goto-warn " + name + ": " + String(error && error.message || error).slice(0, 100));
  }
}
console.log("OVERVIEW_SPACES=" + names.length);
OVERVIEW_SPACE_EOF
      BROWSEOKAY_AGENT_SOCK="$ui_sock" timeout 60 "$app_cli" nodejs --sdk-path "$app_sdk" \
        <"$OUT/.ui-suite-overview-space.mjs" >"$OUT/.ui-suite-overview-helper.log" 2>&1 || true
      vl_log "ui-suite: overview helper: $(tail -1 "$OUT/.ui-suite-overview-helper.log" 2>/dev/null || true)"
      local overview_line=""
      overview_line="$(ui_pick_overview_window "$ui_pid" 20)" || true
      if [[ -z "$overview_line" ]] && ((flag_supported == 0)); then
        vl_log "ui-suite: trying menu '空间管理器' for overview"
        ui_open_overview_via_menu "$ui_pid" || true
        overview_line="$(ui_pick_overview_window "$ui_pid" 15)" || true
      fi
      if [[ -n "$overview_line" ]]; then
        OW="$(printf '%s' "$overview_line" | cut -f5)"
        OH="$(printf '%s' "$overview_line" | cut -f6)"
        ui_tile_windows "$ui_pid" "$OW" "$OH" || vl_log "WARNING: could not stagger peer windows (thumbnails may stay placeholder)"
        sleep 7
        overview_line="$(ui_pick_overview_window "$ui_pid" 10)" || true
      fi
      local overview_meta
      if [[ -n "$overview_line" ]] && overview_meta="$(ui_capture_line "$overview_line" "$overview_img")"; then
        local oid otitle odims ow oh
        IFS=$'\t' read -r oid _ _ ow oh <<EOF
$overview_meta
EOF
        otitle="$(list_windows Browseokay "$ui_pid" | awk -F'\t' -v id="$oid" '$1 == id {print $8}' | head -1 | base64 -D 2>/dev/null || true)"
        odims="$(png_size "$overview_img")"
        printf 'overview\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' \
          "$oid" "$otitle" "$overview_img" "$odims" "$ow" "$oh" ok "" >>"$rows"
        scene_status+=("overview=ok")
        vl_log "ui-suite: overview captured ($odims title='$otitle')"
      else
        scene_status+=("overview=failed")
        failed_shots=$((failed_shots + 1))
        vl_log "ui-suite: overview window not captured"
      fi
    fi
    vl_stop_app "$ui_pid" "$udd" "$ui_sock"
    ui_pid=""
    UI_CUR_PID=""
  fi

  ui_write_manifest "$rows" "$OUT/ui-$base_label-manifest.json" "$base_label"
  rm -f "$scenes_js" "$OUT/.ui-suite-helper.log" 2>/dev/null || true

  printf '\n== UI acceptance suite ==\n'
  printf '  app:      %s\n' "$app_bin"
  printf '  label:    %s\n' "$base_label"
  printf '  scenes:   %s\n' "${scene_status[*]:-none}"
  printf '  out:      %s\n' "$OUT"
  printf '  manifest: %s\n' "$OUT/ui-$base_label-manifest.json"
  for f in "$chrome_img" "$pill_img" "$overview_img"; do
    [[ -f "$f" ]] && printf '  shot:     %s (%s)\n' "$f" "$(png_size "$f")"
  done
  printf '  failed:   %s\n' "$failed_shots"
  if ((failed_shots > 0)); then
    exit 1
  fi
  exit 0
}

if [[ -n "$UI_SUITE_APP" ]]; then
  run_ui_suite "$UI_SUITE_APP"
fi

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
