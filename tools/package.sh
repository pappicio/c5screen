#!/bin/sh
# Package build/linux/c5screen as the release asset the OpenCreator installer downloads:
# build/c5screen-mips.tar.gz, unpacking to c5screen/c5screen and c5screen/VERSION.
# Run tools/build-mipsel.sh first. VERSION defaults to `git describe`.
set -eu
HERE=$(cd "$(dirname "$0")/.." && pwd)
BIN=$HERE/build/linux/c5screen
[ -f "$BIN" ] || { echo "no $BIN: run tools/build-mipsel.sh first"; exit 1; }
[ "$(dd if="$BIN" bs=1 skip=1 count=3 2>/dev/null)" = ELF ] || { echo "$BIN is not ELF"; exit 1; }
VERSION=${VERSION:-$(git -C "$HERE" describe --tags --always --dirty)}
case $VERSION in *-dirty) echo "refusing to package a dirty tree ($VERSION)"; exit 1 ;; esac
STAGE=$HERE/build/package
rm -rf "$STAGE"
mkdir -p "$STAGE/c5screen"
cp "$BIN" "$STAGE/c5screen/c5screen"
chmod 755 "$STAGE/c5screen/c5screen"
printf '%s\n' "$VERSION" > "$STAGE/c5screen/VERSION"
OUT=$HERE/build/c5screen-mips.tar.gz
# Plain ustar, numeric root ownership: busybox tar on the printer unpacks it.
tar -C "$STAGE" --format ustar --uid 0 --gid 0 -czf "$OUT" c5screen 2>/dev/null ||
    tar -C "$STAGE" -czf "$OUT" c5screen
(cd "$HERE/build" && shasum -a 256 c5screen-mips.tar.gz > c5screen-mips.tar.gz.sha256)
echo "$OUT ($VERSION)"
cat "$OUT.sha256"
