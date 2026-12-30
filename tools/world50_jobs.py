"""Versioned, local World50 builds. Only recipes committed on this branch can run."""
from pathlib import Path
import io
import json
import os
import re
import runpy
import shutil
import subprocess
import sys
import tempfile
import time
import traceback
import zipfile
import zlib
import world50_dictionary as wd

import world50_spatial as base
from world50_spatial_window import SpatialWindow

RECIPES='tools/world50_variants/'
SNAKE=b'OASW50N1'
RETIRED_STRATES='8c611df25182ea4d60ce805822e7fc013cb560a3'
RETIRED_C1='4621beb5d98651efa459d639ab22db5a09ed96cf'
FORMATS=(b'OASW50Z2',base.Z3,base.SPATIAL,SNAKE)
FLAGS=getattr(subprocess,'CREATE_NO_WINDOW',0)|getattr(subprocess,'BELOW_NORMAL_PRIORITY_CLASS',0)

def codecs(root,subdir=''):
    folder=root/'src/core/world50_codecs'/subdir
    return sorted(p.stem for p in folder.glob('*.h')
                  if re.fullmatch('OASW50[A-Z0-9]{2}',p.stem) and p.stem.encode() not in FORMATS)

def registry(root,header):
    # Decoder code belongs to the compiled game, never to a discovered data file.
    names=codecs(root)
    shared=codecs(root,'global')
    base.require(not set(names).intersection(shared),'Signature World50 déjà enregistrée')
    lines=['#pragma once']+['#include "world50_codecs/'+n+'.h"' for n in names]
    lines+=['#include "world50_codecs/global/'+n+'.h"' for n in shared]
    lines+=['namespace OASIS {']
    for suffix,tags in (('',names),('Global',shared)):
        lines+=[f'inline World{suffix}Decoder Find{suffix}Decoder(const void* tag){{']
        lines+=[f'    if(!std::memcmp(tag,"{n}",8))return &{n}::Decode;' for n in tags]
        lines+=['    (void)tag;return nullptr;','}']
    data='\n'.join(lines+['}',''])
    header.parent.mkdir(parents=True,exist_ok=True)
    if not header.exists() or header.read_bytes()!=data.encode():base.publish(header,data)

def git(root,*args):
    return subprocess.check_output(['git',*args],cwd=root,creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0))

# Loading previously completed archives remains possible. Only production is retired.
OLD_COURBES='565516034be42c906293dbddcb33a7c906c22953'

PRE_GRAPH_COURBES='031f49b4506bea69866ad5fe7cad1ae360efcc93'
TRANSPOSED_COURBES='b59878ed11cf98acef79714878997fbf20bc42bc'

FULL_SCAN_COURBES='ccdc8efcd8a187ff8099b9ba8fec8badce579843'

CURRENT_R4='d84c012519c44635ed4bfa9e04a128ce2fe1746d'
ORIGINAL_P4='1e7e25af79b46ff431094178831d618573cf79ba'

PARALLEL_P4='a6c3b4fc9094eb29c73ac132f1e804fb02872e10'

def retired(name,tree):
    return ((name=='strates' and tree==RETIRED_STRATES) or name=='snake' or (name=='cables' and tree==RETIRED_C1) or
            name=='prisme' or
            (name=='courbes324' and tree in (OLD_COURBES,PRE_GRAPH_COURBES,TRANSPOSED_COURBES,
                                            FULL_SCAN_COURBES,CURRENT_R4)))

def stop_old_window(root,ticket):
    stop_command(root,['variant',ticket.name])

def stop_command(root,args,paused=None):
    # Pre-cancellation versions have a blocking Tk pause and no stop event.
    # Match the exact command emitted by launch, including checkout and ticket.
    # Hold a handle before verifying its command line to avoid PID reuse.
    command=r"""
$ErrorActionPreference='Stop'
$tail=$env:OASIS_RETIRED_WORKER
Get-CimInstance Win32_Process -Filter "Name='python.exe' OR Name='pythonw.exe'" | ForEach-Object {
    $row=$_
    if ($row.CommandLine -and $row.CommandLine.EndsWith($tail,[StringComparison]::OrdinalIgnoreCase)) {
        $worker=Get-Process -Id $row.ProcessId -ErrorAction SilentlyContinue
        if ($worker) {
            try {
                $handle=$worker.Handle
                $now=Get-CimInstance Win32_Process -Filter "ProcessId=$($worker.Id)"
                if ($now -and $now.CommandLine -eq $row.CommandLine -and !$worker.HasExited) {
                    if ($env:OASIS_PAUSE_REQUIRED -and !(Test-Path -LiteralPath $env:OASIS_PAUSE_REQUIRED -PathType Leaf)) { return }
                    $worker.Kill()
                    $worker.WaitForExit()
                }
            } finally { $worker.Dispose() }
        }
    }
}
"""
    tail=' '+subprocess.list2cmdline(['-E','-u',str((root/'tools/world50_jobs.py').resolve()),
                                    *args])
    subprocess.run(['powershell.exe','-NoProfile','-NonInteractive','-Command',command],
                   check=True,creationflags=FLAGS,env=dict(os.environ,OASIS_RETIRED_WORKER=tail,
                                               OASIS_PAUSE_REQUIRED=str(paused or '')))

def cancel_retired(root,cache,handoff=False):
    from prism_retire import retire
    retire(root,cache,stop_old_window)
    obsolete={}
    for ticket in list(cache.glob('variant-*.pending')):
        match=re.fullmatch(r'variant-([a-z0-9_-]+)-([0-9a-f]{40})\.pending',ticket.name)
        if not match or match[1] not in ('snake','courbes324','strates') or not retired(*match.groups()):continue
        slot=match[2]
        job=cache/'jobs'/match[1]/slot
        obsolete.setdefault(job,[]).append(ticket)
    for job,tickets in obsolete.items():
        def remove_tickets():
            for ticket in tickets:
                ticket.unlink(missing_ok=True)
                ticket.with_suffix('.status').unlink(missing_ok=True)
        if not job.is_dir():
            remove_tickets()
            continue
        with base.owner(job,'worker') as idle:
            if idle:
                remove_tickets()
                continue
        if os.name=='nt':
            for ticket in tickets:stop_old_window(root,ticket)
        with base.owner(job,'worker') as stopped:
            base.require(stopped,'Ancienne génération encore active : '+job.name)
            remove_tickets()

def history(root,problems=None):
    """One recipe per distinct Git tree, including commits skipped between builds."""
    seen=set()
    commits=git(root,'log','--first-parent','--reverse','--format=%H','HEAD','--',RECIPES)
    for revision in commits.decode('ascii').splitlines():
        for record in git(root,'ls-tree','-d','-z',revision,'--',RECIPES).split(b'\0'):
            if not record:continue
            meta,path=record.decode('utf8').split('\t',1)
            kind,tree=meta.split()[1:]
            name=path.removeprefix(RECIPES)
            if kind!='tree' or not re.fullmatch('[a-z0-9][a-z0-9_-]*',name):continue
            if retired(name,tree):continue
            if (name,tree) in seen:continue
            seen.add((name,tree))
            # A team opts in explicitly. Ignore unfinished directories and documentation.
            files=git(root,'ls-tree','--name-only',tree).splitlines()
            if b'recipe.json' not in files:continue
            try:
                base.require(b'build.py' in files,'build.py absent')
                spec=json.loads(git(root,'show',tree+':recipe.json'))
                output=spec['output']
                base.require(isinstance(output,str) and output not in ('.','..') and
                             not re.search(r'[\\/:*?"<>|\x00-\x1f]',output) and output.rstrip(' .')==output
                             and output,'Nom de fichier de variante invalide')
            except (TypeError,KeyError,ValueError) as exc:
                if problems is not None:problems.append(f'{name} {revision} {exc}')
                continue
            item=dict(team=name,commit=revision,tree=tree,output=output)
            if name=='prisme' and spec.get('continues')==ORIGINAL_P4 and output=='Prisme.gpu':
                item['continues']=ORIGINAL_P4
            yield item

def locations(cache,item):
    name,key=item['team'],item['tree']
    slot=item.get('continues',key)
    job=cache/'jobs'/name/slot
    result=cache/'variants'/name/slot/item['output']
    ticket=cache/('variant-'+name+'-'+key+'.pending')
    return job,result,ticket

def archive_name(item):
    return 'recipe-'+item['tree']+'.zip' if 'continues' in item else 'recipe.zip'

def plan(root,cache):
    problems=[]
    recipes=list(history(root,problems))
    with base.owner(cache,'catalogue') as acquired:
        if not acquired:return
        cancel_retired(root,cache)
        base.publish(cache/'catalogue-errors.log','\n'.join(problems))
        for item in recipes:
            job,result,ticket=locations(cache,item)
            job.mkdir(parents=True,exist_ok=True)
            if not (job/archive_name(item)).exists():
                # Preserve code and helpers independently of future pulls. No game assets.
                binary=git(root,'archive','--format=zip',item['tree'])
                tmp=job/'recipe.tmp'
                tmp.write_bytes(binary)
                tmp.replace(job/archive_name(item))
            if 'continues' in item:cancel_retired(root,cache,handoff=True)
            if not result.exists() and not ticket.exists():
                base.publish(ticket,json.dumps(item))
        catalogue=dict(reference='world50.gpu',spatial='world50-spatial.gpu',variants=[
            dict(item,path=locations(cache,item)[1].relative_to(cache).as_posix(),
                 recipe=(locations(cache,item)[0]/archive_name(item)).relative_to(cache).as_posix())
            for item in recipes])
        base.publish(cache/'catalogue.json',json.dumps(catalogue,ensure_ascii=False,indent=2))

def check_candidate(source,path,progress,root=base.ROOT):
    # Names have no format semantics. Validate the container and source coverage.
    with base.shared(source) as ref,base.shared(path) as f:
        count,ref_end=base.footer(ref)
        actual,end=base.footer(f)
        base.require(actual==count,'Nombre de tuiles différent')
        magic=f.read(8)
        shared=magic==wd.MAGIC
        directory_crc=0
        if shared:
            limit=end-wd.DIRECTORY.size
            magic,placements=wd.read_dictionary(f,limit,lambda done,size:
                progress('CHECK',0,count,wd.PREFIX.size+done,end))
            if magic==b'OASW50H1':
                import struct
                tail=f.tell()
                f.seek(wd.PREFIX.size)
                header=struct.Struct('<8sddffIII')
                tag,lat,lon,pitch,span,n,m,wet=header.unpack(f.read(header.size))
                base.require(placements and tag==b'HYDRO001' and abs(lat)<90 and abs(lon)<=180
                             and span>pitch>0 and n and 0<wet<m and tail==f.tell()+20*n+12*m,
                             'Tronçon H1 invalide')
                f.seek(tail)
            elif magic==b'OASW50C1':
                # Diagnostic geometry has no terrain decoder or local placements.
                tail=f.tell()
                f.seek(wd.PREFIX.size)
                prefix=f.read(16)
                grid=(base.ROWS+base.SIDE-1)//base.SIDE
                base.require(placements and prefix==b'CABLES01'+grid.to_bytes(4,'little')+(32).to_bytes(4,'little')
                             and tail>=f.tell() and (tail-f.tell())%32==0,'Réseau C1 invalide')
                f.seek(tail)
            else:
                base.require(magic in [n.encode() for n in codecs(root,'global')],'Décodeur global absent')
        else:
            limit=end
            f.seek(0)
            base.require(magic in FORMATS or magic in [n.encode() for n in codecs(root)],'Décodeur World50 absent')
        expected={}
        for _ in range(count):
            v=base.HEADER.unpack(ref.read(base.HEADER.size))
            base.require(v[0]==base.Z3,'Référence World50 invalide')
            expected[v[1:3]]=(v[3:5],v[8])
            ref.seek(v[7],1)
        base.require(ref.tell()==ref_end and len(expected)==count,'Catalogue de référence invalide')
        for n in range(1,count+1):
            v,payload=base.read_tile(f,magic,limit)
            if shared:
                wd.check_tile(v,payload,placements)
                directory_crc=zlib.crc32(base.HEADER.pack(*v),directory_crc)
            ref_dims,ref_digest=expected.pop(v[1:3],(None,None))
            base.require(ref_dims==v[3:5],'Couverture de la variante différente')
            if magic==SNAKE:
                pages=((v[3]+base.SIDE-1)//base.SIDE)*((v[4]+base.SIDE-1)//base.SIDE)
                base.require(len(payload)>=16+48*pages and int.from_bytes(payload[:8],'little')==ref_digest and
                             int.from_bytes(payload[8:12],'little')==pages and
                             zlib.crc32(payload[16:16+48*pages],zlib.crc32(payload[:12]))==
                             int.from_bytes(payload[12:16],'little'),'Index Snake ou référence invalide')
            progress('CHECK',n,count,f.tell(),end)
        if shared:
            base.require(f.tell()==limit and f.read(wd.DIRECTORY.size)==wd.DIRECTORY.pack(directory_crc),
                         'CRC du catalogue global invalide')
            progress('CHECK',count,count,end,end)
        base.require(not expected and f.tell()==end,'Archive incomplète')

def make(root,cache,item,checkpoint,post):
    job,result,ticket=locations(cache,item)
    partial=job/'output.part'
    source=cache/'world50.gpu'
    size=source.stat().st_size
    status=ticket.with_suffix('.status')
    last,phase=0.,None
    def progress(stage,n,count,pos,total,details=None):
        nonlocal phase,last
        checkpoint()
        base.require(stage in ('RESUME','PACK','CHECK') and 0<=pos<=total and total>0
                     and 0<=n<=count and count>0,'Progression invalide')
        now=time.monotonic()
        state=(stage,(details or {}).get('validating'),bool((details or {}).get('gpu')),(details or {}).get('batch'))
        if phase==state and n!=count and now-last<.2:return
        phase,last=state,now
        used=partial.stat().st_size if partial.exists() else 0
        base.publish(status,f'{stage} {pos} {total} {size} {used}\n')
        post(dict(stage=stage,done=n,total=count,position=pos,limit=total,
                  original=size,spatial=used,free=shutil.disk_usage(cache).free,details=details))
    # Never import a program from the directory of discovered terrain files.
    # Regenerate the archive from the trusted Git tree before executing it.
    code=git(root,'archive','--format=zip',item['tree'])
    progress('PACK',0,1,0,size)
    with tempfile.TemporaryDirectory(dir=job) as temp:
        with zipfile.ZipFile(io.BytesIO(code)) as archive:archive.extractall(temp)
        sys.path.insert(0,temp)
        try:
            recipe=runpy.run_path(str(Path(temp)/'build.py'))
            with base.shared(source) as reader:
                recipe['build'](reader,partial,progress)
        finally:
            sys.path.remove(temp)
    check_candidate(source,partial,progress,root)
    result.parent.mkdir(parents=True,exist_ok=True)
    # Publish exactly once. A second producer must never replace a tested file.
    if os.name=='nt':partial.rename(result)
    else:
        os.link(partial,result)
        partial.unlink()
    finish(result,ticket,size)

def finish(result,ticket,size):
    base.publish(ticket.with_suffix('.status'),f'READY 1 1 {size} {result.stat().st_size}\n')
    ticket.unlink(missing_ok=True)

def run(root,cache,item):
    if retired(item['team'],item['tree']):return
    job,result,ticket=locations(cache,item)
    with base.owner(job,'worker') as acquired:
        if not acquired or not ticket.is_file():return
        if result.is_file():
            finish(result,ticket,(cache/'world50.gpu').stat().st_size)
            return
        def work(checkpoint,post):
            try:make(root,cache,item,checkpoint,post)
            except Exception:
                base.publish(ticket.with_suffix('.status'),'ERROR 0 1 0 0\n')
                base.publish(job/'error.log',traceback.format_exc())
                raise
        label=item['team']+' '+item.get('continues',item['tree'])[:6]
        if 'continues' in item:label+=' · FFT colonnes'
        return SpatialWindow(job,work,label,str(result)).run()

def launch(cache,*args):
    with (cache/'variants.log').open('ab') as log:
        return subprocess.Popen([sys.executable,'-E','-u',str(Path(__file__).resolve()),*args],
            stdin=subprocess.DEVNULL,stdout=log,stderr=log,close_fds=True,creationflags=FLAGS)

def resume(root,cache):
    with base.owner(cache,'catalogue') as acquired:
        if acquired:cancel_retired(root,cache)
    child=None
    if (cache/'spatial.pending').is_file():
        # Keep the original converter and its existing pause/lock protocol intact.
        with base.owner(cache) as idle:pass
        if idle:child=launch(cache,'reference')
    if not any(cache.glob('variant-*.pending')):return
    while not (cache/'world50.gpu').is_file():
        if not (cache/'spatial.pending').is_file():return
        if child is not None and child.poll() is not None:
            if not (cache/'world50.gpu').is_file():return
            break
        if child is None:
            with base.owner(cache) as idle:
                if idle and not (cache/'world50.gpu').is_file():return
        time.sleep(1)
    for item in history(root):
        job,result,ticket=locations(cache,item)
        if not ticket.is_file():continue
        with base.owner(job,'worker') as idle:
            if not idle:continue
        # Each builder has a private Python interpreter and its own pause button.
        launch(cache,'variant',ticket.name)


# This checkout owns a single progressive build. Never enumerate Lean history
# at startup, or treat a completed variant as the seed of this construction.
LIVE='prism-live-v1'
# The first live worker keeps its lock indefinitely in Tk when paused.
FIRST_LIVE='3f40c3fb67b72bfd6c188451759892bfb0d09b45'

TWO_PASS='939f75c392b721f767bce36ab46ed9a1d60f5085'

def background_priority():
    # Reassert even when Integration, py.exe or a direct invocation started us.
    # Scheduling priority only. No CPU affinity, rate limit or timed GPU waits.
    if os.name!='nt':return
    import ctypes as ct
    from ctypes import wintypes as w
    kernel=ct.WinDLL('kernel32',use_last_error=True)
    kernel.GetCurrentProcess.restype=w.HANDLE
    kernel.GetPriorityClass.argtypes=[w.HANDLE]
    kernel.GetPriorityClass.restype=w.DWORD
    kernel.SetPriorityClass.argtypes=[w.HANDLE,w.DWORD]
    kernel.SetPriorityClass.restype=w.BOOL
    process=kernel.GetCurrentProcess()
    target=subprocess.BELOW_NORMAL_PRIORITY_CLASS
    if not kernel.SetPriorityClass(process,target):raise ct.WinError(ct.get_last_error())
    if kernel.GetPriorityClass(process)!=target:raise RuntimeError('Priorité Prisme non appliquée')
    print('Prisme Windows priority BELOW_NORMAL',flush=True)

def replace_worker(root,job,ticket,tree):
    # Both old builds hold the worker lock indefinitely. Their journals
    # commit checksummed batches and replace files before publishing a notice.
    # Only retire that exact checkout's pinned resume process, active or paused.
    if not ticket.is_file():return False
    old=json.loads(ticket.read_bytes()).get('tree')
    if old==tree or old not in (FIRST_LIVE,TWO_PASS):return False
    if os.name!='nt':return False
    stop_command(root,['resume'],job/'paused' if (job/'paused').is_file() else None)
    return True


def reset_lean(root):
    from prism_retire import retire
    sibling=root.parent/'OASIS-PLANETE-LEAN'
    cache=sibling/'.oasis-local'/'world50'
    if not cache.is_dir():return
    with base.owner(cache,'catalogue') as acquired:
        base.require(acquired,'Catalogue Planète Lean occupé')
        retire(sibling,cache,stop_old_window)

def live_source(root,cache):
    for path in (os.environ.get('OASIS_LEAN_SOURCE'),cache/'world50.gpu',
                 root.parent/'OASIS-PLANETE-LEAN'/'.oasis-local'/'world50'/'world50.gpu',base.SOURCE):
        if path and Path(path).is_file():
            with base.shared(Path(path)) as f:base.footer(f)
            return Path(path)
    raise FileNotFoundError('World50.gpu complet absent de Prisme, Lean et Visites')

def start_live(root,cache,stage):
    reset_lean(root)
    source=live_source(root,cache)
    job=cache/'jobs'/'prisme'/LIVE
    job.mkdir(parents=True,exist_ok=True)
    stage.mkdir(parents=True,exist_ok=True)
    base.publish(stage/'world50.directory',str(job.resolve()))
    ticket=cache/'prism.pending'
    tree=git(root,'rev-parse','HEAD:'+RECIPES+'prisme').decode('ascii').strip()
    with base.owner(cache,'prism-launch') as gate:
        if not gate:return
        with base.owner(job,'worker') as idle:pass
        if not idle and not replace_worker(root,job,ticket,tree):return
        with base.owner(job,'worker') as acquired:
            base.require(acquired,'Prisme : ancienne fenêtre toujours active. Tuiles et pause conservées.')
            if (job/'complete').exists():return
            base.publish(ticket,json.dumps(dict(source=str(source.resolve()),tree=tree)))
        launch(cache,'resume')

def run_live(root,cache):
    job=cache/'jobs'/'prisme'/LIVE
    ticket=cache/'prism.pending'
    if not job.is_dir() or not ticket.is_file():return
    with base.owner(job,'worker') as acquired:
        if not acquired or not ticket.is_file():return
        background_priority()
        request=json.loads(ticket.read_bytes())
        tree=request['tree']
        base.require(re.fullmatch('[a-f0-9]{40}',tree) and
                     tree==git(root,'rev-parse','HEAD:'+RECIPES+'prisme').decode('ascii').strip(),
                     'Prisme a changé. Recompiler avant la reprise.')
        (job/'error.log').unlink(missing_ok=True)
        source=Path(request['source'])
        size=source.stat().st_size
        def work(checkpoint,post):
            last=None
            changes=[]
            result=None
            def progress(stage,n,count,pos,total,details=None):
                nonlocal last,result
                checkpoint()
                stamp=time.monotonic()
                details=details or {}
                if 'change' in details:changes.append(details['change'])
                if 'result' in details:result=details['result']
                state=(stage,details.get('pass_id'),details.get('validating'))
                if last and last[0]==state and n<count and not details.get('boundary') and stamp-last[1]<.2:return
                last=(state,stamp)
                details['changes']=tuple(changes)
                changes.clear()
                if result:
                    details['result']=result
                    result=None
                post(dict(stage=stage,done=n,total=count,position=pos,limit=total,original=size,
                          spatial=details.get('bytes',0),free=shutil.disk_usage(cache).free,details=details))
            try:
                with tempfile.TemporaryDirectory(dir=job) as temp:
                    code=git(root,'archive','--format=zip',tree)
                    with zipfile.ZipFile(io.BytesIO(code)) as archive:archive.extractall(temp)
                    sys.path.insert(0,temp)
                    try:
                        import build
                        build.libraries(job)
                        import live
                        with base.shared(source) as reader:used=live.run(reader,job,progress)
                    finally:sys.path.remove(temp)
                base.publish(job/'complete',str(used))
                ticket.unlink(missing_ok=True)
            except Exception:
                base.publish(job/'error.log',traceback.format_exc())
                raise
        return SpatialWindow(job,work,'Prisme',str(job)).run()

if __name__=='__main__':
    root,cache=base.ROOT,base.CACHE
    mode=sys.argv[1]
    if mode=='cancel-retired':reset_lean(root)
    elif mode=='codecs':registry(root,Path(sys.argv[2]))
    elif mode=='prepare':start_live(root,cache,Path(sys.argv[2]))
    elif mode=='resume':sys.exit(run_live(root,cache))
