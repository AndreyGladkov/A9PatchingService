#!/bin/sh
# Usage: A9_COMPOSER_ORIGINAL=/path/to/vendor.qti.hardware.display.composer-service sh build.sh
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
. "$HERE/prepare_composer.sh"
NDK_BIN=${NDK_BIN:-$HOME/Library/Android/sdk/ndk/28.0.13004108/toolchains/llvm/prebuilt/darwin-x86_64/bin}

"$NDK_BIN/aarch64-linux-android30-clang" -std=c11 -O3 -Wall -Wextra -Werror -fPIC -shared \
    -fvisibility=hidden -Wl,-soname,libReadingModeEngine.so -Wl,--no-undefined \
    "$HERE/src/reading_mode_shim.c" "$HERE/src/hook_install.c" "$HERE/src/regional_clean.c" \
    "$HERE/src/clean_mask.c" "$HERE/src/clear_shadow.c" -llog -o "$OUT/libReadingModeEngine.so"
"$NDK_BIN/llvm-strip" --strip-unneeded "$OUT/libReadingModeEngine.so"
"$NDK_BIN/aarch64-linux-android30-clang" -std=c11 -O2 -Wall -Wextra -Werror \
    "$HERE/tools/a9_send.c" -o "$OUT/a9_send"
shasum -a 256 "$OUT/composer-service.regional-hook" "$OUT/libReadingModeEngine.so"
