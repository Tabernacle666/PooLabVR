"""Flat jersey separates. Run from the repository root with NumPy and SciPy.
One particle per visible vertex. Only placement uses the fitting envelope.
"""
from dataclasses import dataclass
from functools import lru_cache
from pathlib import Path
import struct
import numpy as np
from scipy.optimize import root as solve
from atelier import Pattern, lengths, at
from brume import atlas
from dress import unit, write_piece
from patterns import pitch, rib, plain, fold, tape_modulus
from streetwear import Tailor, sleeve, outline, Cut


@dataclass(frozen=True)
class Block:
    name: str
    front: int
    back: int
    length: int
    shoulder: int
    neck: int
    scoop: int
    sleeve: bool


# Finished dimensions in half-inch drafting squares, as in Atelier.
# Half front/back at underarm, high shoulder to hem, shoulder tip and neck
# measured from centre, front neck drop. Same blocks for every avatar.
tee=Block('lagon',14,12,32,10,5,5,True)
tank=Block('cerise',13,11,31,9,6,8,False)
# Both blocks share an eight-inch armhole depth and an inch of side taper.
depth=16
taper=2


def shoulder_line(c,half,i):
    # Align the neck endpoints and the shoulder tips on both paper panels.
    inner=half-(c.shoulder-c.neck)
    return np.sign(i)*np.interp(abs(i),[0,inner,half],[0,c.neck,c.shoulder])


def levels(c):
    # One-inch courses with half-inch turnbacks at the hem and neck.
    edge=c.length-depth
    return [0,*range(1,edge,2),*range(edge,c.length,2),c.length-1,c.length]


def panel(c,front):
    half=c.front if front else c.back
    # Match the shoulder seams stitch for stitch. No darts or bust inserts.
    x=np.arange(-half,half+1,dtype=float)
    edge=c.length-depth
    end=shoulder_line(c,half,x)
    u=np.minimum(1,abs(end)/c.neck)
    drop=(c.scoop if front else taper)*np.sqrt(1-u*u)
    slope=np.maximum(0,abs(end)-c.neck)/(c.shoulder-c.neck)
    rows=[]
    for j in levels(c):
        if j<=edge:
            width=half-taper*(1-j/edge)
            rows.append(np.column_stack((x*width/half,np.full_like(x,j))))
        else:
            s=(j-edge)/depth
            rows.append(np.column_stack((end+(x-end)*(1-s)**2,j-s*(drop+slope))))
    return np.array(rows)*pitch


class Envelope(Tailor):
    def __init__(self,folder):
        super().__init__(folder)
        # A nearest bust triangle can rotate or shrink between exports.
        # Transport the loose front on the rib cage for the donning frame
        # only. Keep all of the skin triangles for clearance and contacts.
        _,_,w,f=self.bodies[0]
        chest=((w[:,:4]==23)&(w[:,4:]!=0)).any(1)
        trunk=(w[:,0]==1)&~chest
        ids=np.flatnonzero(trunk[f].all(1))
        a,b,c=self.faces[ids].transpose(1,0,2)
        support=ids[np.argmax(np.linalg.norm(np.cross(b-a,c-a),axis=1))]
        self.faces=self.faces.copy()
        for i in np.flatnonzero(chest[f].any(1)):
            self.faces[i]=self.triangles[support]
            self.ids[i]=self.ids[support]

    @lru_cache(None)
    def trunk(self,y):
        # Bridge the hollow below the bust down to the free opening.
        # The shirt has no underband. Keep the actual armhole above it.
        if y>=self.apex:return super().trunk(y)
        edges=self.envelope(self.hem,self.chest_top)
        q=self.section(edges,y)[:,[0,2]]
        return outline(np.vstack([q,q*[-1,1]]))


class Jersey(Pattern):
    flat=True
    def __init__(self,c):
        super().__init__(Cut(c.name,rib),True,1)
        self.c=c

    def fitted(self):
        # Tailor.lay still clears the edges and the centres of the faces.
        # Neither that clearance nor the fitting surface is a paper chart.
        return self

    def quad(self,ids,xy,trim):
        field=0 if trim or not self.c.sleeve else 2
        for tri in ([0,1,2],[0,2,3]):
            self.faces.append([ids[k] for k in tri])
            self.rest.append(np.column_stack((xy[tri],np.zeros(3))))
            self.texture.append(atlas(field,self.repeat*xy[tri]))
            self.layers.append(fold if trim else plain)
            self.stock.append(self.material)
            self.limits.append(self.material.extension)

    def stitch(self,ids,field,plies,uv,ease,elastic):
        # streetwear.sleeve supplies the rolled location and topology.
        # The cut itself is one open sleeve with a matched cap seam.
        first,w,_=self.patches[-1]
        j,i=divmod((len(self.faces)-first)//2,w)
        self.quad(ids,self.cap[[j,j+1,j+1,j],[i,i,i+1,i+1]],plies==fold)


# Same bind-pose shoulder and underarm landmarks as streetwear.upper.
pit,shoulder=1.164,1.365
cuff=1.115


def wrap(b,p,front,i,j,half):
    # No height adjustment for cup size. Only initial positions are computed
    # here. A free hem can spend its length reaching over the bust.
    c=p.c
    t=abs(i)/half
    x_end=shoulder_line(c,half,abs(i))*pitch
    neck=c.neck*pitch
    u=min(x_end/neck,1.)
    edge=c.length-depth
    s=max(0,(j-edge)/depth)
    y=b.hem+(pit-b.hem)*j/edge if j<=edge else pit+(shoulder-pit)*s
    # Front and back meet at the pit and travel around the arm separately.
    cut=np.interp(s,[0,.22,.5,.75,1],[-.023,-.073,-.080,-.061,-.009]
                  if front else [-.023,.012,.036,.032,-.009])
    if y<=b.chest_top:
        x,z=b.arc(y,front,cut,t)
    else:
        x0=b.arc(b.chest_top,front,cut,t)[0]
        x=x0+(x_end-x0)*(y-b.chest_top)/(shoulder-b.chest_top)
        z1=-.009+(-c.scoop if front else taper)*pitch*np.sqrt(1-u*u)
        y,z=b.over_shoulder(x,y,shoulder,z1,front)
    x,z=np.array([x,z])+unit(np.array([x,z+.034]))*p.thickness
    if y<1.27 and x>.09:
        hit=b.sides(y,z)
        hit=hit[hit>0]
        if len(hit)>=3 and x<hit[-1]:x=min(x,hit[:2].mean())
    return [np.sign(i)*x,y,z]


def sleeve_chart(front,back,steps):
    # Ten-inch cuff, cut on the cross-grain. Walk both paper armholes,
    # rotating the tangent smoothly from the underarm through the crown.
    # Solve the two tangent amplitudes to close the sleeve seam exactly.
    width=20*pitch
    def arc(points,angle):
        ds=np.diff(lengths(points))
        t=(ds.cumsum()-ds/2)/ds.sum()
        theta=angle*np.sin(np.pi*t)
        return np.cumsum(ds[:,None]*np.column_stack((np.cos(theta),np.sin(theta))),axis=0)

    def close(angles):
        x,y=arc(front,angles[0])[-1]
        u,v=arc(back,angles[1])[-1]
        return [x+u-width,y-v]

    solution=solve(close,[np.pi/2,np.pi/2])
    if not solution.success:raise ValueError("Sleeve cap does not close")
    a=arc(front,solution.x[0])
    b=arc(back,solution.x[1])
    xy=np.vstack([[0.,0.],a,[width,0]+b[-2::-1]*[-1,1],[width,0.]])
    x,y=xy.T
    return np.array([np.column_stack((x,(pit-cuff+y)*s)) for s in np.linspace(0,1,steps+1)])


def column(b,p,front,i,half,chart):
    # Distribute the shoulder turn by distance along the cloth, not by
    # height. This avoids stacking rows in the armpit or stretching a
    # single row over the clavicle. No changes to the paper coordinates.
    c=p.c
    edge=c.length-depth
    points=np.array([wrap(b,p,front,i,j,half) for j in range(c.length+1)])
    track=points[edge:]
    d=lengths(track)
    # A scoop removes cloth from the top of the panel. Stretching its
    # shorter centre column all the way to the collar would preload the V
    # yarn and pull the entire front upward as soon as the shirt is donned.
    height=chart[-1,i+half,1]-edge*pitch
    if abs(i)<half-(c.shoulder-c.neck):
        reach=d[-1]*height/(depth*pitch)
    else:reach=d[-1]
    points[edge:]=at(track,d,np.linspace(0,reach,len(track)))
    return points[levels(c)]


def cut(b,c):
    p=Jersey(c)
    lines=[]
    edge=levels(c).index(c.length-depth)
    charts=[panel(c,f) for f in (True,False)]
    b.hem=shoulder-c.length*pitch
    b.trunk.cache_clear()
    # Shared side seams and shoulder tips. Use the same number of shoulder
    # intervals in both charts and distribute the remaining columns at neck.
    strap=c.shoulder-c.neck
    for front,half,paper in zip((True,False),(c.front,c.back),charts):
        rows=[]
        placement=np.stack([column(b,p,front,i,half,paper) for i in range(-half,half+1)],axis=1)
        for j in range(len(paper)):
            row=[]
            for i in range(-half,half+1):
                if not front and j<=edge and abs(i)==half:
                    v=lines[0][j][0 if i<0 else -1]
                elif not front and j==len(paper)-1 and abs(i)>=half-strap:
                    v=lines[0][-1][i+half if i<0 else i-half-1]
                else:v=p.node(placement[j,i+half])
                row.append(v)
            rows.append(row)
        lines.append(rows)
        p.patch(2*half,len(paper)-1)
        for j,(a,d) in enumerate(zip(rows,rows[1:])):
            for i in range(2*half):
                ids=[a[i],d[i],d[i+1],a[i+1]]
                xy=paper[[j,j+1,j+1,j],[i,i,i+1,i+1]]
                edge_trim=(j==0 or (j==len(paper)-2 and strap<=i<2*half-strap)
                           or (not c.sleeve and j>=edge and i in (0,2*half-1)))
                p.quad(ids if front else ids[::-1],xy if front else xy[::-1],edge_trim)
    if c.sleeve:
        steps=6  # same sleeve crown and hem subdivisions as the Artiste tee
        p.cap=sleeve_chart(charts[0][edge:,-1],charts[1][edge:,-1],steps)
        for side,k in ((1,-1),(-1,0)):
            seam=[r[k] for r in lines[0][edge:]]+[r[k] for r in lines[1][-2:edge:-1]]
            sleeve(p,b,seam,side,False,steps)
            p.cap=p.cap[:,::-1]
    return p


def bake(root):
    b=Envelope(root)
    for c in (tee,tank):
        p=cut(b,c)
        b.lay(p)
        with (root/('Lara17.'+c.name+'.xpbd')).open('wb') as out:
            out.write(struct.pack('<4sIf',b'XPT4',1,tape_modulus))
            write_piece(out,b,p,c.name,True)


if __name__=='__main__':
    bake(Path('art/social'))
