"""Run with Android NDK shader-tools on PATH."""
from pathlib import Path
import subprocess
import tempfile
import struct

root = Path(__file__).resolve().parent
with tempfile.TemporaryDirectory() as tmp:
    for name in ['../rubin/prism.vert','../rubin/prism.frag','../rubin/rubin.vert','../rubin/rubin.frag','lagoon.vert','lagoon.frag','red.vert','dusk.frag','planet.vert','sprout.vert','../strates/crystal.vert','../strates/crystal.frag']:
        dest = Path(tmp)/'shader.spv'
        subprocess.run(['glslc','--target-env=vulkan1.1','-O',str(root/name),'-o',str(dest)],check=True)
        subprocess.run(['spirv-val','--target-env','vulkan1.1',str(dest)],check=True)
        var = Path(name).name.replace('.','_')
        with open(root/Path(name).parent/(var+'.inc'),'w',newline='\n') as f:
            f.write('#pragma once\nstatic constexpr uint32_t '+var+'[]={\n')
            for i,(word,) in enumerate(struct.iter_unpack('<I',dest.read_bytes())):
                f.write(hex(word)+(',' if i%10!=9 else ',\n'))
            f.write('\n};\n')
