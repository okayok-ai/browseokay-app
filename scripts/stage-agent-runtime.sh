#!/bin/bash
# Copyright 2026 okayok.ai
#
# stage-agent-runtime.sh — stage the Browseokay agent runtime so the Chromium
# build can copy it into Browseokay.app.
#
# What gets staged
#   Node.js runtime + helper/ JS + ego-browser SDK payload. The staging tree
#   deliberately mirrors the destination bundle layout, because
#   chromium/src/chrome/BUILD.gn bundles these two directories recursively with
#   `bundle_data` (see the "Browseokay agent runtime" block there):
#
#     <stage>/Contents/Helpers/browseokay-agent/
#         node                     official Node.js (LTS preferred; ~117 MB)
#         browseokay ->    symlinks back to the JS files in Resources
#         *.mjs ->                 (see "Codesigning" note)
#     <stage>/Contents/Resources/browseokay-agent/
#         browseokay       launcher; resolves ./node next to itself
#         cli.mjs, agent-channel-client.mjs, ego-bindings.mjs, ego-errors.mjs,
#         sdk-resolver.mjs, user-script.mjs, ...
#         node ->                  symlink back to the Helpers runtime
#         index.js                 ego-browser SDK single-file build
#         agent-skills/ego-browser SDK site-skill resources (read by the SDK)
#         ego-browser/             SKILL{,.macos,.windows}.md printed by `skill`
#         skill-body/SKILL.md      canonical skill source (provenance only)
#         manifest.json            versions + sha256 of every staged file
#
#   Codesigning note: Contents/Helpers is a nested-code location for codesign.
#   Non-Mach-O files placed there directly make `codesign` reject the whole app
#   ("code object is not signed at all"). Only the Mach-O node binary lives
#   there for real; the JS files are real files in Resources and exposed under
#   Helpers/ via symlinks (codesign seals symlinks without treating them as
#   nested code). Both entry points work:
#     Contents/Helpers/browseokay-agent/browseokay   (symlink)
#     Contents/Resources/browseokay-agent/browseokay (real file)
#   This is verified by scripts/verify-bundle.sh and by package-app.sh's
#   codesign --verify --deep --strict step.
#
#   The stage directory is OUTSIDE every git checkout on purpose (the Node
#   binary alone is ~117 MB and must never be committed):
#     default: /Volumes/Data1/workspace/okayok/.stage/browseokay-agent
#   chrome/BUILD.gn reads it through the BROWSEOKAY_AGENT_STAGE environment
#   variable at `gn gen` time, falling back to the same default path.
#
# Usage
#   scripts/stage-agent-runtime.sh [options]
#     --stage DIR        stage directory (default: see above)
#     --node PATH        Node.js binary to bundle (default: prefer Node 24/22 LTS)
#     --sdk-dist DIR     ego-browser dist/out directory (default below)
#     --skip-tests       skip running helper/tests/ with the selected Node.js
#     --allow-non-lts    allow a non-LTS Node.js (e.g. v26); internal testing only
#     -h, --help
#
#   Environment: BROWSEOKAY_AGENT_STAGE, BROWSEOKAY_NODE_BIN, BROWSEOKAY_SDK_DIST
#
# Exit status: 0 on success; non-zero with a readable message otherwise.
# The script never writes inside the chromium checkout or the git repositories.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
APP_REPO="$(cd "$SCRIPT_DIR/.." && pwd)"
WORKSPACE="$(cd "$APP_REPO/.." && pwd)"

DEFAULT_STAGE="$WORKSPACE/.stage/browseokay-agent"
STAGE="${BROWSEOKAY_AGENT_STAGE:-$DEFAULT_STAGE}"
SDK_DIST="${BROWSEOKAY_SDK_DIST:-$WORKSPACE/browseokay-agent/package/ego-browser/dist/out}"
HELPER_DIR="$APP_REPO/helper"

NODE_OVERRIDE=""
SKIP_TESTS=0
ALLOW_NON_LTS=0

log() { printf '[stage-agent] %s\n' "$*"; }
warn() { printf '[stage-agent] WARNING: %s\n' "$*" >&2; }
die() {
  printf '[stage-agent] ERROR: %s\n' "$*" >&2
  exit 1
}

usage() {
  cat >&2 <<'EOF'
Usage: scripts/stage-agent-runtime.sh [options]

  --stage DIR        stage directory (default /Volumes/Data1/workspace/okayok/.stage/browseokay-agent)
  --node PATH        Node.js binary to bundle (default: prefer Node 24/22 LTS)
  --sdk-dist DIR     ego-browser dist/out directory
  --skip-tests       skip running helper/tests/ with the selected Node.js
  --allow-non-lts    allow a non-LTS Node.js (e.g. v26); internal testing only
  -h, --help         show this help

Environment: BROWSEOKAY_AGENT_STAGE, BROWSEOKAY_NODE_BIN, BROWSEOKAY_SDK_DIST
EOF
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --stage)
      [[ $# -ge 2 ]] || die "--stage needs a value"
      STAGE="$2"
      shift 2
      ;;
    --node)
      [[ $# -ge 2 ]] || die "--node needs a value"
      NODE_OVERRIDE="$2"
      shift 2
      ;;
    --sdk-dist)
      [[ $# -ge 2 ]] || die "--sdk-dist needs a value"
      SDK_DIST="$2"
      shift 2
      ;;
    --skip-tests)
      SKIP_TESTS=1
      shift
      ;;
    --allow-non-lts)
      ALLOW_NON_LTS=1
      shift
      ;;
    -h | --help)
      usage
      exit 0
      ;;
    *)
      die "unknown argument: $1 (see --help)"
      ;;
  esac
done

if [[ "$STAGE" != /* ]]; then
  STAGE="$(pwd)/$STAGE"
fi
if [[ -n "${BROWSEOKAY_NODE_BIN:-}" && -z "$NODE_OVERRIDE" ]]; then
  NODE_OVERRIDE="$BROWSEOKAY_NODE_BIN"
fi

# --- Node.js selection -------------------------------------------------------
# Distribution policy: bundle an LTS line (Node 22 or 24). The helper tests are
# run with whatever binary is bundled before it is staged, so a newer/odd
# release only ships when explicitly allowed (--allow-non-lts).
node_major() {
  local v
  v="$("$1" --version 2>/dev/null)" || return 1
  case "$v" in
    v[0-9]*) ;;
    *) return 1 ;;
  esac
  printf '%s\n' "${v#v}" | cut -d. -f1
}

pick_node() {
  local c major fallback last
  local -a lts fallback_list
  lts=()
  fallback_list=()
  last=""

  if [[ -n "$NODE_OVERRIDE" ]]; then
    [[ -x "$NODE_OVERRIDE" ]] || die "--node/--BROWSEOKAY_NODE_BIN is not executable: $NODE_OVERRIDE"
    printf '%s\n' "$NODE_OVERRIDE"
    return 0
  fi

  # Prefer LTS lines, newest LTS first: nvm (24 then 22), Homebrew, then any
  # nvm install, then the PATH node. Globs are deliberately unquoted.
  for c in "$HOME"/.nvm/versions/node/v24.*/bin/node; do
    [[ -x "$c" ]] && lts+=("$c")
  done
  for c in "$HOME"/.nvm/versions/node/v22.*/bin/node; do
    [[ -x "$c" ]] && lts+=("$c")
  done
  for c in \
    /opt/homebrew/opt/node@24/bin/node \
    /opt/homebrew/opt/node@22/bin/node \
    /usr/local/opt/node@24/bin/node \
    /usr/local/opt/node@22/bin/node; do
    [[ -x "$c" ]] && lts+=("$c")
  done
  for c in "$HOME"/.nvm/versions/node/*/bin/node; do
    [[ -x "$c" ]] && fallback_list+=("$c")
  done
  if command -v node >/dev/null 2>&1; then
    fallback_list+=("$(command -v node)")
  fi

  for c in ${lts[@]+"${lts[@]}"}; do
    major="$(node_major "$c")" || continue
    if [[ "$major" == "22" || "$major" == "24" ]]; then
      printf '%s\n' "$c"
      return 0
    fi
  done

  for c in ${fallback_list[@]+"${fallback_list[@]}"}; do
    major="$(node_major "$c")" || continue
    if [[ "$major" == "22" || "$major" == "24" ]]; then
      printf '%s\n' "$c"
      return 0
    fi
  done

  # Non-LTS fallback (v25/v26/...): require an explicit opt-in for distribution.
  for c in ${fallback_list[@]+"${fallback_list[@]}"}; do
    major="$(node_major "$c")" || continue
    if [[ "$major" -ge 22 ]] 2>/dev/null; then
      last="$c"
    fi
  done
  if [[ -n "$last" ]]; then
    if [[ "$ALLOW_NON_LTS" == "1" ]]; then
      warn "using non-LTS Node.js $("$last" --version) from $last (internal testing only)"
      printf '%s\n' "$last"
      return 0
    fi
    die "only non-LTS Node.js found ($last, $("$last" --version)); pass --allow-non-lts for internal testing, or install Node 22/24 LTS"
  fi
  die "no Node.js >= 22 found (looked in nvm, Homebrew and PATH); pass --node PATH"
}

require_file() {
  [[ -f "$1" ]] || die "missing required file: $1"
}

preflight() {
  require_file "$HELPER_DIR/cli.mjs"
  require_file "$HELPER_DIR/browseokay"
  require_file "$HELPER_DIR/agent-channel-client.mjs"
  require_file "$HELPER_DIR/ego-bindings.mjs"
  require_file "$HELPER_DIR/ego-errors.mjs"
  require_file "$HELPER_DIR/sdk-resolver.mjs"
  require_file "$SDK_DIST/index.js"
  [[ -d "$SDK_DIST/ego-browser" ]] || die "missing SDK guide dir: $SDK_DIST/ego-browser"
  require_file "$SDK_DIST/ego-browser/SKILL.md"
  [[ -f "$SDK_DIST/agent-skills/ego-browser/SKILL.md" ]] ||
    die "missing SDK agent-skills: $SDK_DIST/agent-skills/ego-browser/SKILL.md"
}

check_node_portability() {
  local node="$1" dep
  # The bundled runtime must not depend on the build machine's Homebrew/nvm
  # prefixes; only system frameworks/libraries are acceptable.
  if command -v otool >/dev/null 2>&1; then
    while IFS= read -r dep; do
      case "$dep" in
        /usr/lib/* | /System/* | /usr/lib | /System) ;;
        @rpath/* | @loader_path/* | @executable_path/*) ;;
        "") ;;
        *)
          die "bundled Node.js has a non-system dependency: $dep (use an official Node.js binary)"
          ;;
      esac
    done < <(otool -L "$node" | awk 'NR > 1 {print $1}')
  fi
}

run_helper_tests() {
  local node="$1" tmp failed=0
  if [[ "$SKIP_TESTS" == "1" ]]; then
    warn "helper tests skipped (--skip-tests); bundled runtime is unverified"
    return 0
  fi
  tmp="$(mktemp -d "${TMPDIR:-/tmp}/browseokay-helper-test.XXXXXX")"
  cp -R "$HELPER_DIR/." "$tmp/"
  log "running helper tests with $("$node" --version) (node --test)"
  if ! BROWSEOKAY_SDK_PATH="$SDK_DIST/index.js" "$node" --test "$tmp"/tests/*.mjs >"$tmp/test.log" 2>&1; then
    failed=1
  fi
  if [[ "$failed" == "1" ]]; then
    tail -n 40 "$tmp/test.log" >&2
    rm -rf "$tmp"
    die "helper tests failed with $("$node" --version); refusing to stage this runtime"
  fi
  log "helper tests: PASS"
  rm -rf "$tmp"
}

# --- staging -----------------------------------------------------------------
STAGE_PARENT="$(dirname "$STAGE")"
BUILD_DIR="$STAGE.staging.$$"

stage_node() {
  install -m 0755 "$1" "$2"
}

stage_helper() {
  local helpers="$1" resources="$2" f base name
  local -a copied
  copied=()

  # Real files in Resources (see the codesigning note in the header).
  install -m 0755 "$HELPER_DIR/browseokay" "$resources/browseokay"
  copied+=("browseokay")
  # Every helper module ships except the in-repo fake channel server, which is
  # test-only (helper/tests/ and fake-agent-channel-server.mjs stay behind).
  for f in "$HELPER_DIR"/*.mjs; do
    base="$(basename "$f")"
    [[ "$base" == "fake-agent-channel-server.mjs" ]] && continue
    install -m 0644 "$f" "$resources/$base"
    copied+=("$base")
  done
  [[ ${#copied[@]} -ge 6 ]] || die "helper module set looks incomplete (${#copied[@]} files)"

  # Only the Mach-O runtime is a real file under Contents/Helpers; the JS
  # modules are exposed through symlinks (codesign rejects non-code files that
  # live directly in a nested-code location).
  for name in ${copied[@]+"${copied[@]}"}; do
    ln -sfn "../../Resources/browseokay-agent/$name" "$helpers/$name"
  done
  # And a link back so the launcher also works when invoked from Resources.
  ln -sfn "../../Helpers/browseokay-agent/node" "$resources/node"
}

stage_sdk() {
  local resources="$1" pkg_root
  cp "$SDK_DIST/index.js" "$resources/index.js"
  cp -R "$SDK_DIST/agent-skills" "$resources/agent-skills"
  cp -R "$SDK_DIST/ego-browser" "$resources/ego-browser"
  # skill-body/ is the canonical source the render guides are generated from;
  # the runtime reads ego-browser/SKILL*.md, but keeping the source next to the
  # payload keeps the bundle self-describing/provable.
  pkg_root="$(cd "$SDK_DIST/../.." && pwd)" # package/ego-browser
  if [[ -d "$pkg_root/skill-body" ]]; then
    cp -R "$pkg_root/skill-body" "$resources/skill-body"
  fi
}

stage_harness_templates() {
  local resources="$1" harness_src="$APP_REPO/harness" harness_dst="$resources/harness" f
  [[ -d "$harness_src" ]] || return 0
  mkdir -p "$harness_dst"
  for f in package.json browseokay.patch.yml launch.mjs; do
    [[ -f "$harness_src/$f" ]] || die "missing harness template file: $harness_src/$f"
    install -m 0644 "$harness_src/$f" "$harness_dst/$f"
  done
  if [[ -d "$harness_src/skills" ]]; then
    rm -rf "$harness_dst/skills"
    cp -R "$harness_src/skills" "$harness_dst/skills"
  fi
  if [[ -d "$harness_src/plugins" ]]; then
    rm -rf "$harness_dst/plugins"
    cp -R "$harness_src/plugins" "$harness_dst/plugins"
  fi
}

write_manifest() {
  local helpers="$1" resources="$2" node_src="$3" node_signer="$4" node_team="$5"
  python3 - "$helpers" "$resources" "$node_src" "$node_signer" "$node_team" >"$resources/manifest.json" <<'MANIFEST_PY'
import hashlib
import json
import os
import sys
import time

helpers, resources, node_src, node_signer, node_team = sys.argv[1:6]


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def walk(root):
    out = []
    for dirpath, _dirnames, filenames in os.walk(root):
        for name in filenames:
            full = os.path.join(dirpath, name)
            if os.path.islink(full):
                continue
            out.append(os.path.relpath(full, root))
    return sorted(out)


files = {}
for rel in walk(resources):
    if rel in ("manifest.json", "node"):
        continue
    files[rel] = sha256(os.path.join(resources, rel))

links = {}
for name in sorted(os.listdir(helpers)):
    full = os.path.join(helpers, name)
    if os.path.islink(full):
        links["Contents/Helpers/browseokay-agent/" + name] = os.readlink(full)

node_version = os.popen('"%s" --version' % os.path.join(helpers, "node")).read().strip()
manifest = {
    "schemaVersion": 1,
    "product": "browseokay-agent-runtime",
    "stagedAt": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
    "layout": {
        "node": "Contents/Helpers/browseokay-agent/node",
        "helper": "Contents/Resources/browseokay-agent",
        "sdk": "Contents/Resources/browseokay-agent/index.js",
    },
    "node": {
        "version": node_version,
        "source": node_src,
        "sha256": sha256(os.path.join(helpers, "node")),
        "signedBy": node_signer,
        "teamIdentifier": node_team,
        "note": "Official Node.js binary; re-signed with the Browseokay identity at packaging time (hardened runtime + allow-jit).",
    },
    "helper": {"files": files},
    "links": links,
    "sdk": {"files": files},
}
json.dump(manifest, sys.stdout, indent=2, sort_keys=True)
sys.stdout.write("\n")
MANIFEST_PY
  [[ -s "$resources/manifest.json" ]] || die "failed to write manifest.json"
}

verify_stage() {
  local helpers="$1" resources="$2" mjs tmp launcher version_out skill_out
  log "verifying staged runtime before publishing it"
  [[ -x "$helpers/node" ]] || die "staged node is not executable"
  [[ -L "$helpers/browseokay" ]] || die "helper launcher symlink missing under Helpers"
  [[ -x "$resources/browseokay" ]] || die "staged browseokay is not executable"
  [[ -x "$resources/node" ]] || die "staged node symlink missing under Resources"
  "$helpers/node" --version >/dev/null
  # JS syntax gate (the tests above already exercised the runtime; this catches
  # a partially copied/stale module set).
  for mjs in "$resources"/*.mjs; do
    "$resources/node" --check "$mjs" || die "syntax check failed: $mjs"
  done
  "$resources/node" --input-type=module --check <"$resources/index.js" ||
    die "SDK index.js failed to parse"
  # Run both entry points exactly as an agent would, from a neutral directory
  # and with the dev overrides removed, so resolution must use the payload.
  tmp="$(mktemp -d "${TMPDIR:-/tmp}/browseokay-stage-run.XXXXXX")"
  for launcher in "$helpers/browseokay" "$resources/browseokay"; do
    (
      cd "$tmp"
      version_out="$(env -u BROWSEOKAY_SDK_PATH -u BROWSEOKAY_NODE "$launcher" --version)"
      case "$version_out" in
        browseokay\ *) ;;
        *) die "$launcher --version printed '$version_out'" ;;
      esac
      skill_out="$(env -u BROWSEOKAY_SDK_PATH -u BROWSEOKAY_NODE "$launcher" skill 2>&1 | head -n 3)"
      case "$skill_out" in
        *browseokay*) ;;
        *) die "$launcher skill did not resolve the bundled SDK: $skill_out" ;;
      esac
    )
  done
  (
    cd "$tmp"
    local sym_out
    ln -sfn "$helpers/browseokay" "$tmp/browseokay"
    sym_out="$(env -u BROWSEOKAY_SDK_PATH -u BROWSEOKAY_NODE "$tmp/browseokay" --version)"
    case "$sym_out" in
      browseokay\ *) ;;
      *) die "$tmp/browseokay (symlink) --version printed '$sym_out'" ;;
    esac
  )
  rm -rf "$tmp"
  log "staged runtime OK (node $("$helpers/node" --version), helper $("$resources/browseokay" --version | cut -d' ' -f2))"
}

main() {
  preflight

  log "workspace: $WORKSPACE"
  log "stage dir: $STAGE"
  log "SDK dist:  $SDK_DIST"

  NODE_BIN="$(pick_node)"
  NODE_VERSION="$("$NODE_BIN" --version)"
  NODE_MAJOR="$(node_major "$NODE_BIN")"
  log "node: $NODE_VERSION ($NODE_BIN)"
  if [[ "$NODE_MAJOR" != "22" && "$NODE_MAJOR" != "24" ]]; then
    warn "non-LTS Node.js $NODE_VERSION will be bundled (internal testing only)"
  fi
  check_node_portability "$NODE_BIN"
  run_helper_tests "$NODE_BIN"

  rm -rf "$BUILD_DIR"
  mkdir -p "$BUILD_DIR/Contents/Helpers/browseokay-agent"
  mkdir -p "$BUILD_DIR/Contents/Resources/browseokay-agent"
  local helpers="$BUILD_DIR/Contents/Helpers/browseokay-agent"
  local resources="$BUILD_DIR/Contents/Resources/browseokay-agent"

  log "copying Node.js runtime (Contents/Helpers/browseokay-agent/node)"
  stage_node "$NODE_BIN" "$helpers/node"
  log "copying helper launcher/modules (real files in Resources, symlinks in Helpers)"
  stage_helper "$helpers" "$resources"
  log "copying ego-browser SDK payload"
  stage_sdk "$resources"
  log "copying DeepSeek Harness launcher templates (excluding node_modules)"
  stage_harness_templates "$resources"
  log "writing manifest.json"
  local node_signer node_team
  node_signer="$(codesign -dv --verbose=4 "$NODE_BIN" 2>&1 | sed -n 's/^Authority=//p' | head -n 1)"
  node_team="$(codesign -dv "$NODE_BIN" 2>&1 | sed -n 's/^TeamIdentifier=//p' | head -n 1)"
  if [[ "$node_signer" == *"Developer ID Application: Node.js Foundation"* ]]; then
    log "node provenance: $node_signer (team $node_team)"
  else
    warn "node binary signer is not the Node.js Foundation: '${node_signer:-<unsigned>}'"
  fi
  write_manifest "$helpers" "$resources" "$NODE_BIN" "$node_signer" "$node_team"

  verify_stage "$helpers" "$resources"

  # Publish atomically, then mark the payload directories dirty so ninja
  # re-copies them: bundle_data copies each staging *directory* as one ninja
  # input, so touching the directory is what makes a rebuild pick up new files.
  mkdir -p "$STAGE_PARENT"
  rm -rf "$STAGE"
  mv "$BUILD_DIR" "$STAGE"
  touch "$STAGE/Contents/Helpers/browseokay-agent" "$STAGE/Contents/Resources/browseokay-agent"
  xattr -cr "$STAGE" 2>/dev/null || true

  local helper_size resource_size
  helper_size="$(du -sh "$STAGE/Contents/Helpers/browseokay-agent" | awk '{print $1}')"
  resource_size="$(du -sh "$STAGE/Contents/Resources/browseokay-agent" | awk '{print $1}')"
  log "staged: $STAGE"
  log "  Contents/Helpers/browseokay-agent    $helper_size (node + symlinks)"
  log "  Contents/Resources/browseokay-agent  $resource_size (launcher, modules, SDK)"
  log "done. chrome/BUILD.gn bundles this directory tree with bundle_data."
}

main "$@"
