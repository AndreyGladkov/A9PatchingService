# Sourced by build.sh and test.sh: the composer as the v5 a9_eink_composer module left it, and that
# composer with the lookUpTable trampoline, both in $OUT.
OUT=$HERE/out
mkdir -p "$OUT"
if ! command -v sha256sum >/dev/null 2>&1; then
    mkdir -p "$OUT/bin"
    printf '#!/bin/sh\nexec shasum -a 256 "$@"\n' > "$OUT/bin/sha256sum"
    chmod +x "$OUT/bin/sha256sum"
    PATH="$OUT/bin:$PATH"
fi
. "$HERE/../a9_eink_composer/patch_composer.sh"
NO_TRANSITION=$OUT/composer-service.no-transition
cp "${A9_COMPOSER_ORIGINAL:?set A9_COMPOSER_ORIGINAL to the stock composer}" "$NO_TRANSITION"
apply_no_transition_patch "$NO_TRANSITION"
python3 "$HERE/patch_hook.py" "$NO_TRANSITION" "$OUT/composer-service.regional-hook" >/dev/null
export A9_COMPOSER_NO_TRANSITION="$NO_TRANSITION"
