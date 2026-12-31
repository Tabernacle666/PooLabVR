"""Paper cuts in inches, converted to metres. Measurements are baked offline. Grain runs around the body.
An edge shared by two panels is a sewn seam, with independent rest metrics.
The measured donning map is independent of the rest data.
"""
from dataclasses import dataclass
import numpy as np

inch = .0254
pitch = inch/2                  # drafting grid, half-inch squares
# SI tangents at zero extension and rest bending stiffness from Wang et al.
# Calipers in mm are garment specifications, independent of flexural stiffness.
@dataclass(frozen=True)
class Material:
    name: str
    density: float
    mm: float
    tensor: tuple
    bend: tuple
    # Declared working extension in percent, across and along the grain.
    # Sources and correspondence to the Wang swatches in docs/social/Hair02.md.
    extension: tuple

rib=Material("rib",.276,.65,(42.871021,-.234556,65.166023,83.175644),(46.237591,30.015930,32.243889),(100,20))
swim=Material("swim",.204,.55,(47.971176,6.834521,104.615456,60.773663),(60.237942,58.803211,51.018833),(50.80,58.24))
plain, fold, shell = 1, 2, 3
# Bound elastics share the extension of the shorter of tape and casing.
waist_extension=125
# Balaji Super Spandex, lower specified pull at 50% extension per cm
# of width. Convert gram-force to N, then to membrane stiffness in N/m.
tape_modulus=.240*9.80665/(.01*.50)
stretch=Material("stretch",rib.density,rib.mm,rib.tensor,rib.bend,rib.extension)

class Cut:
    def __init__(self,material):
        self.material=material
        self.repeat=9
        self.texture=[]
        self.tape=set()
        self.dressed, self.faces, self.rest, self.layers = [], [], [], []

    def node(self,position):
        self.dressed.append(np.array(position))
        return len(self.dressed)-1

    @property
    def thickness(self):
        return self.material.mm/1000

    def wrap(self,fit,y,t,*,base=None):
        p,d,c=fit.contour(y,base)
        a=np.array([np.interp(t*d[-1],d,axis) for axis in p.T])-c
        outward=a/np.linalg.norm(a)
        start=c+a+outward*(self.thickness*shell/2)
        return self.node([start[0],y,start[1]])
