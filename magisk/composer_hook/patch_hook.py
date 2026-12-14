import hashlib
import sys

NO_TRANSITION_SHA256 = "36abf91f8263eb0660e1582cb3824db58a8a94e24cd57bfe68fbba0a055ec542"

LOOKUP_TABLE = 0x1D1690
CAVE = 0x1E7E10

PROLOGUE = bytes.fromhex("fd7bbea9")
BRANCH_TO_CAVE = bytes.fromhex("e0590014")
CAVE_CODE = bytes.fromhex(
    "101700d0"  # adrp x16, 0x4c9000
    "10ca40f9"  # ldr  x16, [x16, #0x190]
    "500000b4"  # cbz  x16, 1e7e20
    "00021fd6"  # br   x16
    "fd7bbea9"  # stp  x29, x30, [sp, #-0x20]!
    "1ca6ff17"  # b    1d1694
)


def patch(data: bytes) -> bytes:
    if hashlib.sha256(data).hexdigest() != NO_TRANSITION_SHA256:
        raise ValueError("input is not the composer patched by magisk/a9_eink_composer")
    if data[LOOKUP_TABLE:LOOKUP_TABLE + 4] != PROLOGUE:
        raise ValueError("unexpected lookUpTable prologue")
    if any(data[CAVE:CAVE + len(CAVE_CODE)]):
        raise ValueError("code cave is not empty")
    out = bytearray(data)
    out[LOOKUP_TABLE:LOOKUP_TABLE + 4] = BRANCH_TO_CAVE
    out[CAVE:CAVE + len(CAVE_CODE)] = CAVE_CODE
    return bytes(out)


def main(src: str, dst: str) -> None:
    with open(src, "rb") as f:
        patched = patch(f.read())
    with open(dst, "wb") as f:
        f.write(patched)
    print(dst, hashlib.sha256(patched).hexdigest())


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
