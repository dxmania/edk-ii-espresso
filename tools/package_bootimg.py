#!/usr/bin/env python3
import argparse
import hashlib
import struct
from pathlib import Path


FD_SIZE = 0x200000
STUB_SIZE = 0x1000
FV_OFFSET = STUB_SIZE
FV_SIGNATURE_OFFSET = 0x28
BOOT_ARGS_OFFSET = 0x800
BOOT_ARGS_SIZE = 24

ZIMAGE_MAGIC = 0x016F2818
ZIMAGE_MAGIC_OFFSET = 0x24
ZIMAGE_END_OFFSET = 0x2C


def build_stub(stub_code: bytes, fd_size: int) -> bytes:
    if len(stub_code) > STUB_SIZE:
        raise ValueError(f"stub is {len(stub_code):#x} bytes; at most {STUB_SIZE:#x} fit")
    if len(stub_code) < BOOT_ARGS_OFFSET + BOOT_ARGS_SIZE:
        raise ValueError("stub does not reserve the boot-arguments area")
    (magic,) = struct.unpack_from("<I", stub_code, ZIMAGE_MAGIC_OFFSET)
    if magic != ZIMAGE_MAGIC:
        raise ValueError("stub has no zImage magic at 0x24; is it tools/bootstub/stub.bin?")
    if any(stub_code[BOOT_ARGS_OFFSET : BOOT_ARGS_OFFSET + BOOT_ARGS_SIZE]):
        raise ValueError("stub boot-arguments area is not zero")

    stub = bytearray(stub_code) + bytes(STUB_SIZE - len(stub_code))
    struct.pack_into("<I", stub, ZIMAGE_END_OFFSET, fd_size)
    return bytes(stub)


def is_arm_branch_to_sec(word: int) -> bool:
    return (word & 0xFF000000) == 0xEB000000 or (word & 0xFE000000) == 0xFA000000


def build_kernel(fd_image: bytes, stub_code: bytes) -> bytes:
    if len(fd_image) <= STUB_SIZE or len(fd_image) % 0x1000:
        raise ValueError(
            f"FD image size {len(fd_image):#x} must be a multiple of 0x1000 "
            f"larger than the {STUB_SIZE:#x}-byte stub"
        )
    if fd_image[:STUB_SIZE] != b"\xff" * STUB_SIZE:
        raise ValueError(
            f"FD bytes 0..{STUB_SIZE:#x} are not blank; does EspressoPkg.fdf "
            "still reserve the stub region?"
        )
    if fd_image[FV_OFFSET + FV_SIGNATURE_OFFSET : FV_OFFSET + FV_SIGNATURE_OFFSET + 4] != b"_FVH":
        raise ValueError(f"no firmware volume found at FD offset {FV_OFFSET:#x}")
    (first_word,) = struct.unpack_from("<I", fd_image, FV_OFFSET)
    if not is_arm_branch_to_sec(first_word):
        raise ValueError(
            f"FV does not start with a branch to SEC (found {first_word:#010x})"
        )

    return build_stub(stub_code, len(fd_image)) + fd_image[STUB_SIZE:]


def _pad(data: bytes, page_size: int) -> bytes:
    return data + bytes(-len(data) % page_size)


def build_boot_image(
    kernel: bytes,
    ramdisk: bytes = b"",
    *,
    base: int,
    kernel_offset: int,
    ramdisk_offset: int,
    second_offset: int,
    tags_offset: int,
    page_size: int,
    name: str = "",
    cmdline: str = "",
) -> bytes:
    if page_size not in (2048, 4096, 8192, 16384):
        raise ValueError(f"unsupported page size {page_size}")
    name_bytes = name.encode("ascii")
    cmdline_bytes = cmdline.encode("ascii")
    if len(name_bytes) >= 16:
        raise ValueError("board name must be shorter than 16 bytes")
    if len(cmdline_bytes) >= 512:
        raise ValueError("command line must be shorter than 512 bytes")

    second = b""
    sha = hashlib.sha1()
    for blob in (kernel, ramdisk, second):
        sha.update(blob)
        sha.update(struct.pack("<I", len(blob)))

    header = struct.pack(
        "<8s10I16s512s32s1024s",
        b"ANDROID!",
        len(kernel),
        (base + kernel_offset) & 0xFFFFFFFF,
        len(ramdisk),
        (base + ramdisk_offset) & 0xFFFFFFFF,
        len(second),
        (base + second_offset) & 0xFFFFFFFF,
        (base + tags_offset) & 0xFFFFFFFF,
        page_size,
        0,
        0,
        name_bytes,
        cmdline_bytes,
        sha.digest(),
        b"",
    )
    return _pad(header, page_size) + _pad(kernel, page_size) + _pad(ramdisk, page_size)


def _int(value: str) -> int:
    return int(value, 0)


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Wrap the Espresso FD in an Android boot.img that SBoot will start. "
        "SBoot ignores the header's kernel address; the stub relocates the image."
    )
    parser.add_argument("fd_image", type=Path, help="ESPRESSO_EFI.fd from the build")
    parser.add_argument("output", type=Path, help="destination boot.img")
    parser.add_argument(
        "--stub", type=Path, required=True,
        help="assembled tools/bootstub/stub.S (raw binary)",
    )
    parser.add_argument("--ramdisk", type=Path, help="optional ramdisk (default: none)")
    parser.add_argument("--base", type=_int, default=0x80000000)
    parser.add_argument("--kernel-offset", type=_int, default=0x00008000)
    parser.add_argument("--ramdisk-offset", type=_int, default=0x01000000)
    parser.add_argument("--second-offset", type=_int, default=0x00F00000)
    parser.add_argument("--tags-offset", type=_int, default=0x00000100)
    parser.add_argument("--pagesize", type=_int, default=2048)
    parser.add_argument("--board", default="", help="boot.img board name")
    parser.add_argument("--cmdline", default="")
    parser.add_argument("--force", action="store_true", help="replace an existing output file")
    args = parser.parse_args()

    try:
        inputs = {args.fd_image.resolve()}
        if args.ramdisk:
            inputs.add(args.ramdisk.resolve())
        if args.output.resolve() in inputs:
            parser.error("output must not overwrite an input file")

        kernel = build_kernel(args.fd_image.read_bytes(), args.stub.read_bytes())
        ramdisk = args.ramdisk.read_bytes() if args.ramdisk else b""
        image = build_boot_image(
            kernel,
            ramdisk,
            base=args.base,
            kernel_offset=args.kernel_offset,
            ramdisk_offset=args.ramdisk_offset,
            second_offset=args.second_offset,
            tags_offset=args.tags_offset,
            page_size=args.pagesize,
            name=args.board,
            cmdline=args.cmdline,
        )
        with args.output.open("wb" if args.force else "xb") as output_file:
            output_file.write(image)
    except (OSError, ValueError) as error:
        parser.error(str(error))

    print(f"Wrote {len(image):#x} bytes to {args.output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
