"""Three committed builds, a single compilation, two versions sharing an output name."""
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch
import json
import subprocess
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
if __name__=='__main__':
    if len(sys.argv)>1:test(Path(sys.argv[1]))
    else:
        with TemporaryDirectory() as tmp:test(Path(tmp))
