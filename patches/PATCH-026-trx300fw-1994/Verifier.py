"""Headless: blender -b trx300fw-1994.blend -t 4 -P Verifier.py"""
import bpy, math, json, sys, struct
from mathutils import Vector
from pathlib import Path
D=Path(bpy.data.filepath).parent
s=bpy.context.scene
o=bpy.data.objects
def world(n):return o[n].matrix_world.translation.copy()
def bounds(obs):
    dg=bpy.context.evaluated_depsgraph_get()
    pts=[ob.evaluated_get(dg).matrix_world @ Vector(v) for ob in obs if ob.type=='MESH' for v in ob.evaluated_get(dg).bound_box]
    lo=Vector([min(p[i] for p in pts) for i in range(3)]);hi=Vector([max(p[i] for p in pts) for i in range(3)])
    return lo,hi
def children(n):return [ob for ob in o[n].children_recursive if ob.type=='MESH']
s.frame_set(1);bpy.context.view_layer.update()
checks={}
w={}
for k in ['FL','FR','RL','RR']:
    pr='TRX_WHEEL_'+k;ctr=world(pr);rad=o[pr]['diameter_m']/2
    a,b=bounds([o[pr+'_CARCASS'],o[pr+'_TREAD_BLOCKS']])
    assert abs((b-a).x-o[pr]['section_width_m'])<.001, (k,a,b)
    assert abs((b-a).z-2*rad)<.004,(k,a,b,rad)
    w[k]={'center_blender_m':list(ctr),'width_m':(b-a).x,'height_m':(b-a).z}
checks['wheels']=w
wb=world('TRX_WHEEL_FL').y-world('TRX_WHEEL_RL').y
ft=world('TRX_WHEEL_FR').x-world('TRX_WHEEL_FL').x
rt=world('TRX_WHEEL_RR').x-world('TRX_WHEEL_RL').x
assert abs(wb-1.238)<1e-5 and abs(ft-.84)<1e-5 and abs(rt-.84)<1e-5
checks['wheelbase_m']=wb;checks['tracks_m']=[ft,rt]
checks['stock_visual_bbox_m']=[list(v) for v in bounds([ob for ob in children('TRX_CHASSIS') if ob not in o['TRX_PLOW_MOUNT'].children_recursive and ob not in o['TRX_WINCH'].children_recursive])]
blade=o['Lame acier cintrée 48in']
a,b=bounds([blade]);checks['blade_width_m']=(b-a).x;assert abs((b-a).x-1.2192)<.012
edge=o['Couteau acier remplaçable'];samples=[]
for f in range(1,151):
    s.frame_set(f);bpy.context.view_layer.update()
    cable=o['TRX_WINCH_CABLE'];p=cable.matrix_world@Vector((0,0,0));q=cable.matrix_world@Vector((0,0,1))
    start=world('TRX_WINCH_FAIRLEAD');end=world('TRX_WINCH_HOOK')
    assert (p-start).length<.0001 and (q-end).length<.0001,(f,p,start,q,end)
    if f in [1,18,36,85,97,120,150]:
        low,_=bounds([edge]);samples.append({'frame':f,'cable_m':(q-p).length,'cutting_edge_min_z_m':low.z,'lift_deg':math.degrees(o['TRX_PLOW_LIFT'].rotation_euler.x),'yaw_deg':math.degrees(o['TRX_PLOW_YAW'].rotation_euler.z),'trip_deg':math.degrees(o['TRX_PLOW_TRIP'].rotation_euler.x)})
assert samples[2]['cutting_edge_min_z_m']-samples[0]['cutting_edge_min_z_m']>.20
assert samples[2]['cable_m']<samples[0]['cable_m']
assert samples[5]['cutting_edge_min_z_m']>-.005
checks['poses']=samples
# Validate glTF structure and required runtime nodes.
raw=(D/'trx300fw-1994.glb').read_bytes();magic,ver,length,jlen,kind=struct.unpack_from('<4sIII4s',raw)
assert magic==b'glTF' and ver==2 and length==len(raw) and kind==b'JSON'
g=json.loads(raw[20:20+jlen]);names={n.get('name') for n in g['nodes']}
req=['TRX_ROOT','TRX_CHASSIS','TRX_HANDLEBAR','TRX_WINCH_CABLE','TRX_WINCH_DRUM','TRX_WINCH_TOGGLE','TRX_WINCH_FAIRLEAD','TRX_WINCH_HOOK','TRX_PLOW_LIFT','TRX_PLOW_YAW','TRX_PLOW_TRIP','TRX_PLOW_MOUNT','TRX_AUDIO_EXHAUST','TRX_AUDIO_INTAKE','TRX_AUDIO_BLOCK','TRX_NEUTRAL_LENS','TRX_REVERSE_LENS','TRX_OIL_LENS']
req += ['TRX_WHEEL_'+k for k in ['FL','FR','RL','RR']]
assert set(req)<=names, set(req)-names
assert len(g.get('animations',[]))>=1
checks['gltf']={'nodes':len(g['nodes']),'meshes':len(g['meshes']),'animations':[a.get('name') for a in g['animations']],'required_nodes':len(req)}
s.frame_set(1)
(D/'Verification.json').write_text(json.dumps(checks,indent=2))
print('PASS: four wheels dimensions, 840mm tracks, 1238mm wheelbase, blade width, lift, cable all 150 frames, GLB')
print(json.dumps(checks,indent=2))
