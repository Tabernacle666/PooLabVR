"""Load the native Windows UI only at startup, never during updater imports."""
import importlib.util
from pathlib import Path
import subprocess
import sys


def make_window():
    import ctypes
    ctypes.windll.user32.SetProcessDPIAware()
    local = Path(__file__).resolve().parent / '.oasis-local' / ('ui-' + sys.implementation.cache_tag)
    sys.path.insert(0, str(local))
    requirements = [('PIL', 'Pillow>=10'), ('tkinterdnd2', 'tkinterdnd2>=0.4.2')]
    missing = [package for module, package in requirements if importlib.util.find_spec(module) is None]
    if missing:
        print('Installation locale du lanceur…', flush=True)
        subprocess.run([sys.executable, '-m', 'pip', 'install', '--only-binary=:all:',
                        '--target', str(local), *missing], check=True)
        importlib.invalidate_caches()
    from tkinterdnd2 import TkinterDnD
    return TkinterDnD.Tk()
