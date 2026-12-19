"""Exercise launcher updates against a local Git remote, without Windows or a display."""
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import workshops as ws


class UpdateLauncher(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(prefix='OASIS test ')
        self.addCleanup(temp.cleanup)
        self.remote = Path(temp.name) / 'origin'
        self.remote.mkdir()
        self.root = self.remote.parent / 'OASIS-INTEGRATION'
        ws.git(self.remote, 'init', '-b', 'integration')
        ws.git(self.remote, 'config', 'user.name', 'Test')
        ws.git(self.remote, 'config', 'user.email', 'test@example.org')
        (self.remote / 'workshops.py').write_text('VERSION = 1\n')
        self.commit('import workshops')
        ws.git(self.remote, 'branch', 'team/multiplayer')
        ws.git(self.remote.parent, 'clone', '--single-branch', str(self.remote), str(self.root))
        mock = patch.object(ws, 'ROOT', self.root)
        mock.start()
        self.addCleanup(mock.stop)
        self.old = ws.git(self.root, 'rev-parse', 'HEAD')
        self.steps = []

    def commit(self, code):
        (self.remote / 'launcher.py').write_text(code + '\n')
        ws.git(self.remote, 'add', '.')
        ws.git(self.remote, 'commit', '-m', 'Launcher')

    def test_update_only_integration(self):
        self.commit('import workshops as ws')
        self.assertIn(ws.FLAT, ws.catalog())
        self.assertEqual(ws.launcher_lag(), 1)
        # A new commit after F5 must be fetched on click.
        self.commit('from workshops import VERSION')
        ws.update_launcher(self.steps.append)
        self.assertEqual(self.steps, ['Compile'])
        self.assertEqual(ws.git(self.root, 'rev-parse', 'HEAD'), ws.git(self.remote, 'rev-parse', 'HEAD'))
        self.assertEqual(ws.launcher_lag(), 0)
        self.assertEqual(ws.git(self.root, 'rev-parse', 'origin/team/multiplayer'), self.old)
        self.assertFalse((self.root.parent / 'OASIS-MULTIPLAYER').exists())
        for name in ('launcher', 'workshops'):
            self.assertTrue(list((self.root / '__pycache__').glob(name + '.*.pyc')))

    def test_invalid_update_preserves_checkout(self):
        self.commit('if broken')
        with self.assertRaisesRegex(RuntimeError, 'SyntaxError'):
            ws.update_launcher(self.steps.append)
        self.assertEqual(ws.git(self.root, 'rev-parse', 'HEAD'), self.old)

    def test_local_edits_preserved(self):
        self.commit('import workshops as ws')
        local = self.root / 'launcher.py'
        local.write_text('# local')
        with self.assertRaisesRegex(RuntimeError, 'Modifications locales'):
            ws.update_launcher(self.steps.append)
        self.assertEqual(local.read_text(), '# local')
        self.assertEqual(self.steps, [])


if __name__ == '__main__':
    unittest.main()
