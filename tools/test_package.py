"""Regression tests for the release packer. No VST3 or recordings are required."""
from contextlib import redirect_stdout
from io import StringIO
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
import zipfile

import package


class BundleTests(unittest.TestCase):
    def setUp(self):
        folder = TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.path = Path(folder.name) / 'test.zip'
        self.sources = {'README.txt': b'instructions', 'licenses/test.txt': b'license'}
        self.sidecar = self.path.with_suffix('.zip.sha256')

    def pack(self):
        with redirect_stdout(StringIO()):
            package.package(self.path.parent, self.path.name, self.sources)

    def test_contents_and_checksum_are_repeatable(self):
        (self.path.parent / 'unrelated.txt').write_bytes(b'unrelated')
        self.pack()
        original = self.path.read_bytes()
        with zipfile.ZipFile(self.path) as archive:
            self.assertEqual(archive.namelist(), sorted(self.sources))
        self.pack()
        self.assertEqual(original, self.path.read_bytes())
        self.assertEqual(self.sidecar.read_bytes(), package.checksum(self.path).encode('ascii'))

    def test_changed_zip(self):
        self.pack()
        with self.path.open('ab') as f:
            f.write(b'unexpected')
        with self.assertRaisesRegex(ValueError, 'SHA-256'):
            package.verify(self.path, self.sources)

    def test_extra_missing_or_changed_payload_even_with_updated_hash(self):
        for changed in ({**self.sources, 'extra.txt': b'extra'},
                        {'README.txt': b'instructions'},
                        {**self.sources, 'README.txt': b'changed'}):
            with self.subTest(entries=changed):
                with zipfile.ZipFile(self.path, 'w') as archive:
                    for name, data in changed.items():
                        archive.writestr(name, data)
                self.sidecar.write_bytes(package.checksum(self.path).encode('ascii'))
                with self.assertRaisesRegex(ValueError, 'ZIP'):
                    package.verify(self.path, self.sources)

    def test_reject_non_plugin(self):
        for data in (b'', b'ELF' + bytes(100), b'MZ' + bytes(100)):
            with self.assertRaises(ValueError):
                package.check_module(data)

    def test_release_tag(self):
        ver = package.version()
        for tag in (None, 'v' + ver):
            package.check_tag(tag, ver)
        for tag in ('', ver, 'v0.0.0', 'v' + ver + '-other', 'refs/tags/v' + ver):
            with self.subTest(tag=tag), self.assertRaisesRegex(ValueError, 'Tag'):
                package.check_tag(tag, ver)

    def test_checked_in_header_is_the_evaluated_release(self):
        package.check_model(package.ROOT / 'src/Network.h')

    def test_only_verified_model_is_accepted(self):
        path = self.path.parent / 'Network.h'
        with self.assertRaisesRegex(ValueError, 'coefficients'):
            package.check_model(path)
        path.write_bytes(b'test model')
        with patch.object(package, 'MODEL_SHA256', package.sha256(path.read_bytes()).hexdigest()):
            package.check_model(path)
            path.write_bytes(b'changed model')
            with self.assertRaisesRegex(ValueError, 'coefficients'):
                package.check_model(path)


if __name__ == '__main__':
    unittest.main()
