# Verify the chromium_patches / chromium_files export protocol.
#
# The Chromium source tree is only READ with `git archive` / `git cat-file`;
# every write happens in a throw-away sparse repository under $TMPDIR. The
# repository's chromium/src checkout is never modified.
#
# Usage
#   scripts/verify-patches.sh                  static checks + deep checks when a
#                                              Chromium checkout is available
#   scripts/verify-patches.sh --static         static checks only (no Chromium
#                                              checkout needed; used by hosted CI)
#   scripts/verify-patches.sh --require-deep   fail when no Chromium checkout is
#                                              available (self-hosted CI)
#
# What runs
#   1. static: every *.patch declares the matching diff header, is not also
#      shipped as a chromium_files entry, and (as a warning) is listed by
#      chromium_patches/.features.yaml.
#   2. deep (needs CHROMIUM_SRC with BASE_COMMIT):
#        - export the patch target files from BASE_COMMIT into a fresh
#          sparse git repository in $TMPDIR and commit them;
#        - `git apply --check --3way` every patch (context/3-way preimages);
#        - apply every patch, then regenerate `git diff BASE -- <path>` and
#          compare with the exported patch. Only the `index <abbrev>..<abbrev>`
#          line is normalized, because git abbreviates object ids by repository
#          object count (a real checkout abbreviates to 10 chars, the sparse
#          repository to 7).
#
# Environment
#   CHROMIUM_SRC   Chromium checkout. Defaults to $ROOT/../chromium/src, then
#                  /Volumes/ZT2T/chromium/src.
#   BASE_COMMIT    Overrides the repository BASE_COMMIT file.
#
# Local usage examples
#   # Full verification against the build machine's Chromium checkout:
#   CHROMIUM_SRC=/Volumes/Data1/workspace/okayok/chromium/src \
#     scripts/verify-patches.sh
#
#   # Fast protocol-only check (no Chromium checkout, e.g. before pushing):
#   scripts/verify-patches.sh --static
#
#   # Machine where a deep run is mandatory:
#   scripts/verify-patches.sh --require-deep
#
# Exit codes: 0 pass, 1 verification failure, 2 usage error.
#
# What it does NOT verify
#   - that the patched tree compiles (gn/ninja); that is scripts/build's job and
#     needs the full checkout;
#   - that chromium_files/ contents match the current Chromium tree (run
#     scripts/extract-patches on a BASE checkout and diff the directories);
#   - the .features.yaml manifest completeness (reported as a warning only).
