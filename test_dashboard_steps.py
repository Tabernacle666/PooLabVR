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

    def packaged(self, revision, branch=None, **runtime):
        exe = ws.binary(self.path)
        ws.write_identity(self.path, dict(revision=revision, sha256=ws.digest(exe),
            launch=dict(branch=branch or self.branch, cwd='build/bin/Release', args=['--interactive']),
            runtime=runtime))

    def test_play_then_step(self):
        one, two, tip = self.commit(), self.commit(), self.commit()
        self.git('reset', '--hard', self.start)
        exe = ws.binary(self.path)
        exe.parent.mkdir(parents=True)
        exe.write_bytes(b'test')
        self.packaged(self.start)
        state = self.inspect(tip)
        self.assertEqual(state.action, 'Jouer')
        ws.validate(self.branch, state)
        with patch('workshops.subprocess.run', return_value=Mock(returncode=0)), patch.object(ws, 'git',side_effect=AssertionError):
            ws.execute(self.branch, state, True)
        self.assertEqual(self.git('rev-parse', 'HEAD'), self.start)
        for lag, expected in enumerate((one, two, tip), 1):
            self.assertEqual((state.behind, state.next_commit), (4-lag, expected))
            ws.advance(self.branch, state)
            state = self.inspect(tip)
            self.assertEqual((state.head, state.action, state.built), (expected, 'Jouer', self.start))
            self.assertTrue(state.needs_compile)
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

    def test_snapshot_only_queries_changed_history(self):
        tip = self.commit()
        self.git('reset', '--hard', self.start)
        paths = ws.local_heads()
        self.assertEqual(paths[self.branch], (self.path, self.start))
        refs = {self.branch: self.start}
        with patch.object(ws, 'git', wraps=ws.git) as calls:
            previous = ws.snapshot(refs, paths, {})
            self.assertEqual(calls.call_count, 0)
            refs[self.branch] = tip
            fresh = ws.snapshot(refs, paths, previous)
            self.assertEqual(fresh[self.branch].next_commit, tip)
            self.assertEqual(calls.call_count, 1)
            self.assertIs(ws.snapshot(refs, paths, fresh)[self.branch], fresh[self.branch])
            self.assertEqual(calls.call_count, 1)

    def test_preview_cannot_launch_an_invalid_binary(self):
        exe = ws.binary(self.path)
        exe.parent.mkdir(parents=True)
        exe.write_bytes(b'wrong')
        ws.identity(self.path).write_text(json.dumps(dict(revision=self.start, sha256='0'*64)))
        with patch.object(ws, 'digest', side_effect=AssertionError):
            state = ws.snapshot({self.branch:self.start}, ws.local_heads(), {})[self.branch]
        self.assertEqual(state.action, 'Jouer')
        with self.assertRaises(ws.InvalidBuild):
            ws.execute(self.branch, state, True)

    def test_refresh_and_click(self):
        from concurrent.futures import Future
        from queue import SimpleQueue
        one, two = self.commit(), self.commit()
        self.git('reset', '--hard', self.start)
        ui = launcher.Launcher.__new__(launcher.Launcher)
        ui.scanning = ui.closing = False
        ui.states, ui.busy, ui.targets, ui.failures = {}, {}, {}, {}
        ui.events, ui.touched = SimpleQueue(), set()
        ui.draw = ui.show_activity = ui.status = Mock()
        ui.quest_target = None
        jobs = []
        ui.submit = lambda work, done: jobs.append((work, done))

        def finish():
            work, done = jobs.pop(0)
            future = Future()
            future.set_result(work())
            while not ui.events.empty():
                callback, value = ui.events.get()
                callback(value)
            done(future)

        def during_fetch():
            publish, data = ui.events.get_nowait()
            publish(data)
            self.assertTrue(ui.scanning)
            state = ui.states[self.branch]
            self.assertEqual(state.next_commit, one)
            ui.touched.add(self.branch)
            ws.advance(self.branch, state)
            ui.states[self.branch] = self.inspect(one)

        with patch.object(ws, 'remote_refs', side_effect=[{self.branch:one}, {self.branch:two}]), \
             patch.object(ws, 'sync_refs', side_effect=during_fetch), patch.object(ws, 'launcher_lag', return_value=0):
            ui.refresh()
            finish()
            finish()
        result = ui.states[self.branch]
        self.assertEqual((result.head, result.next_commit, result.behind), (one, two, 1))

    def test_play_old_build_after_pull_then_compile(self):
        script = self.path / 'run.bat'
        script.write_text('old')
        self.git('add', script.name)
        old = self.commit()
        script.write_text('new')
        self.git('add', script.name)
        local = self.commit()
        tip = self.commit()
        self.git('reset','--hard',old)
        exe = ws.binary(self.path)
        exe.parent.mkdir(parents=True)
        exe.write_bytes(b'old binary')
        self.packaged(old)
        ws.advance(self.branch, self.inspect(tip))
        state = self.inspect(tip)
        self.assertEqual((state.built,state.head,state.next_commit),(old,local,tip))
        with patch.object(ws, 'git', side_effect=AssertionError), patch.object(
                ws.subprocess,'run',return_value=Mock(returncode=0)) as launch:
            ws.execute(self.branch,state,True)
            launch.assert_called_once()
            self.assertEqual(launch.call_args.args[0],[str(exe),'--interactive'])
            self.assertEqual(launch.call_args.kwargs['cwd'],exe.parent)
            self.assertEqual(launch.call_args.kwargs['env']['OASIS_SOURCE_REVISION'],old)
        self.assertEqual(self.git('rev-parse','HEAD'),local)
        self.assertEqual(script.read_text(),'new')
        with patch.object(ws,'validate'), patch.object(ws, 'stage_runtime', return_value={}), patch.object(ws.subprocess,'run',return_value=Mock(returncode=0)):
            ws.execute(self.branch,state,False)
        after = self.inspect(tip)
        self.assertEqual((after.built,after.head,after.next_commit),(local,local,tip))
        self.assertFalse(after.needs_compile)

    def test_staged_assets_survive_pulls(self):
        exe = ws.binary(self.path)
        exe.parent.mkdir(parents=True)
        exe.write_bytes(b'game')
        asset = exe.parent / 'model.glb'
        asset.write_bytes(b'original')
        next_rev, tip = self.commit(), self.commit()
        self.git('reset','--hard',self.start)
        self.packaged(self.start, OASIS_BIGRED_GLB=str(asset))
        for _ in range(2):
            ws.advance(self.branch,self.inspect(tip))
        state = self.inspect(tip)
        with patch.object(ws,'git',side_effect=AssertionError), patch.object(
                ws.subprocess,'run',return_value=Mock(returncode=0)) as launch:
            ws.execute(self.branch,state,True)
        env = launch.call_args.kwargs['env']
        self.assertEqual(Path(env['OASIS_BIGRED_GLB']).read_bytes(),b'original')
        self.assertEqual(env['OASIS_SOURCE_REVISION'],self.start)

    def test_flat_restart(self):
        exe = ws.binary(self.path)
        exe.parent.mkdir(parents=True)
        exe.write_bytes(b'flat')
        self.packaged(self.start,ws.FLAT,OASIS_COOP='1')
        state = self.inspect(self.start)
        with patch.object(ws,'git',side_effect=AssertionError), patch.object(
                ws,'flat_match',side_effect=[1003,0]) as match:
            ws.execute(ws.FLAT,state,True,1040)
        self.assertEqual(match.call_count,2)
        command, options = match.call_args.args[:2]
        self.assertEqual(command,[str(exe),'--interactive'])
        self.assertEqual(options['env']['OASIS_COOP'],'1')
        self.assertEqual(options['env']['OASIS_FLAT_CHOICE'],'1040')
        self.assertEqual(options['env']['OASIS_NEW_MATCH'],'1003')

    def test_old_build_without_manifest(self):
        model = self.path / 'build/vehicle-lab' / ('fourtrax-'+'b'*64) / 'trx300fw-1994.glb'
        model.parent.mkdir(parents=True)
        model.write_bytes(b'cached')
        exe = ws.binary(self.path)
        exe.parent.mkdir(parents=True)
        exe.write_bytes(b'game')
        ws.write_identity(self.path,dict(revision=self.start,sha256=ws.digest(exe)))
        state = self.inspect(self.start)
        record = dict(runtime={'OASIS_FOURTRAX_GLB':str(model)},
                      launch=dict(branch=self.branch,cwd='build/bin/Release',args=['--interactive']))
        with patch.object(ws,'stage_runtime',return_value=record) as stage, patch.object(
                ws.subprocess,'run',return_value=Mock(returncode=0)) as game:
            ws.execute(self.branch,state,True)
            ws.execute(self.branch,state,True)
        stage.assert_called_once()
        self.assertTrue(stage.call_args.kwargs['historical'])
        self.assertEqual(stage.call_args.args[2],self.start)
        self.assertEqual(game.call_args.kwargs['env']['OASIS_FOURTRAX_GLB'],str(model))

    def test_compile_records_packaged_resource_not_source(self):
        exe = ws.binary(self.path)
        exe.parent.mkdir(parents=True)
        exe.write_bytes(b'game')
        tools = self.path / 'tools'
        tools.mkdir()
        (self.path/'run.bat').write_text(r'powershell.exe -File "%~dp0tools\LaunchSession.ps1"')
        for name in ('LaunchSession.ps1','RunSession.ps1','CacheSession.ps1'):
            (tools / name).touch()
        asset = exe.parent / 'buildings/guitar.gltf'
        asset.parent.mkdir()
        asset.write_bytes(b'packaged')
        state = self.inspect(self.start)

        def run(command, **kwargs):
            if 'SESSION_OUTPUT' in kwargs['env']:
                Path(kwargs['env']['SESSION_OUTPUT']).write_text(json.dumps({
                    'cwd':str(exe.parent),'args':['--interactive'],'managed':False,
                    'runtime':{'OASIS_SOURCE_REVISION':self.start, 'OASIS_SESSION_MODE':'beta',
                               'OASIS_COOP_GUITAR':str(self.path / 'assets/buildings/guitar.gltf')}
                }),encoding='utf-8-sig')
            return Mock(returncode=0)

        with patch.object(ws,'validate'), patch.object(ws.subprocess,'run',side_effect=run):
            ws.execute(self.branch,state,False)
        saved = json.loads(ws.identity(self.path).read_text())
        self.assertEqual(saved['runtime']['OASIS_COOP_GUITAR'], str(asset))
