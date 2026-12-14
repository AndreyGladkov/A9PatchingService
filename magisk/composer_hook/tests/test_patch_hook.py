import os
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import patch_hook  # noqa: E402

NO_TRANSITION = os.environ["A9_COMPOSER_NO_TRANSITION"]
NDK_BIN = os.path.expanduser("~/Library/Android/sdk/ndk/28.0.13004108/toolchains/llvm/prebuilt/darwin-x86_64/bin")


def assemble_expected(workdir):
    obj = os.path.join(workdir, "hook.o")
    image = os.path.join(workdir, "hook.bin")
    subprocess.run([os.path.join(NDK_BIN, "clang"), "--target=aarch64-linux-android30", "-c",
                    os.path.join(HERE, "hook_expected.s"), "-o", obj], check=True)
    subprocess.run([os.path.join(NDK_BIN, "ld.lld"), obj, "-o", image, "--oformat=binary",
                    "--section-start=.text=0x1d1690", "--defsym=slot=0x4c9190"], check=True)
    with open(image, "rb") as f:
        return f.read()


class PatchHookTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with open(NO_TRANSITION, "rb") as f:
            cls.original = f.read()
        cls.patched = patch_hook.patch(cls.original)
        with tempfile.TemporaryDirectory() as workdir:
            cls.expected = assemble_expected(workdir)

    def expected_at(self, address, size):
        offset = address - patch_hook.LOOKUP_TABLE
        return self.expected[offset:offset + size]

    def test_only_hook_site_and_cave_change(self):
        changed = [i for i, (a, b) in enumerate(zip(self.original, self.patched)) if a != b]
        self.assertTrue(all(patch_hook.LOOKUP_TABLE <= i < patch_hook.LOOKUP_TABLE + 4
                            or patch_hook.CAVE <= i < patch_hook.CAVE + 24 for i in changed))

    def test_hook_site_matches_assembler(self):
        site = patch_hook.LOOKUP_TABLE
        self.assertEqual(self.patched[site:site + 4], self.expected_at(site, 4))

    def test_cave_matches_assembler(self):
        cave = patch_hook.CAVE
        self.assertEqual(self.patched[cave:cave + 24], self.expected_at(cave, 24))

    def test_rejects_other_binaries(self):
        with self.assertRaises(ValueError):
            patch_hook.patch(self.patched)


if __name__ == "__main__":
    unittest.main()
