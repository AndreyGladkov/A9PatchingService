    .text
hook_site:
    b    cave
    .org 0x1e7e10 - 0x1d1690
cave:
    adrp x16, slot
    ldr  x16, [x16, :lo12:slot]
    cbz  x16, orig
    br   x16
orig:
    stp  x29, x30, [sp, #-0x20]!
    b    hook_site + 4
