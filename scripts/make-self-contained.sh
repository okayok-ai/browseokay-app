#!/bin/bash
# Copyright 2026 okayok.ai
#
# make-self-contained.sh — ARCHIVAL-ONLY, DO NOT SHIP.
#
# !! KNOWN RENDER DEFECT (2026-11-05): the app produced by this fallback
# !! launches, serves AgentChannel and can render data:/loopback tabs, but a
# !! real external HTTP(S) navigation never commits: the tab target URL is set
# !! while document.readyState stays about:blank and CDP Page.navigate times
# !! out (no DCHECK/FATAL; browser UI thread idle). `verify-bundle.sh`'s render
# !! smoke fails on it. Root cause is the component-build hack (copy 512 dylibs
# !! + install_name_tool rpath rewrite); it is not a supported distribution
# !! path. Use the non-component `out/Dist` build (out/args.dist.gn) instead.
# !! Keep this script only to reproduce/measure the defect or archive.
#
# Legacy description (for context): INTERNAL TESTING FALLBACK for component builds.
#
# The release build (`is_component_build = false`, see out/args.dist.gn) links
# all Chromium code into "Browseokay Framework.framework", so the .app is
# already movable. A component build (`out/Release` today) keeps the real code
# in out/<build>/*.dylib (518 of them, ~835 MB) and the bundle only has rpaths
# pointing back at the build directory. This script makes such an app movable
# by copying every transitively referenced dylib into Contents/Frameworks and
# rewriting/deleting the escaping LC_RPATH entries.
#
# It is a fallback only: the result is ~1 GB, not shippable, and it must be
# re-signed afterwards (scripts/package-app.sh does that; installing
# install_name_tool changes invalidates any existing signature).
#
# Usage
#   scripts/make-self-contained.sh --app PATH [--dylib-dir DIR] [--chromium-src DIR] [--dry-run]
#   (ARCHIVAL ONLY: known render defect, do not deliver the resulting app)
#     --app PATH            .app to rewrite IN PLACE (pass a copy, e.g. the
#                           package-app.sh staging copy)
#     --chromium-src DIR    chromium/src checkout (default below)
#     --dry-run             print the plan without touching anything
#     -h, --help
#
# Exit status: 0 on success; non-zero otherwise.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
APP_REPO="$(cd "$SCRIPT_DIR/.." && pwd)"
WORKSPACE="$(cd "$APP_REPO/.." && pwd)"
CHROMIUM_SRC="${CHROMIUM_SRC:-$WORKSPACE/chromium/src}"

APP=""
DYLIB_DIR=""
DRY_RUN=0

log() { printf '[self-contained] %s\n' "$*"; }
warn() { printf '[self-contained] WARNING: %s\n' "$*" >&2; }
die() {
  printf '[self-contained] ERROR: %s\n' "$*" >&2
  exit 1
}

usage() {
  cat >&2 <<'EOF'
Usage: scripts/make-self-contained.sh --app PATH [--chromium-src DIR] [--dry-run]
  --app PATH            .app to rewrite in place (use a copy!)
  --dylib-dir DIR       directory with the build's *.dylib (default: next to the app)
  --chromium-src DIR    chromium/src checkout
  --dry-run             print the plan only
  -h, --help
EOF
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --app) APP="$2"; shift 2 ;;
    --dylib-dir) DYLIB_DIR="$2"; shift 2 ;;
    --chromium-src) CHROMIUM_SRC="$2"; shift 2 ;;
    --dry-run) DRY_RUN=1; shift ;;
    -h|--help) usage; exit 0 ;;
    *) die "unknown argument: $1 (see --help)" ;;
  esac
done

[[ -n "$APP" ]] || die "--app is required"
[[ -d "$APP" ]] || die "app not found: $APP"
[[ "$APP" == /* ]] || APP="$(cd "$(dirname "$APP")" && pwd)/$(basename "$APP")"
[[ -f "$APP/Contents/Info.plist" ]] || die "not an app bundle: $APP"

BUILD_DIR="${DYLIB_DIR:-$(dirname "$APP")}"
if [[ "$BUILD_DIR" == /* ]]; then :; else BUILD_DIR="$(cd "$BUILD_DIR" && pwd)"; fi

# The dylibs live next to the .app directory inside the out/<config> folder.
if [[ ! -d "$BUILD_DIR" || -z "$(find "$BUILD_DIR" -maxdepth 1 -name '*.dylib' -print -quit)" ]]; then
  die "no *.dylib in $BUILD_DIR — is this a component build? pass --dylib-dir"
fi

log "app:        $APP"
log "dylib dir:  $BUILD_DIR"
log "chromium:   $CHROMIUM_SRC"

PLAN="$(mktemp "${TMPDIR:-/tmp}/browseokay-selfcontained.XXXXXX")"
trap 'rm -f "$PLAN"' EXIT

python3 - "$APP" "$BUILD_DIR" >"$PLAN" <<'PY'
"""Plan the self-containment rewrite.

Emits TSV lines consumed by the shell wrapper:
  COPY <macho> <source-dylib> <destination>
  CHANGE <macho> <old-install-name> <new-install-name>
  RPATH_DEL <macho> <rpath>
  RPATH_ADD <macho> <rpath>
"""
import os
import subprocess
import sys

app, build_dir = sys.argv[1:3]
contents = os.path.abspath(os.path.join(app, "Contents"))
frameworks = os.path.join(contents, "Frameworks")
contents_prefix = contents + os.sep


def run(args):
    proc = subprocess.run(args, capture_output=True, text=True)
    if proc.returncode != 0:
        return ""
    return proc.stdout


def is_macho(path):
    return "Mach-O" in run(["file", "-b", path])


def machos(root):
    """Mach-O files under the nested-code locations (batched `file`)."""
    candidates = []
    for name in ("MacOS", "Frameworks", "Helpers", "Library"):
        base = os.path.join(root, name) if root.endswith("Contents") else os.path.join(root, "Contents", name)
        if not os.path.isdir(base):
            continue
        for dirpath, _dirnames, filenames in os.walk(base):
            for filename in filenames:
                full = os.path.join(dirpath, filename)
                if not os.path.islink(full):
                    candidates.append(full)
    out = []
    batch_size = 400
    for i in range(0, len(candidates), batch_size):
        batch = candidates[i : i + batch_size]
        proc = subprocess.run(["file", "-0"] + batch, capture_output=True, text=True)
        for line in proc.stdout.splitlines():
            if not line:
                continue
            if "\0" in line:
                path, rest = line.split("\0", 1)
                kind = rest.lstrip(": ")
            elif ": " in line:
                path, kind = line.rsplit(": ", 1)
            else:
                continue
            if "Mach-O" in kind:
                out.append(path)
    return out


def deps(path):
    result = []
    for line in run(["otool", "-L", path]).splitlines()[1:]:
        line = line.strip()
        if line:
            result.append(line.split(" (")[0])
    return result


def rpaths(path):
    result = []
    lines = run(["otool", "-l", path]).splitlines()
    for i, line in enumerate(lines):
        if line.strip() == "cmd LC_RPATH":
            for probe in lines[i + 1 : i + 4]:
                probe = probe.strip()
                if probe.startswith("path "):
                    # "path @loader_path/. (offset 12)"
                    value = probe[len("path ") :].split(" (offset")[0]
                    result.append(value.strip())
                    break
    return result


MAIN_EXECUTABLE = os.path.join(contents, "MacOS")
all_machos = machos(contents)
roots = [p for p in all_machos if not p.startswith(frameworks + os.sep)]
if not roots:
    roots = all_machos


def inside_bundle(path):
    path = os.path.abspath(path)
    return path == contents or path.startswith(contents_prefix)


def resolve_rpath(rpath, macho):
    """Resolve @loader_path/@executable_path relative to the Mach-O's folder."""
    base = os.path.dirname(os.path.abspath(macho))
    if rpath.startswith("@loader_path/"):
        return os.path.normpath(os.path.join(base, rpath[len("@loader_path/") :]))
    if rpath.startswith("@executable_path/"):
        return os.path.normpath(
            os.path.join(base, rpath[len("@executable_path/") :])
        )
    if rpath.startswith("@"):
        return ""
    return os.path.abspath(rpath)


copies = {}       # destination -> source
changes = []      # (macho, old, new)
seen_sources = set()
queue = list(roots)
processed = set()

while queue:
    macho = queue.pop(0)
    if macho in processed:
        continue
    processed.add(macho)
    for dep in deps(macho):
        if dep.startswith("@rpath/"):
            rest = dep[len("@rpath/") :]
            bundled = os.path.join(frameworks, rest)
            if os.path.exists(bundled):
                if bundled not in processed:
                    queue.append(bundled)
                continue
            candidate = os.path.join(build_dir, rest)
            if not os.path.exists(candidate):
                continue
            dest = os.path.join(frameworks, os.path.basename(rest))
            if dest not in copies and os.path.abspath(dest) != os.path.abspath(candidate):
                copies[dest] = candidate
            if dest not in processed:
                queue.append(dest if dest in copies else candidate)
            # Inspect the built dylib itself for further dependencies.
            queue.append(candidate)
        elif dep.startswith("/") and not dep.startswith(("/usr/lib/", "/System/")):
            if dep in seen_sources:
                continue
            if not os.path.exists(dep):
                continue
            if inside_bundle(dep):
                continue
            seen_sources.add(dep)
            dest = os.path.join(frameworks, os.path.basename(dep))
            if not os.path.exists(dest):
                copies[dest] = dep
            changes.append((macho, dep, "@rpath/" + os.path.basename(dep)))
            queue.append(dest if dest in copies else dep)

for dest, src in sorted(copies.items()):
    print("COPY\t%s\t%s" % (src, dest))
for macho, old, new in changes:
    print("CHANGE\t%s\t%s\t%s" % (macho, old, new))

# Repair LC_RPATH: delete everything that escapes the bundle, then make sure
# each Mach-O that has @rpath dependencies can resolve Frameworks/<name>.
frameworks_abs = os.path.abspath(frameworks)

for macho in machos(contents):
    existing = rpaths(macho)
    kept = []
    for rp in existing:
        if rp.startswith("@"):
            resolved = resolve_rpath(rp, macho)
            if resolved and not inside_bundle(resolved):
                print("RPATH_DEL\t%s\t%s" % (macho, rp))
                continue
        else:
            # Absolute rpath: never valid for a moved bundle.
            print("RPATH_DEL\t%s\t%s" % (macho, rp))
            continue
        kept.append(rp)
    if not any(dep.startswith("@rpath/") for dep in deps(macho)):
        continue
    # If one of the surviving rpaths already points at Contents/Frameworks the
    # copied dylibs resolve there; only then does a new LC_RPATH need to be
    # added (and install_name_tool can fail on binaries linked without header
    # padding, so avoid touching them when unnecessary).
    resolvable = False
    for rp in kept:
        resolved = resolve_rpath(rp, macho)
        if resolved and os.path.abspath(resolved) == frameworks_abs:
            resolvable = True
            break
    if resolvable:
        continue
    rel = os.path.relpath(frameworks_abs, os.path.dirname(os.path.abspath(macho)))
    wanted = "@loader_path/" + rel if rel != "." else "@loader_path/."
    if wanted not in kept:
        print("RPATH_ADD\t%s\t%s" % (macho, wanted))
PY

count_lines() { grep -c "$1" "$PLAN" 2>/dev/null || true; }
NCOPY="$(count_lines '^COPY')"
NCHANGE="$(count_lines '^CHANGE')"
NDEL="$(count_lines '^RPATH_DEL')"
NADD="$(count_lines '^RPATH_ADD')"
log "plan: $NCOPY dylib(s) to copy, $NCHANGE install-name fixup(s), $NDEL rpath(s) to delete, $NADD rpath(s) to add"

if [[ "$DRY_RUN" == "1" ]]; then
  log "--dry-run: plan only"
  sed 's/^/  /' "$PLAN"
  exit 0
fi

[[ "$NCOPY" != "0" ]] || warn "no dylibs to copy — app may already be self-contained"

while IFS=$'\t' read -r op a b c; do
  case "$op" in
    COPY)
      mkdir -p "$(dirname "$b")"
      cp -p "$a" "$b"
      chmod u+w "$b"
      ;;
    CHANGE)
      install_name_tool -change "$b" "$c" "$a" 2>/dev/null ||
        warn "install_name_tool -change failed: $a ($b)"
      ;;
    RPATH_DEL)
      install_name_tool -delete_rpath "$b" "$a" 2>/dev/null ||
        warn "install_name_tool -delete_rpath failed: $a ($b)"
      ;;
    RPATH_ADD)
      install_name_tool -add_rpath "$b" "$a" 2>/dev/null ||
        warn "install_name_tool -add_rpath failed: $a ($b)"
      ;;
    "") ;;
    *) warn "unknown plan op: $op" ;;
  esac
done <"$PLAN"

# install_name_tool invalidates signatures; strip the stale ones so the caller
# re-signs a clean bundle.
find "$APP/Contents" -type f -print 2>/dev/null |
  while IFS= read -r f; do
    if file -b "$f" 2>/dev/null | grep -q 'Mach-O'; then
      codesign --remove-signature "$f" >/dev/null 2>&1 || true
    fi
  done
codesign --remove-signature "$APP" >/dev/null 2>&1 || true

size="$(du -sh "$APP" | awk '{print $1}')"
log "self-contained fallback applied: $size"
warn "ARCHIVAL ONLY / DO NOT SHIP: component-build fallback has a KNOWN RENDER"
warn "DEFECT (external HTTP(S) navigation never commits; verify-bundle render"
warn "smoke fails). Ship the out/Dist non-component build instead"
warn "(chromium/src/out/args.dist.gn). Re-sign only for defect reproduction:"
warn "  scripts/package-app.sh --app '$APP'"
warn "If verify-bundle.sh reports LC_RPATH entries that install_name_tool could"
warn "not remove (linked without header padding), re-run it with"
warn "  --allow-legacy-rpaths"
warn "(those entries are vestigial: dependencies resolve through the in-bundle"
warn "@loader_path/. and @executable_path/../Frameworks rpaths)."
