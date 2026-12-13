"""Build the street material GLB with small, tileable PBR textures."""
import io
import json
from pathlib import Path
import struct
import sys

import numpy as np
from PIL import Image

SIZE = 112
rng = np.random.default_rng(1994)
binary = bytearray()
views = []
images = []
textures = []
materials = []


def view(data, target=None):
    offset = len(binary)
    binary.extend(data)
    binary.extend(b'\0' * (-len(binary) % 4))
    entry = dict(buffer=0, byteOffset=offset, byteLength=len(data))
    if target:
        entry['target'] = target
    views.append(entry)
    return len(views) - 1


def texture(pixels, normal=False):
    output = io.BytesIO()
    fmt = 'PNG' if normal else 'JPEG'
    Image.fromarray(np.uint8(np.clip(pixels, 0, 255))).save(output, fmt, quality=93)
    images.append(dict(bufferView=view(output.getvalue()), mimeType='image/' + fmt.lower()))
    textures.append(dict(sampler=0, source=len(images) - 1))
    return dict(index=len(textures) - 1)


def noise():
    white = rng.normal(size=(SIZE, SIZE))
    coarse = white.copy()
    for _ in range(15):
        coarse = (4*coarse + np.roll(coarse, 1, 0) + np.roll(coarse, -1, 0) +
                  np.roll(coarse, 1, 1) + np.roll(coarse, -1, 1))/8
    return white, coarse / coarse.std()


def material(name, rgb, rough, grain, relief, specks=0):
    white, coarse = noise()
    aggregate = (white > 1.35) * specks - (white < -1.6) * specks*.7
    field = grain * (.55*white + .45*coarse) + aggregate
    diffuse = np.array(rgb)[None,None,:] + field[:,:,None]
    height = .55*white + .45*coarse
    normal = np.stack(((np.roll(height,1,1)-np.roll(height,-1,1))*relief,
                       (np.roll(height,1,0)-np.roll(height,-1,0))*relief,
                       np.ones_like(height)), axis=2)
    normal /= np.linalg.norm(normal, axis=2)[:,:,None]
    materials.append(dict(name=name, normalTexture=texture((normal+1)*127.5, True),
                          pbrMetallicRoughness=dict(baseColorTexture=texture(diffuse),
                          metallicFactor=0., roughnessFactor=rough)))


material('Street asphalt', (77, 75, 70), .9, 9, .21, 16)
material('Asphalt repair', (59, 57, 55), .91, 7, .19, 12)
material('Concrete sidewalk', (155, 151, 140), .88, 6, .125, 7)
material('Mown verge', (85, 101, 51), .98, 9, .12)
material('Faded road yellow', (196, 157, 74), .91, 26, .20, 16)
material('Concrete joints', (128, 124, 113), .9, 5, .125)
material('Patched asphalt edge', (67, 64, 61), .94, 6, .17)


def output(path):
    # Strip of swatches makes the original materials inspectable in glTF apps.
    positions, normals, uv, indices = [], [], [], []
    for i in range(len(materials)):
        positions.extend([(i, 0, 0), (i, 0, 1), (i+1, 0, 1), (i+1, 0, 0)])
        normals.extend([(0,1,0)] * 4)
        uv.extend([(0,0),(0,1),(1,1),(1,0)])
        indices.extend([0,1,2,0,2,3])
    p, n, u, idx = (view(np.asarray(data,dtype=dtype).tobytes(),target)
                    for data,dtype,target in ((positions,'<f4',34962),(normals,'<f4',34962),
                                              (uv,'<f4',34962),(indices,'<u2',34963)))
    accessors, primitives = [], []
    for i in range(len(materials)):
        start = len(accessors)
        accessors.extend([
            dict(bufferView=p, byteOffset=i*48, componentType=5126, count=4, type='VEC3',
                 min=[i,0,0],max=[i+1,0,1]),
            dict(bufferView=n, byteOffset=i*48, componentType=5126, count=4,type='VEC3'),
            dict(bufferView=u, byteOffset=i*32, componentType=5126, count=4,type='VEC2'),
            dict(bufferView=idx, byteOffset=i*12, componentType=5123, count=6,type='SCALAR',min=[0],max=[3]),
        ])
        primitives.append(dict(attributes=dict(POSITION=start,NORMAL=start+1,TEXCOORD_0=start+2),
                               indices=start+3,material=i))
    obj = dict(asset=dict(version='2.0', generator='PooLabVR PATCH-020'),
               scenes=[dict(nodes=[0])],scene=0,nodes=[dict(mesh=0)],meshes=[dict(primitives=primitives)],
               accessors=accessors,bufferViews=views,buffers=[dict(byteLength=len(binary))],
               images=images,textures=textures,materials=materials,samplers=[dict(minFilter=9987,magFilter=9729)])
    data = json.dumps(obj,separators=(',', ':')).encode()
    data += b' ' * (-len(data) % 4)
    header = struct.pack('<4sIII4s', b'glTF',2,28+len(data)+len(binary),len(data),b'JSON')
    path.write_bytes(header + data + struct.pack('<I4s',len(binary),b'BIN\0') + binary)


if __name__ == '__main__':
    output(Path(sys.argv[1]))
