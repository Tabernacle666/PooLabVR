"""Launcher integration without a Windows window or a team checkout."""
import tempfile
import unittest
from pathlib import Path
from unittest.mock import Mock, patch
import launcher
import workshops as ws


class FairladyLaunch(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(prefix='OASIS studio ')
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
        self.source = root / 'fairlady'
        self.build = root / '.oasis-local/fairlady'
        (self.source / 'assets').mkdir(parents=True)
        (self.source / 'assets/gauge.png').write_bytes(b'asset')
        self.exe = self.build / 'Release/FairladyLab.exe'
        self.calls, self.messages = [], []
        for obj, name, value in ((ws, 'ROOT', root), (ws, 'fairlady_cmake', lambda: 'cmake'),
                                 (ws.subprocess, 'run', self.run_process)):
            mock = patch.object(obj, name, value)
            mock.start()
            self.addCleanup(mock.stop)

    def run_process(self, args, **options):
        self.calls.append(args)
        self.assertEqual(options['cwd'], self.build)
        if '--build' in args:
            (self.exe.parent / 'assets').mkdir(parents=True, exist_ok=True)
            self.exe.write_bytes(b'lab')
            (self.exe.parent / 'assets/gauge.png').write_bytes(b'asset')
        return Mock(returncode=0)

    def test_build_cache_and_changes(self):
        ws.run_fairlady(self.messages.append)
        self.assertEqual(self.messages, ['Compilation…', 'Ouvert'])
        self.assertIn('FairladyLab', self.calls[1])
        self.assertEqual(self.calls[-1], [str(self.exe), '--windowed'])
        ws.run_fairlady(self.messages.append)
        self.assertEqual(len(self.calls), 4)
        (self.source / 'Bank.cpp').write_bytes(b'changes')
        ws.run_fairlady(self.messages.append)
        self.assertEqual(len(self.calls), 7)

    def test_failed_rebuild_does_not_use_stale_exe(self):
        ws.run_fairlady(self.messages.append)
        (self.source / 'Bank.cpp').write_bytes(b'changes')
        with patch.object(ws.subprocess, 'run', return_value=Mock(returncode=1)) as run:
            with self.assertRaises(RuntimeError):
                ws.run_fairlady(self.messages.append)
            self.assertEqual(run.call_count, 1)
        self.assertFalse((self.build / 'sources.sha256').exists())

    def test_navigation(self):
        view = Mock(cursor='split', visible=['solo','split','fairlady','a','b','c','update'])
        launcher.Launcher.move(view, 1)
        self.assertEqual(view.cursor, 'fairlady')
        launcher.Launcher.move(view, 3)
        self.assertEqual(view.cursor, 'c')
        launcher.Launcher.move(view, -3)
        self.assertEqual(view.cursor, 'fairlady')
