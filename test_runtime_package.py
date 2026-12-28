"""Regression tests for packaged sessions. No headset or game is required."""
import json
import os
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import Mock, patch

import runtime_package as rp
import workshops as ws


class Sessions(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory(prefix='OASIS build ')
        self.addCleanup(tmp.cleanup)
        self.path = Path(tmp.name)
        self.exe = ws.binary(self.path)
        self.exe.parent.mkdir(parents=True)
        self.exe.write_bytes(b'compiled')
        self.log = self.path/'run.log'
        self.sha = 'b'*40
        self.state = ws.State(self.path,'d'*40,0,'Jouer',head='d'*40,built=self.sha)
        self.meta = dict(revision=self.sha,sha256=ws.digest(self.exe))

    def test_native_arguments_and_save_paths(self):
        for branch, args, cwd in [('team/torque',['strategie'],'build/bin'),
                                  ('team/vulkan',[],'.'),('team/quest3s',[],'.')]:
            with self.subTest(branch=branch), patch.object(ws.subprocess,'run',return_value=Mock(returncode=0)) as game:
                ws.write_identity(self.path,self.meta)
                ws.play(branch,self.state,None,None,self.log)
                game.assert_called_once()
                self.assertEqual(game.call_args.args[0],[str(self.exe),*args])
                self.assertEqual(game.call_args.kwargs['cwd'],self.path/cwd)
                self.assertNotIn('OASIS_SESSION_MODE',game.call_args.kwargs['env'])

    def test_direct_launch_is_the_compiled_environment(self):
        model = self.exe.parent/'coin.gltf'
        model.write_text('corner')
        cases = {
            'faune':dict(OASIS_SWENI='1',OASIS_KENO='chantier'),
            'vegetation':dict(OASIS_VEGETATION_PLANET='1',OASIS_VEGETATION_PARK='0'),
            'urbanisme-ilot':dict(OASIS_SIDEWALK_CORNER=str(model)),
            'culture-1994':dict(OASIS_CULTURE_LAB='1',OASIS_LIBRARY_PRINT=str(model)),
            'objets-1994':dict(OASIS_ATELIER=str(model.parent)),
            'marine':dict(OASIS_KENO='marine'), 'aventure':dict(OASIS_KENO='aventure'),
            'mm2':dict(OASIS_KENO='plage'), 'capacites':dict(OASIS_KENO='route'),
            'planete-visites':dict(OASIS_CUSTOM_PARAMETER='from old build')}
        for name, settings in cases.items():
            branch='team/'+name
            launch=dict(branch=branch,cwd='build/bin/Release',args=['--interactive'])
            ws.write_identity(self.path,dict(self.meta,launch=launch,runtime=settings))
            with self.subTest(name=name), patch.dict(ws.ENV,OASIS_BISONS='100',OASIS_SOIL_SLEEP_MM='10',
                    OASIS_CUSTOM_PARAMETER='new',OASIS_COOP='1',OASIS_EARTH_LEGACY='1'), patch.object(
                    ws.subprocess,'run',return_value=Mock(returncode=0)) as game:
                ws.play(branch,self.state,None,None,self.log)
                game.assert_called_once()
                env=game.call_args.kwargs['env']
                self.assertEqual({k:v for k,v in env.items() if k.startswith('OASIS_')},
                                 dict(settings,OASIS_SOURCE_REVISION=self.sha))
        model.unlink()
        ws.write_identity(self.path,dict(self.meta,launch=launch,runtime=cases['urbanisme-ilot']))
        with self.assertRaises(ws.InvalidBuild):
            ws.play(branch,self.state,None,None,self.log)

    def test_lara_and_worker_are_not_read_from_checkout_during_play(self):
        for name in ('social','hair01','hair02','hair03'):
            branch='team/'+name
            inputs=rp.Inputs(self.path,self.sha,False)
            script="""$env:OASIS_LARA_BIN=Join-Path $Repo 'art/social/Lara20.bin'
$env:OASIS_SOCIAL_ASSETS=Join-Path $Repo 'assets/packs/oasis_mg2_v1/geometry'
$worker=Join-Path $PSScriptRoot 'textile22.py'
"""
            (self.exe.parent/'packs/oasis_mg2_v1/geometry').mkdir(parents=True,exist_ok=True)
            with patch.object(inputs,'read',side_effect=lambda n:script.encode() if n.endswith('.ps1') else b'old'):
                inputs.social(self.exe.parent)
            runner=inputs.tools/'social/RunSocial.ps1'
            self.assertIn("Join-Path $Bin 'packs/",runner.read_text(encoding='utf-8-sig'))
            self.assertEqual((inputs.root/'art/social/Lara20.bin').read_bytes(),b'old')
            self.assertEqual((runner.parent/'textile22.py').read_bytes(),b'old')
            launch=dict(branch=branch,cwd='build/bin/Release',args=['--interactive'],social=True)
            ws.write_identity(self.path,dict(self.meta,launch=launch,runtime={'OASIS_SESSION_MODE':'social'}))
            with self.subTest(name=name), patch.object(ws.subprocess,'run',return_value=Mock(returncode=0)) as game:
                ws.play(branch,self.state,None,None,self.log)
                self.assertIn(str(runner),game.call_args.args[0])
                self.assertEqual(game.call_args.kwargs['env']['OASIS_SESSION_MODE'],'social')

    def test_migration_reads_only_the_compiled_blob(self):
        p=self.path
        ws.git(p,'init','-b','team/faune')
        ws.git(p,'config','user.name','Test')
        ws.git(p,'config','user.email','test@example.org')
        folder=p/'patches'
        folder.mkdir()
        resource=folder/'Municipal-1992.zip'
        for data in (b'original',b'changed',b'newer'):
            resource.write_bytes(data)
            ws.git(p,'add','patches')
            ws.git(p,'commit','-m',data.decode())
        rev=ws.git(p,'rev-parse','HEAD~2')
        with patch.dict(os.environ,SESSION_REPO=str(p),OASIS_SOURCE_REVISION=rev):
            model=rp.materialize(p,'patches/Municipal-1992.zip',None)
        self.assertEqual(model.read_bytes(),b'original')
        self.assertEqual(resource.read_bytes(),b'newer')
        self.assertEqual(ws.git(p,'rev-parse','HEAD~2'),rev)

    def test_old_faune_index_after_three_real_pulls(self):
        p=self.path
        branch='team/faune'
        ws.git(p,'init','-b',branch)
        ws.git(p,'config','user.name','Test')
        ws.git(p,'config','user.email','test@example.org')
        ws.git(p,'remote','add','origin',str(p))
        tools=p/'tools'
        tools.mkdir()
        (tools/'CacheSession.ps1').touch()
        (tools/'LaunchSession.ps1').write_text("$env:OASIS_KENO = 'chantier'")
        (tools/'RunSession.ps1').write_text("""param([string]$Mode)
    if ($env:OASIS_SOURCE_DIRTY -ne '0') { throw 'changed' }
    $env:OASIS_SESSION_MODE = $Mode
    if ($Mode -in @('target','beta')) {
""")
        script=p/'run.bat'
        script.write_text('set "OASIS_SWENI=1"\n'+r'powershell.exe -File "%~dp0tools\LaunchSession.ps1"')
        ws.git(p,'add','tools','run.bat')
        ws.git(p,'commit','-m','Savanna')
        old=ws.git(p,'rev-parse','HEAD')
        for n in range(3):
            script.write_text('other launch '+str(n))
            ws.git(p,'commit','-am','advance')
        tip=ws.git(p,'rev-parse','HEAD')
        ws.git(p,'reset','--hard',old)
        asset=self.exe.parent/'municipal.glb'
        asset.write_bytes(b'original')
        ws.write_identity(p,dict(self.meta,revision=old,
                          runtime={'OASIS_KENO':'chantier','OASIS_MUNICIPAL_GLB':str(asset)}))
        with patch.object(ws,'ROOT',p):
            for _ in range(3):
                ws.advance(branch,ws.inspect(branch,p,tip))
            state=ws.inspect(branch,p,tip)
        original=ws.subprocess.run
        calls=[]
        def run(command,**kwargs):
            if command[0]=='git':
                self.assertEqual(command[1:3],['cat-file','blob'])
                self.assertTrue(command[3].startswith(old+':'))
                return original(command,**kwargs)
            if command[0]==str(self.exe):
                calls.append(kwargs['env'])
            else:
                cmd=(p/command[-1]).read_text()
                self.assertIn('OASIS_SWENI=1',cmd)
                self.assertIn('"%SESSION_ADAPTER%"',cmd)
                env=kwargs['env']
                entry=Path(env['SESSION_ENTRY'])
                self.assertIn("OASIS_KENO = 'chantier'",entry.read_text())
                self.assertNotIn("git diff",entry.with_name('RunSession.ps1').read_text())
                Path(env['SESSION_OUTPUT']).write_text(json.dumps(dict(
                    managed=False,cwd=str(self.exe.parent),args=['--interactive'],
                    runtime=dict(OASIS_SESSION_MODE='beta',OASIS_SWENI='1',
                                 OASIS_KENO='chantier', OASIS_SOURCE_REVISION=old))))
            return Mock(returncode=0)
        with patch.object(ws.subprocess,'run',side_effect=run):
            ws.play(branch,state,None,None,self.log)
            with patch.object(rp.Inputs,'git',side_effect=AssertionError):
                ws.play(branch,state,None,None,self.log)
        self.assertEqual(len(calls),2)
        for env in calls:
            self.assertEqual(env['OASIS_SWENI'],'1')
            self.assertEqual(env['OASIS_SOURCE_REVISION'],old)
            self.assertEqual(env['OASIS_MUNICIPAL_GLB'],str(asset))
        self.assertEqual(ws.git(p,'rev-parse','HEAD'),tip)
        self.assertEqual(script.read_text(),'other launch 2')

    @unittest.skipUnless(os.name=='nt','cmd.exe and Windows PowerShell')
    def test_real_windows_handoff(self):
        tools=self.path/'tools'
        tools.mkdir()
        (self.path/'run.bat').write_text(r'''@echo off
setlocal
if "%~1"=="" goto savanna
exit /b 1
:savanna
set "OASIS_SWENI=1"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\LaunchSession.ps1"
exit /b %errorlevel%
''')
        (tools/'CacheSession.ps1').touch()
        (tools/'LaunchSession.ps1').write_text(
            "& (Join-Path $PSScriptRoot 'RunSession.ps1') -Mode beta\nexit $LASTEXITCODE\n")
        (tools/'RunSession.ps1').write_text("""param([string]$Mode)
$env:OASIS_SESSION_MODE=$Mode
$env:OASIS_KENO='chantier'
$env:OASIS_VEGETATION_PLANET='1'
$managedCache=$true
$p=Start-Process -FilePath $env:SESSION_BINARY -WorkingDirectory (Split-Path $env:SESSION_BINARY) -ArgumentList @('--interactive') -Wait -PassThru
exit $p.ExitCode
""")
        staged=ws.stage_runtime('team/faune',self.path,self.sha,self.log)
        self.assertEqual(staged['runtime']['OASIS_SWENI'],'1')
        self.assertEqual(staged['runtime']['OASIS_VEGETATION_PLANET'],'1')
        self.assertEqual(staged['launch']['args'],['--interactive'])
        self.assertTrue(staged['launch']['managed'])
