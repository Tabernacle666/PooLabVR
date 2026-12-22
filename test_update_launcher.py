"""Exercise launcher updates against a local Git remote, without Windows or a display."""
from pathlib import Path
import tempfile
import unittest
from unittest.mock import Mock, patch

import launcher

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
        ws.git(self.remote, 'branch', 'main')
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

    def test_main_uses_existing_creator_worktree_and_advances_it_only(self):
        creator = self.root.parent / 'OASIS-CREATEUR'
        ws.git(self.root, 'worktree', 'add', '-b', 'main', str(creator), self.old)
        ws.git(self.remote, 'switch', 'main')
        self.commit('import workshops as ws')
        path, target = ws.catalog()['main']
        self.assertEqual(path, creator)
        state = ws.inspect('main', path, target)
        self.assertEqual((state.action, state.behind), ('Pull', 1))
        ws.advance('main', state)
        self.assertEqual(ws.inspect('main', path, target).action, 'Compiler')
        self.assertEqual(ws.git(self.root, 'rev-parse', 'HEAD'), self.old)
        self.assertEqual(ws.git(self.root, 'branch', '--show-current'), 'integration')
        self.assertFalse((self.root.parent / 'OASIS-MAIN').exists())

    def test_main_installs_from_single_branch_launcher(self):
        catalog = ws.catalog()
        self.assertEqual(set(catalog), {'main', ws.FLAT})
        path, target = catalog['main']
        self.assertEqual(path.name, 'OASIS-MAIN')
        state = ws.inspect('main', path, target)
        self.assertEqual(state.action, 'Installer')
        ws.advance('main', state)
        self.assertEqual(ws.git(path, 'branch', '--show-current'), 'main')
        self.assertEqual(ws.inspect('main', path, target).action, 'Compiler')
        self.assertEqual(ws.catalog()['main'], (path, target))

    def test_main_pinned_after_both_usb_buttons_on_every_page(self):
        view = launcher.Launcher.__new__(launcher.Launcher)
        state = ws.State(self.root, self.old, 0, 'Compiler')
        teams = {f'team/test-{i}': state for i in range(25)}
        view.states = {ws.MAIN: state, ws.FLAT: state, **teams}
        view.buttons = {key: Mock() for key in ('update', 'fairlady', 'solo', 'split',
                        'quest', 'rubin', 'prev', 'next', 'refresh', 'quit', 'usb-log',
                        'museum', 'voxel', 'race-report', *view.states)}
        view.flat, view.settings = Mock(), Mock()
        view.busy, view.cursor, view.active, view.scanning = {}, 'solo', None, False
        view.material = view.profile = view.page = view.lag = 0
        view.quest_version = view.quest_label = ''
        for view.rows in (3, 5):
            view.page = 0
            view.draw()
            shown = []
            for view.page in range(view.last + 1):
                view.draw()
                self.assertEqual(view.visible[3:6], ['quest', 'rubin', 'main'])
                self.assertEqual(view.visible.count('main'), 1)
                self.assertEqual(view.buttons['main'].grid.call_args.kwargs['column'], 2)
                shown.extend(k for k in view.visible if k in teams)
            self.assertCountEqual(shown, teams.keys())
            view.cursor = 'fairlady'
            view.move(3)
            self.assertEqual(view.cursor, 'main')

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
