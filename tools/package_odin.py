#!/usr/bin/env python3
import argparse
import hashlib
import io
import tarfile
from pathlib import Path


def build_tar(members: list[tuple[str, bytes]]) -> bytes:
    buffer = io.BytesIO()
    with tarfile.open(fileobj=buffer, mode="w", format=tarfile.USTAR_FORMAT) as tar:
        for name, data in members:
            info = tarfile.TarInfo(name)
            info.size = len(data)
            info.mode = 0o644
            info.uid = info.gid = 0
            info.uname = info.gname = "root"
            info.mtime = 0
            tar.addfile(info, io.BytesIO(data))
    return buffer.getvalue()


def append_md5(tar_data: bytes, file_name: str) -> bytes:
    digest = hashlib.md5(tar_data).hexdigest()
    return tar_data + f"{digest}  {file_name}\n".encode("ascii")


def _member(spec: str) -> tuple[Path, str]:
    path, _, name = spec.partition(":")
    path = Path(path)
    return path, name or path.name


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Pack images into a tar that Odin can flash"
    )
    parser.add_argument("output", type=Path, help="destination .tar or .tar.md5")
    parser.add_argument(
        "images", nargs="+", metavar="FILE[:NAME]",
        help="image to pack, optionally renamed, e.g. boot.img:recovery.img",
    )
    parser.add_argument("--md5", action="store_true", help="append Odin's MD5 trailer")
    args = parser.parse_args()

    try:
        members = []
        for spec in args.images:
            path, name = _member(spec)
            if "/" in name or "\\" in name:
                parser.error(f"member name must be a plain file name: {name}")
            members.append((name, path.read_bytes()))

        data = build_tar(members)
        if args.md5:
            data = append_md5(data, args.output.name.removesuffix(".md5"))
        args.output.write_bytes(data)
    except OSError as error:
        parser.error(str(error))

    print(f"Wrote {args.output} ({', '.join(name for name, _ in members)})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
