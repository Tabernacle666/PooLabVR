from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
from core import *
import cab
cab.shell()
import nose

nose.build()
print('CAB',len(ALL),flush=True)
import wheels,studio
wheels.build()
import chassis
chassis.build()
import interior
interior.build()
studio.setup()
import poses
poses.pose()
print('WHEELS',len(ALL),flush=True)
bpy.context.view_layer.update()
from checks import check
report=check()
bpy.ops.wm.save_as_mainfile(filepath=str(OUT/(variant+'.blend')),compress=True)
from export import export
export(report)
