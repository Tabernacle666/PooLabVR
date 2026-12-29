"""Three committed builds, a single compilation, two versions sharing an output name."""
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch
import json
import subprocess
import shutil
import sys
import world50_jobs as j
import world50_spatial as s
from test_world50_spatial import fixture

def commit(root,msg):
    def git(*args):
        subprocess.run(['git',*args],cwd=root,check=True)
    git('add','tools')
    git('-c','user.name=OASIS','-c','user.email=test@invalid.example','commit','-qm',msg)

def test(root):
    cache=root/'.oasis-local'/'world50'
    cache.mkdir(parents=True)
    subprocess.run(['git','init','-q'],cwd=root,check=True)
    data=fixture(89,45)+fixture(-89,-54)
    archive=data+s.END.pack(b'W50READY',2,len(data))
    (cache/'world50.gpu').write_bytes(archive)
    (cache/'world50.directory').write_text(str(cache.resolve()))
    example=root/j.RECIPES/'fjord'
    example.mkdir(parents=True)
    (example/'recipe.json').write_text(json.dumps({'output':'Candidat.vr'}))
    builder=example/'build.py'
    builder.write_text("""def build(reader,partial,progress):
    assert not reader.writable()
    blob=reader.read()
    progress('PACK',0,2,0,len(blob))
    partial.write_bytes(blob)
    progress('PACK',2,2,len(blob),len(blob))
""")
    commit(root,'version 1')
    builder.write_text(builder.read_text()+'\n# version 2\n')
    commit(root,'version 2')
    another=example.with_name('andes')
    another.mkdir()
    (another/'recipe.json').write_text(json.dumps({'output':'Terrain inédit'}))
    (another/'build.py').write_text(builder.read_text())
    broken=example.with_name('draft')
    broken.mkdir()
    (broken/'recipe.json').write_text('invalid')
    commit(root,'version 3')
    j.plan(root,cache)
    assert 'draft' in (cache/'catalogue-errors.log').read_text('utf8')
    recipes=list(j.history(root))
    assert len(recipes)==3,recipes
    assert len(list(cache.glob('variant-*.pending')))==3
    with patch.object(j,'launch') as launch:
        j.resume(root,cache)
        assert launch.call_count==3
    for item in recipes:
        job,result,ticket=j.locations(cache,item)
        assert not result.exists()
        with s.owner(job,'worker') as acquired:
            assert acquired
            assert j.run(root,cache,item) is None
        with patch.object(j,'SpatialWindow') as screen:
            screen.return_value.run.side_effect=lambda:screen.call_args.args[1](lambda:None,lambda m:None)
            j.run(root,cache,item)
        assert not ticket.exists() and result.read_bytes()==archive
    assert len(list((cache/'variants').rglob('Candidat.vr')))==2
    assert len(json.loads((cache/'catalogue.json').read_text('utf8'))['variants'])==3
    j.plan(root,cache)
    assert not list(cache.glob('*.pending'))
    wrong=fixture(89,46)+fixture(-89,-54)
    bad=root/'bad'
    bad.write_bytes(wrong+s.END.pack(b'W50READY',2,len(wrong)))
    try:j.check_candidate(cache/'world50.gpu',bad,lambda *_:None)
    except ValueError:pass
    else:raise AssertionError('accepted wrong coverage')
    print('3 versions, 1 compile, pinned recipes, same filename, rerun and coverage OK')
def handoff(root):
    cache=root/'.oasis-local'/'world50'
    cache.mkdir(parents=True)
    subprocess.run(['git','init','-q'],cwd=root,check=True)
    for name in ('prisme','courbes324'):
        shutil.copytree(s.ROOT/j.RECIPES/name,root/j.RECIPES/name,
                        ignore=shutil.ignore_patterns('__pycache__','*.pyc'))
    commit(root,'P4 continuation')
    old=dict(team='prisme',tree=j.ORIGINAL_P4,output='Prisme.gpu')
    other=dict(team='courbes324',tree=j.CURRENT_R4,output='Courbes324.gpu')
    original,result,pending=j.locations(cache,old)
    previous,_,r4pending=j.locations(cache,other)
    previous.mkdir(parents=True)
    original.mkdir(parents=True)
    (cache/'world50.gpu').touch()
    parallel=dict(old,tree=j.PARALLEL_P4,continues=j.ORIGINAL_P4)
    live,_,running=j.locations(cache,parallel)
    assert live==original
    running.touch()
    running.with_suffix('.status').touch()
    pending.touch()
    r4pending.touch()
    saved=[original/name for name in ('recipe.zip','output.part','degree.part','prisme.source','paused')]
    saved.append(previous/'output.part')
    for f in saved:f.write_bytes(f.name.encode())
    with s.owner(original,'worker') as acquired,patch.object(j,'stop_old_window'):
        assert acquired
        try:j.cancel_retired(root,cache)
        except ValueError:pass
        else:raise AssertionError('retirement ignored the shared worker lock')
        assert running.exists() and pending.exists()
    result.parent.mkdir(parents=True)
    result.write_bytes(b'obsolete P4')
    sentinel=result.with_name('keep.me')
    sentinel.touch()
    j.plan(root,cache)
    assert not original.exists() and not result.exists() and sentinel.is_file()
    assert not list(cache.glob('variant-*.pending'))
    assert not running.with_suffix('.status').exists()
    assert saved[-1].read_bytes()==b'output.part' and (cache/'world50.gpu').exists()
    assert not list(j.history(root))
    print('Prisme stopped, shared slot erased, other variants and source intact')

def single_planet(parent):
    root=parent/'OASIS-PLANETE-PRISM'
    lean=parent/'OASIS-PLANETE-LEAN'/'.oasis-local'/'world50'
    lean.mkdir(parents=True)
    old=lean/'jobs'/'prisme'/j.ORIGINAL_P4
    old.mkdir(parents=True)
    (old/'output.part').write_bytes(b'not a seed')
    ticket=lean/'variant-prisme-c21d754bfe9a76f7554199cc18a50964c1c77f14.pending'
    ticket.touch()
    data=fixture(89,0)
    source=lean/'world50.gpu'
    source.write_bytes(data+s.END.pack(b'W50READY',1,len(data)))
    cache=root/'.oasis-local'/'world50'
    cache.mkdir(parents=True)
    subprocess.run(['git','init','-q'],cwd=root,check=True)
    shutil.copytree(s.ROOT/j.RECIPES/'prisme',root/j.RECIPES/'prisme',
                    ignore=shutil.ignore_patterns('__pycache__','*.pyc'))
    commit(root,'Prism')
    stage=root/'earth'
    with patch.dict(s.os.environ,{'OASIS_LEAN_SOURCE':''}),patch.object(j,'launch') as launched:
        j.start_live(root,cache,stage)
        launched.assert_called_once_with(cache,'resume')
        assert not ticket.exists() and not old.exists() and source.exists()
        job=Path((stage/'world50.directory').read_text())
        assert job==cache/'jobs'/'prisme'/j.LIVE
        assert list(cache.glob('*.pending'))==[cache/'prism.pending']
        assert Path(json.loads((cache/'prism.pending').read_bytes())['source'])==source
        assert not (cache/'world50.gpu').exists() and not (job/'output.part').exists()
        with s.owner(job,'worker') as lock:
            assert lock
            j.start_live(root,cache,stage)
            assert j.run_live(root,cache) is None
        launched.assert_called_once()
        (job/'complete').touch()
        (cache/'prism.pending').unlink()
        j.start_live(root,cache,stage)
        launched.assert_called_once()
    print('Clean handover, one build, linked local source, locked and complete recompile OK')

if __name__=='__main__':
    with TemporaryDirectory() as tmp:handoff(Path(tmp))
    with TemporaryDirectory() as tmp:single_planet(Path(tmp))
    if len(sys.argv)>1:test(Path(sys.argv[1]))
    else:
        with TemporaryDirectory() as tmp:test(Path(tmp))
