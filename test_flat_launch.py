"""Smoke tests for the Flat launcher using a child process, without DX12 or Tk."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

import workshops as ws


class FlatLaunch(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory(prefix='OASIS test ')
        self.addCleanup(tmp.cleanup)
        self.path = Path(tmp.name)
        (self.path / '.oasis-local').mkdir()
        self.log = self.path / 'multiplayer-run.bat.log'
        self.journal = self.path / '.oasis-local/basalt-latest.log'
        self.events = []

    def launch(self, script):
        command = [sys.executable, '-c', 'import time, pathlib\np = pathlib.Path(".oasis-local/basalt-latest.log")\n' + script]
        ws.run_flat(command, dict(cwd=self.path, stderr=subprocess.STDOUT),
                    self.path, self.log, self.events.append)

    def test_previous_game_does_not_count(self):
        self.journal.write_text('coop bootstrap=complete')
        with self.assertRaisesRegex(RuntimeError, 'avant la première image'):
            self.launch('print("stage only")')
        self.assertNotIn('bootstrap', self.log.read_text())
        self.assertFalse(self.events)

    def test_window_then_present(self):
        self.launch('p.write_text("coop window=42 visible=1 foreground=0 players=1\\n")\n'
                    'time.sleep(.55)\n'
                    'with p.open("a") as f: f.write("coop first_frame=presented\\n")\n'
                    'time.sleep(.55)')
        self.assertEqual(self.events, [('Chargement…', 42), ('En jeu', None)])
        self.assertIn('0x00000000', self.log.read_text())

    def test_error_is_visible(self):
        with self.assertRaisesRegex(RuntimeError, '0x00000005') as err:
            self.launch('p.write_text("coop startup=dx12\\nerreur=DXGI failure\\n")\nraise SystemExit(5)')
        self.assertIn('DXGI failure', str(err.exception))
        self.assertIn('erreur=DXGI failure', self.log.read_text())
        self.assertFalse(self.events)

    def test_window_without_present(self):
        with self.assertRaisesRegex(RuntimeError, 'avant la première image'):
            self.launch('p.write_text("coop window=42 visible=1 foreground=1 players=2\\n")')
        self.assertNotIn(('En jeu', None), self.events)

    def test_failure_after_present(self):
        with self.assertRaisesRegex(RuntimeError, '0x00000007'):
            self.launch('p.write_text("coop first_frame=presented\\n")\nraise SystemExit(7)')

    def test_legacy_game(self):
        self.launch('p.write_text("coop bootstrap=complete\\n")')
        self.assertIn('bootstrap=complete', self.log.read_text())


if __name__ == '__main__':
    unittest.main()
