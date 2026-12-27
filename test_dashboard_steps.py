import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import Mock, patch

import launcher
import workshops as ws


class DashboardTest(unittest.TestCase):
    branch = 'team/planete'

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.path = Path(tmp.name)
        root = patch.object(ws, 'ROOT', self.path)
        root.start()
        self.addCleanup(root.stop)
        self.git('init', '-b', self.branch)
        self.git('config', 'user.name', 'Test')
        self.git('config', 'user.email', 'test@example.org')
        self.git('remote', 'add', 'origin', str(self.path))
        self.start = self.commit()

    def git(self, *args):
        return ws.git(self.path, *args)

    def commit(self):
        self.git('commit', '--allow-empty', '-m', 'step')
        return self.git('rev-parse', 'HEAD')

    def inspect(self, target):
        return ws.inspect(self.branch, self.path, target)

    def test_play_then_step(self):
        one, two, tip = self.commit(), self.commit(), self.commit()
        self.git('reset', '--hard', self.start)
        exe = ws.binary(self.path)
        exe.parent.mkdir(parents=True)
        exe.write_bytes(b'test')
        ws.identity(self.path).write_text(json.dumps(dict(revision=self.start, sha256=ws.digest(exe))))
        state = self.inspect(tip)
        self.assertEqual(state.action, 'Jouer')
        ws.validate(self.branch, state)
        with patch('workshops.subprocess.run', return_value=Mock(returncode=0)), patch.object(ws, 'validate'):
            ws.execute(self.branch, state, True)
        self.assertEqual(self.git('rev-parse', 'HEAD'), self.start)
        for lag, expected in enumerate((one, two, tip), 1):
            self.assertEqual((state.behind, state.next_commit), (4-lag, expected))
            ws.advance(self.branch, state)
            state = self.inspect(tip)
            self.assertEqual((state.head, state.action), (expected, 'Compiler'))
        self.assertEqual((state.behind, state.next_commit), (0, ''))

    def test_merge(self):
        self.git('checkout', '-b', 'other')
        self.git('commit', '--allow-empty', '-m', 'side')
        side = self.git('rev-parse', 'HEAD')
        self.git('checkout', self.branch)
        first = self.commit()
        self.git('merge', '--no-ff', 'other', '-m', 'merge')
        tip = self.git('rev-parse', 'HEAD')
        self.git('reset', '--hard', self.start)
        state = self.inspect(tip)
        self.assertEqual((state.behind, state.next_commit), (2, first))
        self.git('reset', '--hard', side)
        self.assertEqual(self.inspect(tip).next_commit, tip)
        with self.assertRaises(RuntimeError):
            ws.advance(self.branch, state)

    def test_divergence(self):
        tip = self.commit()
        self.git('reset', '--hard', self.start)
        self.git('commit', '--allow-empty', '-m', 'local')
        self.assertEqual(self.inspect(tip).action, 'Bloqué')

    def test_order(self):
        pages, _ = launcher.paginate({'team/a':None, 'team/b':None, self.branch:None},
                                    {'team/b'}, 2, {'team/b':10, self.branch:2})
        self.assertEqual(pages, [[self.branch, 'team/a'], ['team/b']])
