"""Give the joined GT94 seat backs a pivot in the staged GLB only."""
import json, struct, sys
from pathlib import Path

path = Path(sys.argv[1])
raw = path.read_bytes()
end = 20 + struct.unpack_from("<I", raw, 12)[0]
doc = json.loads(raw[20:end])
data = bytearray(raw[end+8:])
nodes = doc["nodes"]
body = next(n for n in nodes if n.get("name") == "BODY")
prims = doc["meshes"][body["mesh"]]["primitives"]
seat = next(p for p in prims if doc["materials"][p["material"]]["name"] == "Tissu")

def read(index, fmt):
    acc = doc["accessors"][index]
    view = doc["bufferViews"][acc["bufferView"]]
    start = view.get("byteOffset", 0) + acc.get("byteOffset", 0)
    stride = view.get("byteStride", struct.calcsize(fmt))
    return [struct.unpack_from(fmt, data, start+i*stride) for i in range(acc["count"])]

def append(rows, fmt, dims):
    start = len(data)
    for row in rows:
        data.extend(struct.pack(fmt, *row))
    doc["bufferViews"].append(dict(buffer=0,byteOffset=start,byteLength=len(data)-start))
    doc["accessors"].append(dict(bufferView=len(doc["bufferViews"])-1,
        count=len(rows),componentType=5125 if dims==1 else 5126,
        type="SCALAR" if dims==1 else "VEC3",
        min=list(map(min,zip(*rows))),max=list(map(max,zip(*rows)))))
    return len(doc["accessors"])-1

# Weld identical positions for classification only. Keep all original normals.
points = read(seat["attributes"]["POSITION"], "<3f")
normals = read(seat["attributes"]["NORMAL"], "<3f")
indices = [v[0] for v in read(seat["indices"], "<I")]
adj = {}
for i in range(0,len(indices),3):
    tri = [points[v] for v in indices[i:i+3]]
    for v in tri:
        adj.setdefault(v,set()).update(tri)
backs = {v for v in adj if v[0]<0 and v[1]>.60}
todo = list(backs)
while todo:
    for v in adj[todo.pop()]:
        if v not in backs:
            backs.add(v)
            todo.append(v)

def part(moving):
    remap, pos, norm, ids = {}, [], [], []
    for i in indices:
        if (points[i] in backs) != moving:
            continue
        if i not in remap:
            remap[i] = len(pos)
            x,y,z = points[i]
            if moving:
                # Permanently rake the driver cushion and lower the headrest
                # in the generated geometry, even at the default VR setting.
                z += max(0., y-.41)*.25
                y -= max(0., y-.78)*.74
            pos.append((x,y,z))
            norm.append(normals[i])
        ids.append((remap[i],))
    return dict(material=seat["material"], indices=append(ids,"<I",1),
        attributes=dict(POSITION=append(pos,"<3f",3),NORMAL=append(norm,"<3f",3)))

if backs and len(backs)<len(adj):
    prims[prims.index(seat)] = part(False)
    doc["meshes"].append(dict(primitives=[part(True)]))
    body.setdefault("children",[]).append(len(nodes))
    nodes.append(dict(name="GT_BACKREST",mesh=len(doc["meshes"])-1))
    doc["buffers"][0]["byteLength"] = len(data)
    header = json.dumps(doc,separators=(",",":")).encode()
    header += b" "*(-len(header)%4)
    path.write_bytes(struct.pack("<4sIII4s",b"glTF",2,28+len(header)+len(data),len(header),b"JSON")
        + header + struct.pack("<I4s",len(data),b"BIN\0") + data)
