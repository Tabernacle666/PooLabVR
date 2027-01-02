"""python tools/social/bake_identities.py /path/to/ICT-FaceKit/FaceXModel
Source: https://github.com/USC-ICT/ICT-FaceKit/tree/da5f95a607f5e6b37755b38d3385d7f2853732e5
MIT, see art/social/ICT-FaceKit-LICENSE.txt. Requires numpy and scipy.
Fit a continuous identity field to the Lara17 rig. No individual portraits.
"""
from pathlib import Path
import json
import struct
import sys
import numpy as np
from scipy.interpolate import RBFInterpolator
from scipy.spatial.distance import cdist

source = Path(sys.argv[1])
landmarks = json.loads((source/'vertex_indices.json').read_text())['idx_to_landmark_verts']

def mesh(name):
    with (source/(name+'.obj')).open() as f:
        return np.array([row.split()[1:4] for row in f if row.startswith('v ')], float)

# ICT eye centres and face ranges from FaceKit's topology table.
# Fit the head translation, rotation and scale to the same 62 mm eye baseline.
def eyes(x):
    return np.array([x[23021:24591].mean(0), x[21451:23021].mean(0)])

base = mesh('generic_neutral_mesh')
origin = eyes(base).mean(0)
scale = np.array([1,1,-1])*62/np.linalg.norm(np.diff(eyes(base),axis=0))
xyz = (base-origin)*scale
lm = xyz[landmarks]
# Correspondences on neutral Lara17, mm in packed coordinates, positive
# half mirrored across the sagittal plane. These are registration landmarks,
# not per-character parameters. Include the philtrum and closed lip seam.
anchors = {
    8:(0,1586,-140), 10:(29,1594,-129), 12:(53,1616,-97),
    14:(67,1650,-74),16:(72,1694,-73),
    22:(12,1712,-155),24:(37,1718,-142),26:(56,1708,-119),
    27:(0,1694,-158),30:(0,1664,-173),33:(0,1651,-164),
    35:(12,1653,-150),42:(16,1693,-135),45:(46,1694,-131),
    51:(0,1639,-165),54:(23,1629,-138),57:(0,1618,-159),62:(0,1629,-162)
}
a,b=[],[]
for i,point in anchors.items():
    for side in ([-1,1] if point[0] else [1]):
        mirror=np.array([side,1,1])
        a.append(lm[i]*mirror)
        b.append(point*mirror)
# Fix the high forehead in the eye frame, above the brow correspondences.
for x in (-31,0,31):
    a.append([x,1749-1693.85,-151+129])
    b.append([x,1749,-151])
register=RBFInterpolator(np.array(a),np.array(b),kernel='thin_plate_spline')
# Cover the facial surface at the spacing of the annotated upper lip.
# Use the same field on both sides of every physical and expression seam.
skin = xyz[:11248]
radius=np.linalg.norm(lm[49]-lm[50])
face=(np.abs(skin[:,0])<=lm[16,0])&(skin[:,1]>=lm[8,1])&(skin[:,1]<=1749-1693.85)&(skin[:,2]<=lm[16,2])
ids=list(landmarks[:60])
dist=cdist(skin,skin[ids]).min(axis=1)*face
while dist.max()>radius:
    i=dist.argmax()
    ids.append(i)
    dist=np.minimum(dist,np.linalg.norm(skin-skin[i],axis=1))
# Uniformly condition the scan distribution on Lara's ocular rig, neutral
# mouth closure and jaw/cheek proportion. Keep her neutral as the centre.
modes=[]
for i in range(100):
    sample=mesh(f'identity{i:03}')
    mid=eyes(sample).mean(0)
    v=(sample-mid)*scale
    # Align the eye baseline and remove roll/yaw, keeping depth variation.
    axis=np.diff(eyes(v),axis=0)[0]
    ex=axis/np.linalg.norm(axis)
    ez=np.cross(ex,[0,1,0])
    ez/=np.linalg.norm(ez)
    v=v@np.array([ex,np.cross(ez,ex),ez]).T
    modes.append(v-xyz)
delta=np.array(modes)
def difference(i,j,component):
    return delta[:,landmarks[i],component]-delta[:,landmarks[j],component]
constraints=np.array([
    np.array([np.diff(eyes(d),axis=0)[0,0] for d in delta]),
    difference(62,66,1), difference(62,66,2),
    difference(12,4,0)-(anchors[12][0]/anchors[14][0])*difference(14,2,0)
])
condition=np.eye(len(modes))-np.linalg.pinv(constraints)@constraints
# Bake the cubic polyharmonic spline solve once. Runtime needs one linear
# combination of these coefficients per new identity, not per frame.
points=(register(skin[ids])-[0,1693.85,-129])/62
affine=np.column_stack([np.ones(len(ids)),points])
kernel=np.block([[cdist(points,points)**3,affine],[affine.T,np.zeros((4,4))]])
values=(condition@delta[:,ids].reshape(len(modes),-1)).reshape(len(modes),len(ids),3)
weights=np.linalg.solve(kernel,np.pad(values.transpose(1,0,2).reshape(len(ids),-1),((0,4),(0,0))))
with open('art/social/Lara17.identity','wb') as f:
    f.write(struct.pack('<4sII',b'ICT1',len(ids),len(modes)))
    points.astype('<f8').tofile(f)
    weights.astype('<f8').tofile(f)
