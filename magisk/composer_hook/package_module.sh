#!/bin/sh
# Usage: A9_COMPOSER_ORIGINAL=/path/to/vendor.qti.hardware.display.composer-service sh package_module.sh
# Builds the library and packs it with ../a9_eink_composer into out/a9_eink_composer-<version>.zip.
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
sh "$HERE/build.sh"
MODULE=$HERE/../a9_eink_composer
STAGE=$HERE/out/module
rm -rf "${STAGE:?}"
cp -R "$MODULE" "$STAGE"
mkdir -p "$STAGE/system/vendor/lib64"
cp "$HERE/out/libReadingModeEngine.so" "$STAGE/system/vendor/lib64/"
VERSION=$(sed -n 's/^version=//p' "$MODULE/module.prop")
ZIP=$HERE/out/a9_eink_composer-$VERSION.zip
rm -f "$ZIP"
(cd "$STAGE" && zip -qrX "$ZIP" . -x '.DS_Store' '*/.DS_Store')
shasum -a 256 "$ZIP"
