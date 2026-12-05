#!/bin/bash
# Copyright 2026 okayok.ai
#
# sign-appcast.sh — write appcast.xml for one Dist release.
#
# Sparkle's sign_update signs the zip (the update archive), not the XML.
# The signature is sparkle:edSignature on <enclosure>. This machine does not
# have Sparkle's sign_update on PATH, so the signature is Ed25519 (RFC 8032)
# over the zip bytes, which is what sign_update --ed-key-file produces for a
# 32-byte seed.
#
# The private key stays outside this repository. Point
# BROWSEOKAY_SPARKLE_PRIVATE_KEY at a file whose contents are the base64
# seed (apps/browseokay/sparkle_ed25519_private.key in the keys repo).
# If that file is missing, this script exits non-zero and does not write
# an appcast. It does not invent a signature.
#
# Usage:
#   BROWSEOKAY_SPARKLE_PRIVATE_KEY=/path/to/key \
#     scripts/sign-appcast.sh --zip <zip> --dmg <dmg> --version <ver> --out <appcast.xml>
#   scripts/sign-appcast.sh --self-test

set -euo pipefail

# Public half of the Browseokay Sparkle key. Safe to keep here; the private
# seed is not. A release key that derives a different public key is refused.
EXPECTED_PUBLIC="uaOK2wO95KYlXTiE+3ZD/tlViMnPGdm3OnDCpB0nvQc="
REPO="okayok-ai/browseokay-app"

ZIP=""
DMG=""
VERSION=""
OUT=""
SELF_TEST=0

log() { printf '[sign-appcast] %s\n' "$*"; }
die() { printf '[sign-appcast] ERROR: %s\n' "$*" >&2; exit 1; }

usage() {
  cat >&2 <<'U'
Usage: scripts/sign-appcast.sh --zip <zip> --dmg <dmg> --version <ver> --out <appcast.xml>
       scripts/sign-appcast.sh --self-test

BROWSEOKAY_SPARKLE_PRIVATE_KEY must be a file containing the base64 Ed25519
seed. When it is unset or missing, the script exits 1 and writes nothing.
U
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --zip) ZIP="$2"; shift 2 ;;
    --dmg) DMG="$2"; shift 2 ;;
    --version) VERSION="$2"; shift 2 ;;
    --out) OUT="$2"; shift 2 ;;
    --self-test) SELF_TEST=1; shift ;;
    -h|--help) usage; exit 0 ;;
    *) die "unknown argument: $1 (see --help)" ;;
  esac
done

# Print the base64 public key, or the base64 signature, of a seed file.
# mode is "public" or "sign". The second path is the file to sign.
sparkle_ed25519() {
  python3 - "$1" "$2" "$3" <<'PY'
import base64, pathlib, subprocess, sys, tempfile, os

mode, key_path, target = sys.argv[1], sys.argv[2], sys.argv[3]
raw = pathlib.Path(key_path).read_text().strip()
try:
    seed = base64.b64decode(raw, validate=True)
except Exception:
    sys.stderr.write("sparkle private key is not a single base64 value\n")
    sys.exit(1)
if len(seed) != 32:
    sys.stderr.write(
        "sparkle private key decoded to %d bytes; expected a 32-byte seed\n" % len(seed)
    )
    sys.exit(1)

prefix = bytes.fromhex("302e020100300506032b657004220420")
fd, der_path = tempfile.mkstemp(prefix="browseokay-sparkle-", suffix=".der")
os.close(fd)
os.chmod(der_path, 0o600)
try:
    pathlib.Path(der_path).write_bytes(prefix + seed)
    spki = subprocess.check_output(
        ["openssl", "pkey", "-inform", "DER", "-in", der_path, "-pubout", "-outform", "DER"]
    )
    public = base64.b64encode(spki[-32:]).decode("ascii")
    if mode == "public":
        sys.stdout.write(public)
    elif mode == "sign":
        sig = subprocess.check_output(
            [
                "openssl", "pkeyutl", "-sign",
                "-inkey", der_path, "-keyform", "DER",
                "-rawin", "-in", target,
            ]
        )
        if len(sig) != 64:
            sys.stderr.write("ed25519 signature was %d bytes, expected 64\n" % len(sig))
            sys.exit(1)
        sys.stdout.write(base64.b64encode(sig).decode("ascii"))
    else:
        sys.stderr.write("unknown mode\n")
        sys.exit(1)
finally:
    try:
        os.remove(der_path)
    except OSError:
        pass
PY
}

self_test() {
  # RFC 8032 test vector 1. Confirms the DER wrap and openssl match Sparkle.
  local work seed_file empty sig public
  work="$(mktemp -d "${TMPDIR:-/tmp}/browseokay-sparkle-test.XXXXXX")"
  seed_file="$work/seed"
  empty="$work/empty"
  # RFC 8032 test vector 1, 32-byte seed.
  python3 -c 'import base64,sys; open(sys.argv[1],"w").write(base64.b64encode(bytes.fromhex("9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60")).decode())' "$seed_file"
  : >"$empty"
  public="$(sparkle_ed25519 public "$seed_file" "$empty")"
  sig="$(sparkle_ed25519 sign "$seed_file" "$empty")"
  rm -rf "$work"
  # RFC 8032 test 1 public key and empty-message signature.
  expected_public="$(python3 -c 'import base64; print(base64.b64encode(bytes.fromhex("d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a")).decode())')"
  [[ "$public" == "$expected_public" ]] || die "self-test public key mismatch"
  [[ "$sig" == "5VZDAMNgrHKQhuLMgG6CioSHfx645dl02HPgZSJJAVVfuIIVkKM7rMYeOXAc+bRr0lv18FlbviRlUUFDjnoQCw==" ]] ||
    die "self-test signature mismatch"
  log "self-test ok"
}

if [[ "$SELF_TEST" == "1" ]]; then
  self_test
  exit 0
fi

[[ -n "$ZIP" && -n "$DMG" && -n "$VERSION" && -n "$OUT" ]] || die "--zip, --dmg, --version, and --out are required"
if [[ -z "${BROWSEOKAY_SPARKLE_PRIVATE_KEY:-}" || ! -f "$BROWSEOKAY_SPARKLE_PRIVATE_KEY" ]]; then
  die "Sparkle ed25519 private key is not available (set BROWSEOKAY_SPARKLE_PRIVATE_KEY). Refusing to write an unsigned appcast."
fi
[[ "$VERSION" =~ ^[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+$ ]] || die "version must be four dot-separated numbers"
[[ -f "$ZIP" ]] || die "zip not found: $ZIP"
[[ -f "$DMG" ]] || die "dmg not found: $DMG"
[[ "$(basename "$ZIP")" == "Browseokay-${VERSION}-mac.zip" ]] ||
  die "zip must be named Browseokay-${VERSION}-mac.zip"
[[ "$(basename "$DMG")" == "Browseokay-${VERSION}.dmg" ]] ||
  die "dmg must be named Browseokay-${VERSION}.dmg"

public="$(sparkle_ed25519 public "$BROWSEOKAY_SPARKLE_PRIVATE_KEY" "$ZIP")"
[[ "$public" == "$EXPECTED_PUBLIC" ]] ||
  die "Sparkle private key does not match Browseokay's public key. Refusing to write an appcast."

signature="$(sparkle_ed25519 sign "$BROWSEOKAY_SPARKLE_PRIVATE_KEY" "$ZIP")"
[[ "$signature" =~ ^[A-Za-z0-9+/]+=*$ ]] || die "signature was not base64"
length="$(stat -f '%z' "$ZIP")"
[[ "$length" =~ ^[0-9]+$ && "$length" != "0" ]] || die "zip length is empty"

tag="v${VERSION}"
download="https://github.com/${REPO}/releases/download/${tag}"
dmg_url="${download}/Browseokay-${VERSION}.dmg"
zip_url="${download}/Browseokay-${VERSION}-mac.zip"
pub_date="$(date -u '+%a, %d %b %Y %H:%M:%S GMT')"

tmp="$(mktemp "${TMPDIR:-/tmp}/browseokay-appcast.XXXXXX")"
cat >"$tmp" <<EOF
<?xml version="1.0" encoding="utf-8"?>
<rss version="2.0" xmlns:sparkle="http://www.andymatuschak.org/xml-namespaces/sparkle">
  <channel>
    <title>Browseokay</title>
    <item>
      <title>${VERSION}</title>
      <pubDate>${pub_date}</pubDate>
      <sparkle:version>${VERSION}</sparkle:version>
      <sparkle:shortVersionString>${VERSION}</sparkle:shortVersionString>
      <link>${dmg_url}</link>
      <enclosure url="${zip_url}" sparkle:edSignature="${signature}" length="${length}" type="application/octet-stream"/>
    </item>
  </channel>
</rss>
EOF

grep -q "sparkle:version>${VERSION}<" "$tmp" || { rm -f "$tmp"; die "appcast is missing sparkle:version"; }
grep -q "sparkle:edSignature=\"${signature}\"" "$tmp" || { rm -f "$tmp"; die "appcast is missing edSignature"; }
mkdir -p "$(dirname "$OUT")"
mv "$tmp" "$OUT"
log "wrote $(basename "$OUT") for ${tag}"
