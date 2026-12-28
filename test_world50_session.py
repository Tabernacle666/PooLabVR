"""Offline supervisor checks. No real checkout is compiled."""
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import world50_session as planet
import workshops as ws


class Owner(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.path = Path(tmp.name)
        self.state = ws.State(self.path, 'a'*40, 0, 'Compiler', head='a'*40)
        self.cache = planet.folder(self.path)
        self.cache.mkdir(parents=True)

    def test_pause_and_recovery(self):
        self.assertFalse(planet.interrupted(self.state))
        (self.cache/'world50.z3.partial').write_bytes(b'preserve')
        self.assertTrue(planet.interrupted(self.state))
        (self.cache/'pause.requested').touch()
        self.assertFalse(planet.interrupted(self.state))

    def test_one_writer(self):
        for name in ('writer.lock', 'tiles.lock', 'integration.lock'):
            with (self.cache/name).open('a+b') as lock:
                planet.lock_one(lock)
                self.assertTrue(planet.active(self.path))
            self.assertFalse(planet.active(self.path))

    def test_supervisor(self):
        def build(*args):
            self.assertTrue(planet.active(self.path))
            self.assertTrue(planet.interrupted(self.state))
        with patch.object(ws, 'validate'), patch.object(ws, 'execute', side_effect=build) as run:
            planet.execute(self.state)
            run.assert_called_once_with(planet.TEAM, self.state, False)
            self.assertFalse(planet.interrupted(self.state))
            self.assertFalse(planet.active(self.path))

    def test_legacy_unlink(self):
        (self.path/'tools').mkdir()
        (self.path/'tools/world50_build.py').write_text('legacy')
        archive = self.cache/'world50.z3.partial'
        archive.write_bytes(b'valid records')
        with patch.object(ws, 'validate'), patch.object(ws, 'execute', side_effect=lambda *_:archive.unlink()):
            planet.execute(self.state)
        self.assertEqual(archive.read_bytes(), b'valid records')
        self.assertTrue(planet.paused(self.path))


if __name__ == '__main__':
    unittest.main()
