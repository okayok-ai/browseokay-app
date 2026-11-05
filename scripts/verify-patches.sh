#!/usr/bin/env bash
# Verify the patch export protocol in chromium_patches/ without ever touching a
# Chromium source tree.
#
# Two layers:
#
#   static (always, no Chromium checkout required)
#     - every *.patch applies to a path that is not also shipped as a new
#       chromium_files/ entry;
#     - each patch declares the matching `diff --git a/<path> b/<path>` header;
#     - .features.yaml still mentions (or at least warns about) every exported
#       path.
#
#   deep (when a Chromium checkout with BASE_COMMIT is available)
#     - rebuild a throw-away sparse repository in $TMPDIR from
#       `git archive <BASE_COMMIT> -- <patch targets>` (read-only on the source
#       tree), commit it, then `git apply --check --3way` every patch;
#     - apply all patches and regenerate each patch from `git diff BASE -- path`
#       to prove the export round-trips (index abbreviations are normalized).
#
# Usage: scripts/verify-patches.sh [--static|--require-deep] [-h|--help]
#
# Environment:
#   CHROMIUM_SRC   Chromium checkout to read BASE_COMMIT blobs from.
#                  Defaults to $ROOT/../chromium/src, then /Volumes/ZT2T/chromium/src.
#   BASE_COMMIT    Overrides the BASE_COMMIT file.
#
# Exit codes: 0 ok, 1 verification failure, 2 usage error.

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
MODE="auto"

usage() {
  sed -n '2,30p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --static) MODE="static" ;;
    --require-deep) MODE="require-deep" ;;
    -h|--help) usage; exit 0 ;;
    *) echo "verify-patches: unknown argument: $1" >&2; usage >&2; exit 2 ;;
  esac
  shift
done

failures=0
tmp_dir=""
cleanup() {
  if [[ -n "$tmp_dir" && -d "$tmp_dir" ]]; then rm -rf "$tmp_dir"; fi
}
trap cleanup EXIT

fail() {
  echo "FAIL: $*" >&2
  failures=$((failures + 1))
}

pass() {
  echo "ok   $*"
}

PATCH_ROOT="$ROOT/chromium_patches"
FILES_ROOT="$ROOT/chromium_files"
BASE_COMMIT="${BASE_COMMIT:-$(cat "$ROOT/BASE_COMMIT")}"
if [[ -z "$BASE_COMMIT" ]]; then
  echo "verify-patches: BASE_COMMIT is empty" >&2
  exit 1
fi

patches=()
while IFS= read -r patch; do
  patches+=("$patch")
done < <(find "$PATCH_ROOT" -name '*.patch' -type f | sort)

if [[ ${#patches[@]} -eq 0 ]]; then
  echo "verify-patches: no .patch files under $PATCH_ROOT" >&2
  exit 1
fi

# ---------------------------------------------------------------------------
# Discover a Chromium checkout (only needed for the deep layer).
# ---------------------------------------------------------------------------
chromium_src=""
for candidate in "${CHROMIUM_SRC:-}" "$ROOT/../chromium/src" "/Volumes/ZT2T/chromium/src"; do
  [[ -n "$candidate" ]] || continue
  if git -C "$candidate" rev-parse --git-dir >/dev/null 2>&1; then
    chromium_src="$candidate"
    break
  fi
done

deep_available=0
if [[ -n "$chromium_src" ]] && git -C "$chromium_src" cat-file -e "${BASE_COMMIT}^{commit}" 2>/dev/null; then
  deep_available=1
fi
if [[ "$MODE" == "require-deep" && "$deep_available" -ne 1 ]]; then
  echo "verify-patches: --require-deep requested but no Chromium checkout with BASE_COMMIT=$BASE_COMMIT was found." >&2
  echo "                Checked: \$CHROMIUM_SRC, $ROOT/../chromium/src, /Volumes/ZT2T/chromium/src" >&2
  exit 1
fi

echo "== static checks =="
echo "   base commit: $BASE_COMMIT"
echo "   patches:     ${#patches[@]}"

# Paths exported as new files, used for the overlap assertion.
files_count=0
if [[ -d "$FILES_ROOT" ]]; then
  files_count=$(find "$FILES_ROOT" -type f | wc -l | tr -d ' ')
fi

# Manifest patterns (.features.yaml is hand maintained; missing coverage is a
# warning until the manifest is brought back in sync).
manifest_patterns=()
if [[ -f "$PATCH_ROOT/.features.yaml" ]]; then
  while IFS= read -r line; do
    if [[ "$line" =~ ^[[:space:]]*-[[:space:]](.+)$ ]]; then
      manifest_patterns+=("${BASH_REMATCH[1]}")
    fi
  done < "$PATCH_ROOT/.features.yaml"
fi
manifest_unmatched=()

manifest_matches() {
  local path="$1" pattern
  for pattern in ${manifest_patterns[@]+"${manifest_patterns[@]}"}; do
    # In [[ == ]] patterns, * also matches '/', which is exactly what the
    # `chrome/browser/browseokay/**` style entries mean here.
    if [[ "$path" == $pattern ]]; then return 0; fi
  done
  return 1
}

for patch in "${patches[@]}"; do
  relative="${patch#"$PATCH_ROOT/"}"
  path="${relative%.patch}"
  label="${path}"

  case "$path" in
    *..*|/*)
      fail "$label: patch path escapes the repository"
      continue
      ;;
  esac
  if [[ ! -s "$patch" ]]; then
    fail "$label: empty patch file"
    continue
  fi
  if ! grep -Fq "diff --git a/$path b/$path" "$patch"; then
    fail "$label: patch header does not match its file path"
    continue
  fi
  if [[ -e "$FILES_ROOT/$path" ]]; then
    fail "$label: exported both as patch and as chromium_files entry"
    continue
  fi
  if [[ ${#manifest_patterns[@]} -gt 0 ]] && ! manifest_matches "$path"; then
    manifest_unmatched+=("$path")
  fi
done

if [[ ${#manifest_unmatched[@]} -gt 0 ]]; then
  echo "warn: ${#manifest_unmatched[@]} exported path(s) are not listed in chromium_patches/.features.yaml:"
  for path in "${manifest_unmatched[@]}"; do
    echo "        $path"
  done
fi

# Assert the two export kinds are disjoint (files side of the same contract).
if [[ -d "$FILES_ROOT" ]]; then
  while IFS= read -r file; do
    relative="${file#"$FILES_ROOT/"}"
    if [[ -e "$PATCH_ROOT/$relative.patch" ]]; then
      fail "$relative: exported both as chromium_files entry and as patch"
    fi
  done < <(find "$FILES_ROOT" -type f | sort)
fi

if [[ "$failures" -eq 0 ]]; then
  pass "static patch protocol (${#patches[@]} patches + $files_count new files)"
fi

# ---------------------------------------------------------------------------
# Deep layer: sparse throw-away repository + apply --check --3way + round-trip.
# The Chromium source tree is only read with `git archive` / `git cat-file`.
# ---------------------------------------------------------------------------
deep_verify() {
  local src="$1"
  tmp_dir="$(mktemp -d "${TMPDIR:-/tmp}/browseokay-verify-patches.XXXXXX")"
  local repo="$tmp_dir/repo"
  local base_paths=()

  echo
  echo "== deep checks (source: $src, read-only) =="

  for patch in "${patches[@]}"; do
    relative="${patch#"$PATCH_ROOT/"}"
    path="${relative%.patch}"
    if ! git -C "$src" cat-file -e "${BASE_COMMIT}:${path}" 2>/dev/null; then
      fail "$path: patch target does not exist in BASE_COMMIT (should be a chromium_files entry)"
      return 1
    fi
    base_paths+=("$path")
  done

  mkdir -p "$repo"
  git init -q "$repo"
  git -C "$repo" config user.email "verify-patches@browseokay.invalid"
  git -C "$repo" config user.name "verify-patches"
  git -C "$src" archive "$BASE_COMMIT" -- "${base_paths[@]}" | tar -x -C "$repo"
  git -C "$repo" add -A
  git -C "$repo" commit -q -m "base $BASE_COMMIT"

  local check_failures=0
  for patch in "${patches[@]}"; do
    relative="${patch#"$PATCH_ROOT/"}"
    path="${relative%.patch}"
    if git -C "$repo" apply --check --3way "$patch" 2>"$tmp_dir/apply.err"; then
      :
    else
      check_failures=$((check_failures + 1))
      fail "$path: git apply --check --3way failed"
      sed 's/^/        /' "$tmp_dir/apply.err" >&2 || true
    fi
  done
  if [[ "$check_failures" -eq 0 ]]; then
    pass "git apply --check --3way (${#patches[@]}/${#patches[@]})"
    return 0
  fi
  return 1
}

roundtrip_verify() {
  local src="$1"
  local repo="$tmp_dir/repo"
  local roundtrip_failures=0
  # The sparse repository has its own base commit; chromium's BASE_COMMIT sha is
  # not an object here, so diff against the committed snapshot instead.
  local base_rev
  base_rev="$(git -C "$repo" rev-parse HEAD)"

  for patch in "${patches[@]}"; do
    relative="${patch#"$PATCH_ROOT/"}"
    path="${relative%.patch}"
    if ! git -C "$repo" apply --3way "$patch" 2>"$tmp_dir/apply.err"; then
      roundtrip_failures=$((roundtrip_failures + 1))
      fail "$path: git apply --3way failed during round-trip"
      sed 's/^/        /' "$tmp_dir/apply.err" >&2 || true
      continue
    fi
  done
  if [[ "$roundtrip_failures" -ne 0 ]]; then
    return 1
  fi

  for patch in "${patches[@]}"; do
    relative="${patch#"$PATCH_ROOT/"}"
    path="${relative%.patch}"
    git -C "$repo" diff --no-renames "$base_rev" -- "$path" > "$tmp_dir/regenerated.patch"
    # Only the `index <abbrev>..<abbrev>` line depends on the repository object
    # count; the patch content itself must be byte-identical.
    sed '/^index /d' "$patch" > "$tmp_dir/original.patch"
    sed '/^index /d' "$tmp_dir/regenerated.patch" > "$tmp_dir/regenerated.normalized.patch"
    if ! cmp -s "$tmp_dir/original.patch" "$tmp_dir/regenerated.normalized.patch"; then
      roundtrip_failures=$((roundtrip_failures + 1))
      fail "$path: regenerated patch differs from the exported patch"
      diff -u "$tmp_dir/original.patch" "$tmp_dir/regenerated.normalized.patch" \
        | sed 's/^/        /' >&2 || true
    fi
  done
  if [[ "$roundtrip_failures" -eq 0 ]]; then
    pass "export round-trip (${#patches[@]}/${#patches[@]} byte-identical after index normalization)"
    return 0
  fi
  return 1
}

if [[ "$MODE" == "static" ]]; then
  echo
  echo "deep checks: skipped (--static)"
elif [[ "$deep_available" -eq 1 ]]; then
  if deep_verify "$chromium_src"; then
    roundtrip_verify "$chromium_src" || true
  fi
else
  echo
  echo "deep checks: skipped (no Chromium checkout with BASE_COMMIT=$BASE_COMMIT)"
  echo "             set CHROMIUM_SRC to run the apply --check --3way + round-trip layer"
fi

echo
if [[ "$failures" -ne 0 ]]; then
  echo "verify-patches: FAILED ($failures problem(s))" >&2
  exit 1
fi
echo "verify-patches: PASSED"
