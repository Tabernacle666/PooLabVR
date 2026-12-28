"""Offline tests with real Z3 headers and digests, no network or CUDA."""
import hashlib
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import bake_world50 as bake
import world50_build as ui


def tile(lat, lon):
    payload = f'{lat},{lon}'.encode('ascii')
    digest = int.from_bytes(hashlib.sha256(payload).digest()[:8], 'little')
    return bake.record.pack(bake.magic, lat, lon, *bake.dimensions(lat),
                            0, bake.block, len(payload), digest) + payload


class Recovery(unittest.TestCase):
    def test_interrupted_write(self):
        with tempfile.TemporaryDirectory() as tmp:
            file = Path(tmp) / 'world50.z3.partial'
            initial = tile(-84, 111)
            following = tile(-84, 112)
            for i in range(1, len(following)):
                file.write_bytes(initial + following[:i])
                with file.open('a+b') as f:
                    self.assertEqual(list(bake.scan(f, bake.magic)), [(-84, 111)])
                    self.assertEqual(f.tell(), len(initial))
                    f.write(following)
                self.assertEqual(file.read_bytes(), initial + following)
            self.assertEqual({f.read_bytes() for f in file.parent.glob('world50.tail-*')},
                             {following[:i] for i in range(1, len(following))})

    def test_bad_digest_is_not_truncated(self):
        with tempfile.TemporaryDirectory() as tmp:
            file = Path(tmp) / 'world50.z3.partial'
            invalid = tile(1, 2)[:-1] + b'!'
            file.write_bytes(invalid)
            with file.open('a+b') as f, self.assertRaises(ValueError):
                bake.scan(f, bake.magic)
            self.assertEqual(file.read_bytes(), invalid)

    def test_only_missing_tiles_are_requested(self):
        with tempfile.TemporaryDirectory() as tmp:
            file = Path(tmp) / 'world50.z3.partial'
            first = tile(1, 2)
            file.write_bytes(first + tile(3, 4)[:10])
            with patch.object(bake, 'Sources') as sources, patch.object(bake, 'downloads') as downloads, \
                 patch.object(bake, 'pack', return_value=tile(3, 4)), patch.object(bake, 'report'):
                sources.return_value.session.return_value.get.return_value.text = (
                    'Copernicus_DSM_COG_10_N01_00_E002_00_DEM\nCopernicus_DSM_COG_10_N03_00_E004_00_DEM')
                downloads.return_value = iter([((3, 4), b'', 0)])
                bake.run(file, None)
                self.assertEqual(downloads.call_args.args[0], {(3, 4)})
            self.assertTrue(ui.complete(file))
            self.assertEqual(file.read_bytes()[:-bake.footer.size], first + tile(3, 4))

    def test_generation_change(self):
        with tempfile.TemporaryDirectory() as tmp:
            cache = Path(tmp)
            with patch.multiple(ui, cache=cache, part=cache/'part', dest=cache/'dest', pending=cache/'pending'):
                ui.dest.write_bytes(b'previous generation')
                ui.pending.touch()
                data = tile(1, 2)
                ui.part.write_bytes(data)
                with self.assertRaises(ValueError):
                    ui.finish(cache/'stage')
                self.assertTrue(ui.pending.exists())
                ui.part.write_bytes(data + bake.footer.pack(b'W50READY', 1, len(data)))
                with patch.object(ui.os, 'link', side_effect=OSError), self.assertRaises(OSError):
                    ui.finish(cache/'stage')
                self.assertEqual(ui.dest.read_bytes(), b'previous generation')
                self.assertTrue(ui.complete(ui.part))
                ui.finish(cache/'stage')
                self.assertEqual(next(cache.glob('world50.previous-*')).read_bytes(), b'previous generation')
                self.assertTrue(ui.complete(ui.dest))
                self.assertFalse(ui.pending.exists())
                self.assertEqual((cache/'stage/world50.path').read_text('utf8'), str(ui.dest.resolve()))


if __name__ == '__main__':
    unittest.main()
