#!/bin/sh
# Usage: A9_COMPOSER_ORIGINAL=/path/to/vendor.qti.hardware.display.composer-service sh test.sh
# The Hisense binary is not in the repository: pull it from a phone with the stock vendor.
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
. "$HERE/prepare_composer.sh"

python3 -m unittest discover -s "$HERE/tests"
patch_composer "$A9_COMPOSER_ORIGINAL" "$OUT/composer-service.module"
cmp "$OUT/composer-service.module" "$OUT/composer-service.regional-hook"
echo "module patch matches patch_hook.py: ok"
cc -std=c11 -Wall -Wextra -Werror "$HERE/tests/hook_install_test.c" "$HERE/src/hook_install.c" -o "$OUT/hook_install_test"
"$OUT/hook_install_test" "$OUT/composer-service.regional-hook" "$NO_TRANSITION"
cc -std=c11 -O2 -Wall -Wextra -Werror "$HERE/tests/regional_clean_test.c" "$HERE/src/regional_clean.c" -o "$OUT/regional_clean_test"
"$OUT/regional_clean_test" "$NO_TRANSITION"
cc -std=c11 -O2 -Wall -Wextra -Werror "$HERE/tests/clean_mask_test.c" "$HERE/src/clean_mask.c" -o "$OUT/clean_mask_test"
"$OUT/clean_mask_test"
cc -std=c11 -O2 -Wall -Wextra -Werror "$HERE/tests/clear_shadow_test.c" "$HERE/src/clear_shadow.c" -o "$OUT/clear_shadow_test"
"$OUT/clear_shadow_test"
