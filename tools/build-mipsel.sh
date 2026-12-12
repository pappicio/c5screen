#!/bin/sh
# Cross-build c5screen for the Creator 5 (static mipsel) in Docker. TOOLCHAIN=ingenic (default)
# uses Ingenic's MIPS r6.0.0 toolchain unpacked at TC_DIR (the ABI the printer runs);
# TOOLCHAIN=debian uses Debian's gcc-mipsel-linux-gnu. Output: build/linux/c5screen (stripped).
set -eu
HERE=$(cd "$(dirname "$0")/.." && pwd)
TOOLCHAIN=${TOOLCHAIN:-ingenic}
TC_DIR=${TC_DIR:-}
IMG=c5screen-build-$TOOLCHAIN
if [ "$TOOLCHAIN" = ingenic ]; then
    [ -n "$TC_DIR" ] && [ -d "$TC_DIR" ] || { echo "set TC_DIR to the unpacked Ingenic MIPS r6.0.0 toolchain (or TOOLCHAIN=debian)"; exit 1; }
    GCC=$(find "$TC_DIR" -type f \( -name '*-linux-gnu-gcc' -o -name '*-linux-gcc' \) | head -1)
    [ -n "$GCC" ] || { echo "no cross gcc in $TC_DIR"; exit 1; }
    rel=${GCC#$TC_DIR/}
    CC_IN=/tc/$rel
    STRIP_IN=$(echo "$CC_IN" | sed 's/gcc$/strip/')
    CFLAGS="-O2 -march=mips32r2"
    PKGS="make"
    MOUNT_TC="-v $TC_DIR:/tc:ro"
else
    CC_IN=mipsel-linux-gnu-gcc
    STRIP_IN=mipsel-linux-gnu-strip
    CFLAGS="-O2 -march=mips32r2"
    PKGS="make gcc-mipsel-linux-gnu libc6-dev-mipsel-cross"
    MOUNT_TC=""
fi
docker build --platform linux/amd64 -t "$IMG" - <<DOCKER
FROM debian:bookworm-slim
RUN apt-get update && apt-get install -y --no-install-recommends $PKGS git ca-certificates file binutils && rm -rf /var/lib/apt/lists/*
DOCKER
rm -rf "$HERE/build/linux"   # full rebuild, so the embedded version string is never stale
# The cross gcc finds as/ld through PATH, so put the toolchain bin dir first.
TC_BIN_IN=$(dirname "$CC_IN")
# shellcheck disable=SC2086
docker run --rm --platform linux/amd64 $MOUNT_TC -v "$HERE:/src" -w /src "$IMG" sh -c "
    export PATH=$TC_BIN_IN:\$PATH &&
    make -j\$(nproc) linux BUILD=build CC=$CC_IN LINUX_CFLAGS='$CFLAGS' VERSION=$(git -C "$HERE" describe --always --dirty) &&
    $STRIP_IN -s build/linux/c5screen"
file "$HERE/build/linux/c5screen"
ls -l "$HERE/build/linux/c5screen"
