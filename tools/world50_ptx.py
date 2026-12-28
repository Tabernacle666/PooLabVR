"""Embed the checked PTX, or regenerate it after a CUDA source edit."""
import hashlib
import ctypes as ct
from pathlib import Path
import sys, os

def compile_ptx(library, source):
    lib = ct.CDLL(str(library))
    program = ct.c_void_p()
    def check(status):
        if status:
            raise RuntimeError(f'NVRTC failed ({status})')
    check(lib.nvrtcCreateProgram(ct.byref(program), source.read_bytes(), source.name.encode(), 0, None, None))
    try:
        options = (ct.c_char_p * 2)(b'--gpu-architecture=compute_75', b'--std=c++17')
        result = lib.nvrtcCompileProgram(program, len(options), options)
        def output(kind):
            size = ct.c_size_t()
            check(getattr(lib, 'nvrtcGet'+kind+'Size')(program, ct.byref(size)))
            data = ct.create_string_buffer(size.value)
            check(getattr(lib, 'nvrtcGet'+kind)(program, data))
            return data.value
        log = output('ProgramLog')
        if log:
            print(log.decode(errors='replace'), file=sys.stderr)
        check(result)
        return output('PTX')
    finally:
        lib.nvrtcDestroyProgram(ct.byref(program))

if __name__ == '__main__':
    lib, source, header = map(Path, sys.argv[1:])
    cache = source.with_suffix('.ptx')
    digest = hashlib.sha256(source.read_bytes().replace(b'\r\n', b'\n')).hexdigest()
    cached = cache.read_bytes().replace(b'\r\n', b'\n') if cache.exists() else b''
    if cached.startswith(f'// World50.cu sha256 {digest}\n'.encode()):
        ptx = cached
    elif os.name=='nt':
        folder = lib.resolve().parent
        # NVRTC uses LoadLibrary by bare filename. Python's add_dll_directory
        # alone does not cover that search. Keep the matching DLL resident.
        os.environ['PATH'] = str(folder) + os.pathsep + os.environ.get('PATH', '')
        with os.add_dll_directory(str(folder)):
            builtins = ct.WinDLL(str(folder / 'nvrtc-builtins64_129.dll'))
            ptx = compile_ptx(lib, source)
    else:
        ptx = compile_ptx(lib, source)
    # Avoid MSVC's single string literal size limit.
    header.write_text('static constexpr unsigned char WorldPTX[] = {\n' +
                      '\n'.join(','.join(map(str, ptx[i:i+32]))+',' for i in range(0,len(ptx),32)) +
                      '\n0};\n',encoding='ascii')
