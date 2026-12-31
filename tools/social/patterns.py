"""Paper cuts in inches, converted to metres. Measurements are baked offline. Grain runs around the body.
An edge shared by two panels is a sewn seam, with independent rest metrics.
The measured donning map is independent of the rest data.
"""
from dataclasses import dataclass, replace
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

@dataclass(frozen=True)
class Recipe:
    name: str
    bottom: tuple
    upper: str
    height: int
    strap: int
    cols: int = 56
    cloth: tuple = (rib,rib)
    refinement: int = 1

    @property
    def grid(self):
        return pitch/inch/self.refinement

originals = (
    Recipe("Brume", (24,26,4,2), "soft", 6,strap=12),
    Recipe("Galbe", (23,26,5,3), "mould", 6,strap=11,cols=88,cloth=(swim,rib)),
)
# Bisect the drafting intervals in both directions. The same pattern,
# caliper per ply, shoulder span and elastic length apply to both cuts.
catalogue=originals+tuple(replace(r,name=r.name+" HD",refinement=2) for r in originals)
styles=tuple(r.name for r in catalogue)


class Cut:
    def __init__(self,material):
        self.material=material
        self.repeat=9
        self.turn=[]
        self.texture=[]
        self.tape=set()
        self.dressed, self.faces, self.rest, self.layers = [], [], [], []

    def node(self,position,t=None):
        self.turn.append(t)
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
        return self.node([start[0],y,start[1]],t)

    def quad(self,ids,points,plies,uv=None):
        # Independent corners on either side of a seam share a physical
        # vertex. A back or side panel must not collapse in projection.
        if uv is None:
            t=np.array([self.turn[i] for i in ids])
            t-=np.rint(t-t[0])
            uv=np.column_stack([t*self.around,[self.dressed[i][1]*self.repeat for i in ids]])
        uv=np.asarray(uv)+.5
        for tri in ([0, 1, 2], [0, 2, 3]):
            self.faces.append([ids[i] for i in tri])
            self.rest.append(np.array(points)[tri]*inch)
            self.layers.append(plies)
            self.texture.append(uv[tri])

    def strip(self, rows, length, plies, width=.5):
        # Rows go from attachment A to attachment B, transverse grain.
        for j,(lo,hi) in enumerate(zip(rows,rows[1:])):
            for i in range(len(lo)-1):
                step=length/(len(rows)-1)
                chart=np.array([[i,j],[i+1,j],[i+1,j+1],[i,j+1]])*[width,step]
                self.quad([lo[i],lo[i+1],hi[i+1],hi[i]],
                          np.column_stack([chart,np.zeros(4)]),plies,chart*(inch*self.repeat))

    def briefs(self, style, fit):
        # A continuous folded waistband is sewn to the upper row.
        waist,seat,rise,arch=style.bottom
        r=style.refinement
        mid=fit.high_hip(waist)
        worn=(mid-fit.crotch-pitch/2)/inch
        band=fit.relaxed(mid)
        self.around=round(seat*inch*self.repeat)
        cols=round(seat/style.grid/4)*4
        self.material=stretch
        rows=round(rise/style.grid)
        spans=np.linspace(seat,waist,rows+1)
        def leg(i,height=rise):
            t=min(i%cols,cols-i%cols)/cols
            return (height-(rise-arch))*np.sin(2*np.pi*t)**2
        rings=[]
        for j in range(rows+1):
            ring=[]
            for i in range(cols):
                y=fit.crotch+inch*(leg(i,worn)*(1-j/rows)+worn*j/rows)
                ring.append(self.wrap(fit,y,i/cols,base=mid-pitch/2 if j<rows else None))
            rings.append(ring)
        for b in range(1,r+1):
            rings.append([self.wrap(fit,mid+(b/r-.5)*pitch,i/cols) for i in range(cols)])
        for j in range(rows+r):
            for i in range(cols):
                k=(i+1)%cols
                def uv(col,row):
                    if j>=rows:
                        return [col*band/cols,(row-rows)*.5/r,0]
                    v=row/rows
                    # Join front and back at the two side seams.
                    panel=cols//2
                    centre=round((i+.5)/panel)*panel
                    return [(col-centre)*spans[row]/cols,
                            leg(col)*(1-v)+v*rise,0]
                if j>=rows:self.tape.update((len(self.faces),len(self.faces)+1))
                self.quad([rings[j][i],rings[j+1][i],rings[j+1][k],rings[j][k]],
                          [uv(i,j),uv(i,j+1),uv(i+1,j+1),uv(i+1,j)],
                          fold if j>=rows else plain)
        # Follow the available width between the two inner thigh sections
        # through the entire gusset, from the front seam to the back seam.
        gusset=round(2/style.grid)
        span=range(-gusset//2,gusset//2+1)
        front=[rings[0][i] for i in span]
        back=[rings[0][cols//2-i] for i in span]
        bridge=[front]
        y=fit.crotch-self.thickness
        walls=[]
        for side in (-1,1):
            _,eq=fit.thigh(y,side)
            walls.append(eq[eq[:,0]*side<0])
        steps=round(4/style.grid)
        for j in range(1,steps):
            t=j/steps
            row=[]
            for i,a,b in zip(span,front,back):
                x,_,z=(1-t)*self.dressed[a]+t*self.dressed[b]
                wall=walls[int(i>0)]
                width=np.max((wall[:,1]*z+wall[:,2])/abs(wall[:,0]))
                x=np.sign(i)*min(abs(x),width*abs(i)/(gusset/2))
                row.append(self.node([x-np.sign(i)*self.thickness*abs(i)/(gusset/2),y,z]))
            bridge.append(row)
        bridge.append(back)
        self.strip(bridge,4,fold,2/gusset)

    def upper(self, style, fit):
        mould=style.upper=="mould"
        r=style.refinement
        cols=style.cols*r
        front=cols//4
        height=style.height
        base=fit.apex-height/2*inch
        band=fit.relaxed(base-pitch/2)
        self.around=round(fit.tour(fit.apex)*inch*self.repeat)
        rows=round(height*inch/pitch*style.cols/56)*r
        def level(i,j):
            side=abs((i+front)%(2*front)-front)/front
            if front<=i<=3*front:
                return j/rows*(2+side)
            return j/rows*np.interp(side,[0.,r/front,.5,1],[2.375,5.,6.,3.])
        grid=[]
        for j in range(-r,rows+1):
            ring=[]
            for i in range(cols):
                y=base+(level(i,j)*inch if j>=0 else j*pitch/r)
                ring.append(self.wrap(fit,y,i/cols,base=max(base,fit.natural) if j>0 else None))
            grid.append(ring)
        def arc(i,j):
            # Two separate domed moulds, generated in their own material frames.
            # The dart opens towards the apex. Rest dihedrals retain the shape.
            u=(i%front)/front
            if i>0 and i%front==0:u=1.
            if i>=3*front:u=(i-3*front)/front
            v=j/rows
            chord=6.
            return [chord*u,level(i,j),
                    -2.25*np.sin(np.pi*u)*np.sin(np.pi*v)]
        for j in range(-r,rows):
            for i in range(cols):
                k=(i+1)%cols
                lo,hi=grid[j+r],grid[j+r+1]
                cup=j>=0 and (r<=i<front or 3*front<=i<cols-r)
                def uv(col,row):
                    if cup:return arc(col,row)
                    if j<0:return [col*band/cols,(row+r)*.5/r,0]
                    if i<r or i>=cols-r:
                        return [(col-i//r*r)*(.25+(2.25-.25)*(1-row/rows))/(2*r),
                                level(col,row),0]
                    return [(col-2*front)*(band/2)/(2*front),level(col,row),0]
                if j<0:self.tape.update((len(self.faces),len(self.faces)+1))
                self.quad([lo[i],hi[i],hi[k],lo[k]],
                          [uv(i,j),uv(i,j+1),uv(i+1,j+1),uv(i+1,j)],
                          shell if cup and mould else fold if mould or j<0 else plain)
        placed=np.asarray(self.dressed)
        for side in (-1,1):
            span=range(r+1)
            a=[grid[-1][side*(front//2)+i] for i in span]
            b=[grid[-1][2*front-side*(front//2)-i] for i in span]
            start,end=placed[a],placed[b]
            arc,d=fit.shoulder_path(start,end)
            length=style.strap
            steps=round(length*2)*r
            straps=[a]
            for j in range(1,steps):
                t=j/steps
                rail=(1-t)*start+t*end
                yz=np.array([np.interp(t*d[-1],d,axis) for axis in arc.T])
                rail[:,1:]+=yz-rail[:,1:].mean(0)
                k=np.searchsorted(d,t*d[-1])
                tangent=arc[k]-arc[k-1]
                normal=np.array([0,tangent[1],-tangent[0]])/np.linalg.norm(tangent)
                straps.append([self.node(p+normal*self.thickness) for p in rail])
            straps.append(b)
            # Front hem traverses +i on this edge. Reverse for consistent winding.
            self.strip([rail[::-1] for rail in straps],length,fold if mould else plain,.5/r)


def cut(style,top,fit):
    recipe=catalogue[style]
    p=Cut(recipe.cloth[0 if top else 1])
    if top:p.upper(recipe,fit)
    else:p.briefs(recipe,fit)
    return p
