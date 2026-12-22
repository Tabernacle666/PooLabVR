"""Export approved coach as a live GLB, preserving hierarchy and shared meshes."""
import bpy, sys, json, struct
from pathlib import Path
source,dest=map(Path,sys.argv[sys.argv.index("--")+1:])
bpy.ops.wm.open_mainfile(filepath=str(source),load_ui=False)
scene=bpy.context.scene
scene.frame_set(1)
root=bpy.data.objects.get("FORD_F256")
assert root and bpy.data.objects.get("BUS_BODY_ROOT"),"Not a school bus 013"
objects=[root]+list(root.children_recursive)
names={o.name for o in objects}
required={"BUS_ENTRY_LEAF_1","BUS_ENTRY_LEAF_2","BUS_STOP_ARM","BUS_DRIVER_WINDOW","TILT_FRONT","STEERING","AXLE_F","AXLE_A","HEADLIGHT_L","HEADLIGHT_R"}
assert required<=names,required-names
for side in ("L","R"):
    assert sum(n.startswith("BUS_WINDOW_"+side+"_") for n in names)==10
# Pose evaluated at rest; never export studio lights or replay demo animations.
bpy.ops.object.select_all(action="DESELECT")
for o in objects:
    o.hide_set(False)
    o.select_set(True)
bpy.context.view_layer.objects.active=root
bpy.ops.export_scene.gltf(filepath=str(dest),export_format="GLB",use_selection=True,
    export_animations=False,export_apply=True,export_yup=True,export_extras=True)
with dest.open("rb") as f:
    magic,version,total,n,kind=struct.unpack("<4sIII4s",f.read(20))
    assert magic==b"glTF" and version==2 and total==dest.stat().st_size and kind==b"JSON"
    doc=json.loads(f.read(n))
names={n.get("name") for n in doc["nodes"]}
assert required<=names,required-names
assert sum(n.startswith("BUS_WINDOW_L_") for n in names if n)==10
assert sum(n.startswith("BUS_WINDOW_R_") for n in names if n)==10
print("013 exported",len(doc["nodes"]),"nodes",len(doc["meshes"]),"meshes",flush=True)
