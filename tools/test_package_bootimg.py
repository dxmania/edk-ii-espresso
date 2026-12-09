import hashlib
import struct
import unittest

from package_bootimg import (
    BOOT_ARGS_OFFSET,
    FD_SIZE,
    FV_OFFSET,
    FV_SIGNATURE_OFFSET,
    STUB_SIZE,
    ZIMAGE_MAGIC,
    arm_adr_r3,
    arm_branch,
    build_boot_image,
    build_kernel,
    build_stub,
)

BOOT_ARGS = dict(
    base=0x80000000,
    kernel_offset=0x8000,
    ramdisk_offset=0x01000000,
    second_offset=0x00F00000,
    tags_offset=0x100,
    page_size=2048,
)


def fake_fd(first_fv_word=0xEB000010, size=FD_SIZE):
    fd = bytearray(b"\xff" * size)
    fd[FV_OFFSET:] = bytes([0x5A]) * (size - FV_OFFSET)
    struct.pack_into("<I", fd, FV_OFFSET, first_fv_word)
    fd[FV_OFFSET + FV_SIGNATURE_OFFSET : FV_OFFSET + FV_SIGNATURE_OFFSET + 4] = b"_FVH"
    return bytes(fd)


def word(data, offset):
    return struct.unpack_from("<I", data, offset)[0]


class ArmEncodingTests(unittest.TestCase):
    def test_branch_encodings(self):
        self.assertEqual(arm_branch(0x20, 0x40), 0xEA000006)
        self.assertEqual(arm_branch(0x48, 0x1000), 0xEA0003EC)
        self.assertEqual(arm_branch(0x10, 0x0), 0xEAFFFFFA)  # backwards

    def test_adr_encoding(self):
        self.assertEqual(arm_adr_r3(0x40, 0x80), 0xE28F3038)
        with self.assertRaises(ValueError):
            arm_adr_r3(0x40, 0x400)


class StubTests(unittest.TestCase):
    def test_zimage_header_and_code(self):
        stub = build_stub(FD_SIZE)
        self.assertEqual(len(stub), STUB_SIZE)
        self.assertEqual(word(stub, 0x00), 0xE1A00000)
        self.assertEqual(word(stub, 0x24), ZIMAGE_MAGIC)
        self.assertEqual(word(stub, 0x2C), FD_SIZE)
        self.assertEqual(word(stub, 0x40), 0xE28F3038)
        self.assertEqual(word(stub, 0x44), 0xE8830007)
        self.assertEqual(word(stub, 0x48), 0xEA0003EC)
        self.assertEqual(stub[BOOT_ARGS_OFFSET : BOOT_ARGS_OFFSET + 12], bytes(12))


class KernelTests(unittest.TestCase):
    def test_stub_replaces_blank_region_and_keeps_fv(self):
        fd = fake_fd()
        kernel = build_kernel(fd)
        self.assertEqual(len(kernel), FD_SIZE)
        self.assertEqual(kernel[:STUB_SIZE], build_stub(FD_SIZE))
        self.assertEqual(kernel[STUB_SIZE:], fd[STUB_SIZE:])

    def test_zimage_end_follows_fd_size(self):
        kernel = build_kernel(fake_fd(size=0x100000))
        self.assertEqual(len(kernel), 0x100000)
        self.assertEqual(word(kernel, 0x2C), 0x100000)

    def test_accepts_thumb_sec_branch(self):
        build_kernel(fake_fd(first_fv_word=0xFA000010))

    def test_rejects_wrong_size(self):
        for size in (0, STUB_SIZE, FD_SIZE + 4):
            with self.assertRaisesRegex(ValueError, "multiple of 0x1000"):
                build_kernel(b"\xff" * size)

    def test_rejects_non_blank_stub_region(self):
        fd = bytearray(fake_fd())
        fd[0] = 0
        with self.assertRaisesRegex(ValueError, "not blank"):
            build_kernel(bytes(fd))

    def test_rejects_missing_fv(self):
        fd = bytearray(fake_fd())
        fd[FV_OFFSET + FV_SIGNATURE_OFFSET] = 0
        with self.assertRaisesRegex(ValueError, "no firmware volume"):
            build_kernel(bytes(fd))

    def test_rejects_fv_without_reset_vector(self):
        with self.assertRaisesRegex(ValueError, "branch to SEC"):
            build_kernel(fake_fd(first_fv_word=0))


class BootImageTests(unittest.TestCase):
    def test_header_fields_and_layout(self):
        kernel = bytes(range(256)) * 9  # 2304 bytes but does needs padding
        ramdisk = b"rd"
        image = build_boot_image(kernel, ramdisk, cmdline="console=ttyO2", **BOOT_ARGS)

        fields = struct.unpack_from("<8s10I16s512s32s", image, 0)
        self.assertEqual(fields[0], b"ANDROID!")
        self.assertEqual(fields[1:11], (
            len(kernel), 0x80008000,
            len(ramdisk), 0x81000000,
            0, 0x80F00000,
            0x80000100,
            2048, 0, 0,
        ))
        self.assertEqual(fields[12].rstrip(b"\0"), b"console=ttyO2")

        sha = hashlib.sha1()
        for blob in (kernel, ramdisk, b""):
            sha.update(blob)
            sha.update(struct.pack("<I", len(blob)))
        self.assertEqual(fields[13][:20], sha.digest())

        self.assertEqual(image[2048 : 2048 + len(kernel)], kernel)
        self.assertEqual(image[2048 * 3 : 2048 * 3 + 2], ramdisk)
        self.assertEqual(len(image), 2048 * 4)

    def test_rejects_bad_page_size(self):
        with self.assertRaisesRegex(ValueError, "page size"):
            build_boot_image(b"k", **{**BOOT_ARGS, "page_size": 1000})


if __name__ == "__main__":
    unittest.main()
