# Sourced by customize.sh (Magisk busybox ash) and by the test (POSIX sh).

COMPOSER_ORIGINAL_SHA256=8c89557bf47b57b1687b9fbcc3e55bedbee175d20f80d14bc5317fcf893df5ed
COMPOSER_NO_TRANSITION_SHA256=36abf91f8263eb0660e1582cb3824db58a8a94e24cd57bfe68fbba0a055ec542
COMPOSER_PATCHED_SHA256=c74979dc4fb9a6d3e9ad68be1feb5b13f69937dc0043dac8030f2f934cc67ef8

composer_sha256() {
    sha256sum "$1" | cut -d ' ' -f 1
}

write_bytes() {
    printf "$2" | dd of="$1" bs=1 seek="$3" conv=notrunc 2>/dev/null
}

write_zero_byte() {
    dd if=/dev/zero of="$1" bs=1 seek="$2" count=1 conv=notrunc 2>/dev/null
}

# The composer runs a mode-transition wave whenever the low byte of epd_display_mode changes.
# 0x1a6620 is the b.ne that enters it; it now goes to 0x1e7e00 in the zero tail after .plt (mapped
# RX), which skips the transition when bit 0x800 is set and otherwise rejoins the original path:
#   1a6620: b.ne 1e7e00
#   1e7e00: tbnz w25, #11, 1e7e08
#   1e7e04: b    1a662c
#   1e7e08: b    1a6624
# Bytes are octal escapes and the zero byte at 0x1e7e01 is left as it is, because not every
# printf emits NUL.
apply_no_transition_patch() {
    write_bytes "$1" '\001\277\040\124' $((0x1a6620))
    write_bytes "$1" '\131' $((0x1e7e00))
    write_bytes "$1" '\130\067\012\372\376\027\007\372\376\027' $((0x1e7e02))
}

# lookUpTable (0x1d1690) turns pair buffers into panel frames. Its first instruction becomes a
# branch to 0x1e7e10, next in the same zero tail, which loads the function pointer that
# libReadingModeEngine.so stores at 0x4c9190 and jumps to it, or replays the displaced
# stp and rejoins lookUpTable while no library has set it:
#   1d1690: b    1e7e10
#   1e7e10: adrp x16, 4c9000
#   1e7e14: ldr  x16, [x16, #0x190]
#   1e7e18: cbz  x16, 1e7e20
#   1e7e1c: br   x16
#   1e7e20: stp  x29, x30, [sp, #-0x20]!
#   1e7e24: b    1d1694
apply_hook_patch() {
    write_bytes "$1" '\340\131' $((0x1d1690))
    write_zero_byte "$1" $((0x1d1692))
    write_bytes "$1" '\024' $((0x1d1693))
    write_bytes "$1" '\020\027' $((0x1e7e10))
    write_bytes "$1" '\320\020\312\100\371\120' $((0x1e7e13))
    write_bytes "$1" '\264' $((0x1e7e1b))
    write_bytes "$1" '\002\037\326\375\173\276\251\034\246\377\027' $((0x1e7e1d))
}

# Copies the composer from $1 to $2 and patches what it lacks: $1 can be the stock composer or one
# an earlier version of this module still mounts over /vendor. Fails on any other build.
patch_composer() {
    case "$(composer_sha256 "$1")" in
        "$COMPOSER_PATCHED_SHA256")
            cp "$1" "$2" || return 1
            ;;
        "$COMPOSER_NO_TRANSITION_SHA256")
            cp "$1" "$2" || return 1
            apply_hook_patch "$2"
            ;;
        "$COMPOSER_ORIGINAL_SHA256")
            cp "$1" "$2" || return 1
            apply_no_transition_patch "$2"
            apply_hook_patch "$2"
            ;;
        *)
            return 2
            ;;
    esac
    [ "$(composer_sha256 "$2")" = "$COMPOSER_PATCHED_SHA256" ] || return 3
}
