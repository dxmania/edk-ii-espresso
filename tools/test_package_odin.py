import hashlib
import io
import tarfile
import unittest

from package_odin import append_md5, build_tar


class BuildTarTests(unittest.TestCase):
    def test_members_are_plain_root_owned_files(self):
        data = build_tar([("recovery.img", b"ANDROID!" + bytes(100))])
        with tarfile.open(fileobj=io.BytesIO(data)) as tar:
            (member,) = tar.getmembers()
            self.assertEqual(member.name, "recovery.img")
            self.assertEqual(member.size, 108)
            self.assertEqual((member.uid, member.gid), (0, 0))
            self.assertTrue(member.isfile())
            self.assertEqual(tar.extractfile(member).read()[:8], b"ANDROID!")

    def test_ustar_format(self):
        data = build_tar([("boot.img", b"x")])
        self.assertEqual(data[257:262], b"ustar")

    def test_md5_trailer(self):
        data = build_tar([("recovery.img", b"abc")])
        signed = append_md5(data, "espresso.tar")
        trailer = signed[len(data):]
        self.assertEqual(
            trailer, f"{hashlib.md5(data).hexdigest()}  espresso.tar\n".encode()
        )


if __name__ == "__main__":
    unittest.main()
