"""Compile in the normal World50 build, before the independent recipe starts."""
import ctypes as ct
import hashlib
import os
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[2]))
from world50_ptx import compile_ptx

def prepare(library,cache):
    source=Path(__file__).with_name('correlation.cu')
    key=hashlib.sha256(source.read_bytes().replace(b'\r\n',b'\n')).hexdigest()
    target=cache.parent/'courbes324-tools'/(key+'.ptx')
    target.parent.mkdir(exist_ok=True,parents=True)
    if target.exists():
        image=target.read_bytes()
        if len(image)>32 and hashlib.sha256(image[32:]).digest()==image[:32]:return
    os.environ['PATH']=str(library.parent)+os.pathsep+os.environ.get('PATH','')
    with os.add_dll_directory(str(library.parent)):
        builtins=ct.WinDLL(str(library.parent/'nvrtc-builtins64_129.dll'))
        ptx=compile_ptx(library,source)
    tmp=target.with_suffix('.'+str(os.getpid())+'.tmp')
    tmp.write_bytes(hashlib.sha256(ptx).digest()+ptx)
    tmp.replace(target)

if __name__=='__main__':prepare(*[Path(s).resolve() for s in sys.argv[1:]])
