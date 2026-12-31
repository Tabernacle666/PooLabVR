"""Lara17 street clothes. Draft in metres, sew on the reference body and
export XPD4/DRP1. Run from the repo root with NumPy and SciPy.
"""
from dataclasses import dataclass, replace
from functools import lru_cache
from io import BytesIO
from pathlib import Path
from types import SimpleNamespace
import struct
import numpy as np
from scipy.spatial import ConvexHull, cKDTree
from atelier import Block, Pattern, at, lengths, edge_uv
from brume import waist_ease, detail as shirt_detail
from dress import unit, write_piece, mannequin
from patterns import Material, rib, plain, fold, tape_modulus, waist_extension

@dataclass(frozen=True)
class Cut:
    name: str
    cloth: Material

# Wang et al., 11oz Black Denim, origin and b0. Same stretch cotton
# foundation under the cord pile. Calipers are design specifications.
denim=Material('denim',.324,1.,(205.352005,10.234077,1013.88629,53.387184),
               (64.196457,73.384567,96.951576),(15,0))
cord=replace(denim,name='cord',mm=1.6)
knit=replace(rib,name='cable',mm=2.2)
pi=np.pi
rise_offset=.030  # requested change of donning height, metres

def slices(tri):
    a=tri.reshape(-1,3)
    b=np.roll(tri,-1,axis=1).reshape(-1,3)
    up=a[:,1]<b[:,1]
    return a[up],b[up]

def outline(points):
    q=points[ConvexHull(points).vertices]
    return np.vstack([q,q[0]])

def polar(poly,angle):
    c=(poly.min(0)+poly.max(0))/2
    ray=np.array([np.sin(angle),-np.cos(angle)])
    return intersect(poly,c,ray)

def intersect(poly,c,ray):
    # Intersect a radial line with the support planes of the convex section.
    delta=np.diff(poly,axis=0)
    n=delta[:,::-1]*[1,-1]
    ok=n@ray>0
    d=np.sum((poly[:-1]-c)*n,axis=1)[ok]/(n[ok]@ray)
    return c+d.min()*ray

class Tailor(Block):
    def __init__(self,root):
        super().__init__(root)
        torso,legs,head=list(mannequin(root))
        _,x,w,f=torso
        arm=np.isin(w[:,0],[13,14,15,35])
        self.arm_edges=slices(x[0][f[arm[f].any(1)]])
        # Forearm / hand overlap in the bind rig gives the wrist window.
        joint=x[0][(w[:,:4]==15).any(1)&(w[:,:4]==14).any(1),1]
        self.wrist=min(np.unique(joint),key=lambda y:lengths(self.limb(y,True))[-1])
        self.body_edges=slices(np.concatenate([self.faces,head[1][0][head[3]]]))
        # Unlike the bust block, the initial dressing frame includes arms
        # and neck. The paper measurements above still exclude the arms.
        self.faces=self.triangles
        self.ids=[(a,b,c,g) for g,_,_,fs in (torso,legs,head) for a,b,c in fs.tolist()]
        self.near=self.skin_tree
        self.chest_top=x[0][w[:,0]==23,1].max()
        # Sagittal sections cross the split between the animated face file
        # and the torso. Use every shoulder triangle, including the arm.
        self.shoulder_edges=slices(self.triangles[:,:,[1,0,2]])
        a=self.triangles.reshape(-1,3)
        c=np.roll(self.triangles,-1,axis=1).reshape(-1,3)
        up=(a[:,1]<=self.chest_top)&(c[:,1]>self.chest_top)
        down=(c[:,1]<=self.chest_top)&(a[:,1]>self.chest_top)
        def level(a,c):
            return (a+(c-a)*((self.chest_top-a[:,1])/(c[:,1]-a[:,1]))[:,None])[:,[1,0,2]]
        u,v=level(a[up],c[up]),level(c[down],a[down])
        left=u[:,1]<v[:,1]
        self.root_edges=np.where(left[:,None],u,v),np.where(left[:,None],v,u)

    @lru_cache(None)
    def cap(self,x):
        yz=self.section(self.shoulder_edges,x)[:,[0,2]]
        # Intersect with the horizontal chest seam before taking the
        # hull so the bust cannot bridge the hollow below the collar.
        yz=yz[(yz[:,0]>=self.chest_top)&(yz[:,0]<=self.neck[0])]
        return outline(np.vstack([yz,self.section(self.root_edges,x)[:,[0,2]]]))

    def over_shoulder(self,x,y,end,z1,front):
        # Roll the shoulder over the combined section instead of drawing
        # a straight chord from the chest to the top seam inside the body.
        root=self.chest_top
        centre=np.array([root,-.009])
        side=-1 if front else 1
        stop=np.arctan2(abs(z1-centre[1]),end-root)
        a=side*(pi/2+(stop-pi/2)*(y-root)/(end-root))
        return intersect(self.cap(float(x)),centre,np.array([np.cos(a),np.sin(a)]))

    def lay(self,p):
        super().lay(p)
        if not p.top:
            # Only the waistband was drafted on a higher section. Keep its
            # new width instead of expanding it on the original lower hip.
            belt=np.array(p.waist[-p.res-1:])
            p.placement[belt]=np.asarray(p.dressed)[belt]
            p.placement[:,1]+=rise_offset
            return
        if p.res!=1:return
        # Use the fitted skin sections as the paper reference, before
        # allowing for sag across straight mechanical edges.
        fitted=p.fitted()
        p.dressed,p.rest=fitted.dressed,fitted.rest
        # On a convex shoulder the chord can enter the body even with
        # both endpoints clear. Carry the largest local clearance needed
        # at a midside or centroid back to its incident corners. Only the
        # initial frame changes. The paper chart is never projected.
        tri=np.asarray(p.faces)
        edges=np.unique(np.sort(np.vstack([tri[:,[i,(i+1)%3]] for i in range(3)]),axis=1),axis=0)
        radius=np.zeros(len(p.dressed))
        for ids in tri.T:
            np.maximum.at(radius,ids,p.thickness*np.asarray(p.layers)/2)
        delta=np.zeros_like(p.placement)
        # Include all thirds used by the HD sewing chart. A midpoint
        # alone can miss a curved contact close to a seam endpoint.
        stations={.5}|{i/shirt_detail for i in range(1,shirt_detail)}
        samples=[(edges,(1-t,t)) for t in sorted(stations)]
        samples.append((tri,(1/3,1/3,1/3)))
        for ids,w in samples:
            centres=np.einsum('ijk,j->ik',p.placement[ids],w)
            # Distance to a vertex bounds the possible sag at the centre.
            span=np.linalg.norm(p.placement[ids]-centres[:,None],axis=2).max(1)
            close=self.skin_tree.query(centres)[0] <= span+radius[ids].max(1)+self.face_radius.max()
            ids,centres=ids[close],centres[close]
            probe=SimpleNamespace(dressed=centres,patches=p.patches,
                thickness=p.thickness,faces=np.arange(len(ids))[:,None],
                layers=2*radius[ids].max(1)/p.thickness)
            super().lay(probe)
            shift=probe.placement-centres
            distances=np.linalg.norm(shift,axis=1)
            for k in np.argsort(distances):
                if distances[k]==0:continue
                ix=ids[k]
                replace=np.linalg.norm(delta[ix],axis=1)<distances[k]
                delta[ix[replace]]=shift[k]
        p.placement+=delta

    @lru_cache(None)
    def limb(self,y,arm):
        q=self.section(self.arm_edges if arm else self.edges,y)
        return outline(q[q[:,0]>0][:,[0,2]])

    @lru_cache(None)
    def trunk(self,y):
        q=self.section(self.body_edges,y)[:,[0,2]]
        q=outline(np.vstack([q,q*[-1,1]]))
        return q

    def arc(self,y,front,end,t):
        # From centre front/back to the armhole on a taut tape. Stop where
        # it enters the arm, well before the silhouette of the deltoid.
        q=self.trunk(y)
        v=q[:-1]
        k=(v[:,1].argmin() if front else v[:,1].argmax())
        if v[k,0]<0:k=np.argmin(np.linalg.norm(v-v[k]*[-1,1],axis=1))
        v=np.roll(v,-k,axis=0)
        if not front:v=np.vstack([v[0],v[:0:-1]])
        v=v[:np.where(v[:,0]<0)[0][0]]
        # Clip along the path at the requested depth.
        ids=np.where((v[:,1]>=end) if front else (v[:,1]<=end))[0]
        if len(ids) and ids[0]:
            i=ids[0]
            v=v[:i+1].copy()
            v[-1]=v[-2]+(v[-1]-v[-2])*((end-v[-2,1])/(v[-1,1]-v[-2,1]))
        if v[0,0]>0:v=np.vstack([[0,v[0,1]],v])
        d=lengths(v)
        return at(v,d,t*d[-1])

def join(p,rows,field,periods,ys,finish,*,closed=True):
    n=len(rows[0])-(not closed)
    p.patch(n,len(rows)-1)
    for j,(lo,hi) in enumerate(zip(rows,rows[1:])):
        for i in range(n):
            k=(i+1)%len(lo)
            ids=[lo[i],hi[i],hi[k],lo[k]]
            f,plies,ease,elastic=finish(i,j,field)
            uv=edge_uv(i*periods/n,(i+1)*periods/n,ys[j],ys[j+1])
            p.stitch(ids,f,plies,uv,ease,elastic)

def sleeve(p,b,seam,sign,long,steps):
    r=p.res
    m=len(seam)
    # Walk the armhole from the underarm over the front shoulder to the
    # crown and back. The outer half of the cap has the longer seam.
    # The flare starts at the narrowest wrist section. The hem crosses
    # the base of the hand, including the thumb, 30 mm below the wrist.
    wrist=b.wrist
    hem=wrist-.030 if long else 1.115
    armpit=p.dressed[seam[0]][1]
    rows=[seam]
    crown=4*r
    for j in range(1,steps*r+1):
        row=[]
        for i,id in enumerate(seam):
            a=2*pi*i/m
            s=j/crown
            start=p.dressed[id]
            if s<1:
                # Roll the sleeve head over the actual shoulder. Ease in
                # the crown before descending to the biceps line.
                y=start[1]+(1.153-start[1])*(1-np.cos(s*pi/2))
                angle=a-pi/2
                q=polar(b.limb(1.153,True),angle)
                side=(1-np.cos(a))/2
                xz=start[[0,2]]*[sign,1]
                xz+=(q-xz)*np.sin(s*pi/2)
                xz+=np.array([side,-np.sin(a)])*.019*np.sin(s*pi)
                x,z=xz
            else:
                y=1.153+(hem-1.153)*(j-crown)/(steps*r-crown)
                ray=np.array([-np.cos(a),-np.sin(a)])
                x,z=polar(b.limb(y,True),a-pi/2)
                if long:
                    # One knit caliper of ease down the arm. At the wrist
                    # open into a short bell following the palm itself.
                    opening=max(0,(wrist-y)/(wrist-hem))
                    ease=p.thickness+.010*opening**2
                else:ease=np.interp(y,[hem,1.153],[.010,.004])
                x,z=np.array([x,z])+ray*(ease+p.thickness/2)
            row.append(p.node([sign*x,y,z]))
        rows.append(row)
    if sign<0:rows=[row[:1]+row[:0:-1] for row in rows]
    def finish(i,j,field):
        if j<r:return (1 if long else 2,fold,1.,False)
        return field,plain,1.,False
    join(p,rows[::-1],0 if long else 2,2,np.linspace(0,(armpit-hem+.08)*9,len(rows)),finish)

class Shirt(Pattern):
    def __init__(self,style,r):
        super().__init__(style,True,r)
        self.panels=[]

    def stitch(self,*args):
        self.panels.append(args)
        super().stitch(*args)

    def fitted(self):
        # Unfold the measured path over the shoulders. Cutting the shorter
        # chord and moving just the initial positions preloads the seam.
        cut=Pattern(self.style,True,self.res)
        cut.patches=self.patches
        cut.dressed=list(self.placement)
        for panel in self.panels:cut.stitch(*panel)
        return cut

    def bind(self,grid):
        # Preserve the cloth's sewing coordinates, with only outward
        # curvature in the normal of the actual supporting triangle.
        # Independent fine/coarse fits could leave the visible shirt
        # several millimetres inside a perfectly supported shoulder.
        links=super().bind(grid)
        indices=np.frombuffer(links,dtype=[('face','<u4'),('u','<f4'),('v','<f4')])
        a,b,c=grid.placement[np.asarray(grid.faces)[indices['face']]].transpose(1,0,2)
        base=a+(b-a)*indices['u'][:,None]+(c-a)*indices['v'][:,None]
        normal=unit(np.cross(b-a,c-a))
        rise=np.sum((np.asarray(self.dressed)-base)*normal,axis=1)
        self.dressed=list(base+normal*np.maximum(0,rise)[:,None])
        return links

def upper(b,style,r,w=13,h=8,depth=9):
    p=Shirt(style,r)
    long=style.name=='intello'
    field=0 if long else 2
    # Front and back share the side seams below the armhole. More paper
    # crosses the front than the back, even at the same shoulder width.
    panels=[]
    for front in (True,False):
        half=(w if front else w-5)*r
        neck=half-5*r
        rows=[]
        for j in range((depth+h)*r+1):
            row=[]
            for i in range(-half,half+1):
                if not front:
                    if j<=depth*r and abs(i)==half:
                        row.append(panels[0][j][0 if i<0 else -1])
                        continue
                    if j==(depth+h)*r and abs(i)>=neck:
                        row.append(panels[0][j][i+(5*r if i>0 else -5*r)+w*r])
                        continue
                t=abs(i)/half
                u=min(abs(i)/neck,1)
                # The front hem rises over the bust. Leave a deep, wide
                # scoop on the tee and a circular seam on the sweater.
                low=b.band-(.039 if long else .030)+(.012 if front else 0)*(1-t*t)
                # Two thicknesses have to fit between arm and chest.
                # At 1164 mm the narrowest lateral gap is still 6 mm.
                pit=1.164
                end=1.365
                if abs(i)<neck:
                    if long:end+=.012*(1-u*u)
                    elif front:end-=.170*np.cos(pi*u/2)**1.5
                    else:end-=.026*(1-u*u)
                pivot=pit+.048*(1-t*t) if long else pit-.009*(1-u*u)
                if j<=depth*r:
                    y=low+(pivot-low)*j/(depth*r)
                    s=0
                else:
                    s=(j-depth*r)/(h*r)
                    y=pivot+(end-pivot)*s
                # Side seam at the centre of the measured armpit.
                cut=np.interp(s,[0,.22,.5,.75,1],[-.023,-.073,-.080,-.061,-.009]
                              if front else [-.023,.012,.036,.032,-.009])
                x,z=b.arc(y,front,cut,t)
                if s>0:
                    # Shoulder seam ends at the sleeve crown. Blend to
                    # the neck circumference in the last rows only.
                    collar=.048 if long else .076
                    target=collar+(.119-collar)*(abs(i)-neck)/(half-neck)
                    if abs(i)<neck:
                        target=collar*np.sin(u*pi/2)
                        z1=-.009+(-.060 if front else .030)*np.cos(u*pi/2)
                    else:z1=-.009
                    # Keep the cutout on the front of the bust while
                    # narrowing its width toward the neck.
                    if y>b.chest_top:
                        a=(y-b.chest_top)/(end-b.chest_top)
                        x0=b.arc(b.chest_top,front,cut,t)[0]
                        x=x0+(target-x0)*a
                        y,z=b.over_shoulder(x,y,end,z1,front)
                    elif not long and front and u<1:
                        # Blend into the scoop along the measured tape.
                        # X and Z must travel together around the section.
                        factor=max(0,(b.chest_top-y)/(b.chest_top-pivot))
                        x,z=b.arc(y,front,cut,t+(target/.119-t)*s*factor)
                allowance=p.thickness+(.003 if long else .001)
                x,z=np.array([x,z])+unit(np.array([x,z+.034]))*allowance
                if y<1.27 and x>.09:
                    hit=b.sides(y,z)
                    hit=hit[hit>0]
                    if len(hit)>=3 and x<hit[-1]:
                        x=min(x,(hit[0]+hit[1])/2)
                row.append(p.node([np.sign(i)*x,y,z]))
            rows.append(row)
        panels.append(rows)
        n=2*half
        p.patch(n,len(rows)-1)
        for j,(lo,hi) in enumerate(zip(rows,rows[1:])):
            for i in range(n):
                k=i if front else n-i-1
                ids=[lo[k],hi[k],hi[k+1],lo[k+1]]
                if not front:ids=ids[::-1]
                hem=j<(2 if long else 1)*r
                binding=j>=(depth+h-1)*r and half-neck<=k<half+neck
                xy=np.asarray([p.dressed[v] for v in ids])[:,:2]
                print_area=(not long and front and abs(i+.5-half)<7*r and
                            xy[:,1].mean()<1.213 and not hem)
                kind=1 if long and (hem or binding) else 3 if print_area else field
                if print_area:
                    uv=(xy-[0,1.105])/[.285,.103]+[.5,0]
                else:
                    uv=edge_uv(i/r/6,(i+1)/r/6,j/r/6,(j+1)/r/6)
                if binding and not long:
                    kind=3
                    uv=edge_uv(i/6,(i+1)/6,.952+(j%r)*.042/r,.952+(j%r+1)*.042/r)
                p.stitch(ids,kind,fold if hem or binding else plain,uv,
                         waist_ease if hem else 1.,hem)
    front,back=panels
    for side in (-1,1):
        k=0 if side<0 else -1
        seam=[row[k] for row in front[depth*r:]]+[row[k] for row in back[-2:depth*r:-1]]
        sleeve(p,b,seam,side,long,19 if long else 6)
    if long:
        # The turnback is part of the neck opening, with a double caliper
        # and the fold standing proud of the seam.
        ring=front[-1][5*r:-5*r-1]+back[-1][::-1][5*r:-5*r-1]
        rows=[ring]
        for j in range(1,3*r+1):
            s=j/(3*r)
            row=[]
            for id in ring:
                x,y,z=p.dressed[id]
                roll=.006*np.sin(s*pi)
                x,z=np.array([x,z])+unit(np.array([x,z+.030]))*roll
                row.append(p.node([x,y+(1.413-y)*s,z-.014*s*max(0,-z/.070)]))
            rows.append(row)
        join(p,rows,1,3,np.linspace(0,.45,len(rows)),lambda i,j,f:(f,fold,1.,False))
    return p

def trousers(b,style,r,n=16,height=3,bridge=4,leg=20):
    p=Pattern(style,False,r)
    long=style.name=='intello'
    fabric=0 if long else 1
    n*=r
    height*=r
    bridge*=r
    seat=b.saddle-.016
    # Open fly, contoured waistband. The centre front sits 25 mm below
    # the back. Do not size a button closure as a pull-on elastic.
    def rise(t):
        return b.saddle+(.113 if long else .139)-.0125*np.cos(2*pi*t)
    rows=[]
    for j in range(height+1):
        row=[]
        for i in range(n):
            t=i/n
            y1=rise(t)-.033
            y=seat+(y1-seat)*j/(height-r) if j<=height-r else y1+(j-height+r)*.033/r
            # Recut only the folded 33 mm band at the new wearing height.
            # The rise, fork and both legs retain their original pattern.
            section=y+rise_offset if j>=height-r else y
            x,_,z=b.ring(section,t,.003+p.thickness)
            row.append(p.node([x,y,z]))
        rows.append(row)
    count=6
    # Share the available crosswise draw between initial tension and
    # movement in equal ratios. The existing tape follows the U yarn.
    draw=1+min(p.material.extension[0],waist_extension)/100
    belt_ease=1/np.sqrt(draw)
    def finish(i,j,f):
        band=j>=height-r
        return f,fold if band else plain,belt_ease if band else 1.,band
    join(p,rows,fabric,count,np.linspace(0,(rise(.25)-seat)*9,height+1),finish)
    p.waist=rows
    p.seam('belt',rows[-1]+rows[-1][:1])
    p.legs=[]
    # One inseam from the back fork to the fly. Both legs use these
    # exact vertices in opposite directions. No extra gusset underneath.
    a,c=p.dressed[rows[0][0]],p.dressed[rows[0][n//2]]
    centre=[p.node(c+(a-c)*i/bridge) for i in range(1,bridge)]
    for side in (1,-1):
        seam=[rows[0][i*side] for i in range(n//2+1)]+centre
        m=len(seam)
        limb=[seam]
        for j in range(1,leg*r+1):
            row=[]
            for i in range(m):
                angle=np.interp(i,[0,n//2,m],[-pi/4,pi*1.25,pi*1.75])
                # The cutoffs rise at the side seam and keep more cloth
                # behind. The trouser stacks slightly over the instep.
                end=.088 if long else .724+.019*np.sin(angle)+.010*np.cos(angle)
                if not long:
                    # Raw edge, cut through the weft on a bias.
                    end+=.0025*np.cos(9*angle)+.0012*np.sin(23*angle)
                y=seat+(end-seat)*j/(leg*r)
                poly=b.limb(y,False)
                q=polar(poly,angle)
                c0=(poly.min(0)+poly.max(0))/2
                ray=np.array([np.sin(angle),-np.cos(angle)])
                if long:
                    # Straight grain below the knee, opening to a bootcut
                    # from a fitted thigh. Hem circumference is 39 cm.
                    flare=np.interp(y,[end,.43,.49],[.39/(2*pi),.30/(2*pi),0.])
                    opening=c0+ray*flare
                    ease=np.interp(y,[end,.30,.49,.62,seat],[.016,.011,.007,.005,.003])
                    q+=ray*ease
                    if np.linalg.norm(q-c0)<flare:q=opening
                    q+=ray*.003*np.cos(90*y+2*angle)*np.interp(y,[end,end+.02,.23],[0,1,0])
                else:
                    q+=ray*np.interp(y,[end,seat],[.009,.003])
                # Meet the common fork, then follow the individual thigh.
                d=p.dressed[seam[i]][[0,2]]*[side,1]
                q+=np.maximum(0,1-j/r)*(d-q)
                q[0]=max(q[0],p.thickness)
                row.append(p.node([side*q[0],y,q[1]]))
            limb.append(row)
        p.legs.append(limb)
        if side<0:limb=[row[:1]+row[:0:-1] for row in limb]
        def hem(i,j,f):
            return f,fold if long and j<r else plain,1.,False
        join(p,limb[::-1],fabric,count*m/n,np.linspace((end-seat)*9,0,len(limb)),hem)
    return p


class Finish:
    """Dress the HD shell only. Reuse the sewing chart of the nearest
    corner on the same panel, including at an open tear or pocket lip.
    """
    def __init__(self,p,bindings):
        self.p=p
        self.base=np.array(p.placement)
        self.links=list(struct.iter_unpack('<Iff',bindings))
        self.waist=np.array(p.waist)
        self.shorts=p.style.name=='artiste'
        self.skip=set()
        self.length=p.seams['belt']
        self.height=np.ptp(self.base[self.waist[:,0],1])
        self.thread=replace(p.material,mm=.48)
        self.steel=replace(p.material,mm=.85)

    def point(self,t,v,lift,chart=None):
        # Bilinear on the fitted HD panel. v runs up the hips and down
        # the legs. Never let a trim bind to a nearby opposite leg.
        a=self.waist if chart is None else chart
        m,n=a.shape
        x,y=(t%1)*n,np.clip(v,0,1)*(m-1)
        i,j=int(x)%n,min(int(y),m-2)
        u,w=x-int(x),y-j
        ids=a[j:j+2][:,[i,(i+1)%n]]
        q=self.base[ids]
        lo,hi=q[:,0]*(1-u)+q[:,1]*u
        tangent=(q[0,1]-q[0,0])*(1-w)+(q[1,1]-q[1,0])*w
        normal=unit(np.cross(hi-lo,tangent))
        if chart is not None and a[0,1]==self.waist[0,1]:normal=-normal
        pos=lo+(hi-lo)*w+normal*lift
        return pos,ids[int(w>.5),int(u>.5)]

    def node(self,q,ref):
        self.links.append(self.links[ref])
        return self.p.node(q)

    def fabric(self,ids,kind,uv,stock):
        self.p.panel(ids,stock,plain,stock.extension,1,kind,uv)

    def ribbon(self,points,width,lift,kind=2,*,chart=None,thread=False):
        xy=np.array(points)
        metric=np.array([self.length,self.height]) if chart is None else np.array([.38,.07 if self.shorts else .71])
        line=xy*metric
        d=lengths(line)
        grad=unit(np.gradient(line,axis=0))
        rail=grad[:,::-1]*[1,-1]*width/2/metric
        h=np.broadcast_to(lift,(len(line),))
        rows=[]
        for pos,side,z in zip(xy,rail,h):
            rows.append([self.node(*self.point(*(pos+sign*side),z,chart)) for sign in (-1,1)])
        stock=self.thread if kind==2 else self.steel if kind==3 else self.p.material
        for j,(a,b) in enumerate(zip(rows,rows[1:])):
            v,w=(.46,.54) if thread else (0,1)
            uv=edge_uv(d[j]*9,d[j+1]*9,v,w)
            self.fabric([a[0],a[1],b[1],b[0]],kind,uv,stock)

    def button(self,t,v,radius):
        # Domed button or rivet. Keep all of it on one supporting
        # triangle so its brass rim cannot stretch into an oval.
        q,ref=self.point(t,v,self.p.thickness+.001)
        x=unit(self.point(t+.001,v,0)[0]-self.point(t-.001,v,0)[0])
        y=unit(self.point(t,v+.001,0)[0]-self.point(t,v-.001,0)[0])
        z=unit(np.cross(y,x))
        y=np.cross(x,z)
        a=np.arange(16)*pi/8
        circle=np.stack([np.cos(a),np.sin(a)],axis=1)
        prev=None
        for k,lift in [(1.,0),(.92,.23),(.75,.29),(.04,.22)]:
            ring=[self.node(q+radius*(k*(u*x+w*y)+z*lift),ref) for u,w in circle]
            uv=.5+.48*circle*k
            if prev is not None:
                for i in range(len(ring)):
                    j=(i+1)%len(ring)
                    corners=[tex[i],uv[i],uv[j],tex[j]]
                    self.fabric([prev[i],ring[i],ring[j],prev[j]],3,corners,self.steel)
            prev,tex=ring,uv

    def waist_details(self):
        r=self.p.res
        band=1-r/(len(self.waist)-1)
        z=self.p.thickness+.0005
        fabric=int(self.shorts)
        # Two rows of topstitching. A raised belt carrier spans the
        # closed waistband at each front, rear side and centre back.
        for v in (band+.018,.977):
            self.ribbon([(t,v) for t in np.linspace(0,1,len(self.waist[0])+1)],.003,z)
        s=np.linspace(0,1,9)
        for t in (-.34,-.085,.085,.34,.5):
            axis=[(t,(band-.055)+(.99-band+.055)*u) for u in s]
            depth=z+.001+.004*np.sin(pi*s)
            self.ribbon(axis,.011,depth,fabric)
            for offset in (-.0036,.0036):
                self.ribbon([(x+offset/self.length,y) for x,y in axis],.0013,depth+z/2)
        # Fly facing, curved J seam, metal teeth and pull tab.
        self.ribbon([(-.009,v) for v in np.linspace(.16,band,14)],.015,z,fabric)
        fly=[(.041,v) for v in np.linspace(band,.255,10)]
        fly+=[(.041*np.cos(a),.255-.116*np.sin(a)) for a in np.linspace(0,pi/2,8)[1:]]
        self.ribbon(fly,.0035,z)
        self.ribbon([(.002,v) for v in np.linspace(.16,band,13)],.004,z+.0006,3)
        for v in np.linspace(.17,band-.025,21):
            self.ribbon([(-.003,v),(.007,v+.005)],.0016,z+.0012,3)
        self.ribbon([(.002,band-.01),(.006,band-.061),(.009,band-.099)],.005,z+.0024,3)
        self.button(.002,(band+1)/2,.008)
        for side in (-1,1):
            # Curved hip pockets, copper rivets and watch pocket.
            mouth=[(side*(.108+.122*(1-np.cos(a))),band-.249*np.sin(a))
                   for a in np.linspace(0,pi/2,18)]
            self.ribbon(mouth,.008,z,fabric)
            self.ribbon(mouth,.004,z+.001)
            for t,v in (mouth[0],mouth[-1]):self.button(t,v,.0029)
            if side==1:
                coin=[(.142+.064*u,band-.063-.016*u) for u in s]
                self.ribbon(coin,.007,z,fabric)
                self.ribbon(coin,.003,z+.001)
            # Patch pockets. Sew the folded top, angled sides and
            # pentagonal point above the seat. Separate yoke seam.
            centre=.5+side*.109
            self.ribbon([(.5+side*.242*u,band-.102+.092*u) for u in s],.004,z)
            def pocket(t,u):
                return centre+t*(.077-.008*u),band-.155-u*(.384+.099*(1-abs(t)))
            series=[]
            for u in s:
                series.append([self.node(*self.point(*pocket(t,u),z)) for t in np.linspace(-1,1,13)])
            for j,(a,b) in enumerate(zip(series,series[1:])):
                for i in range(12):
                    self.fabric([b[i],a[i],a[i+1],b[i+1]],fabric,
                                edge_uv(i/12,(i+1)/12,(7-j)/12,(8-j)/12),self.p.material)
            for i in (-1,1):
                self.ribbon([pocket(i*.955,u) for u in s],.003,z+.0011)
            for u in (.055,.94):
                self.ribbon([pocket(t,u) for t in np.linspace(-.95,.95,13)],.003,z+.0011)
            self.ribbon([(side*.248,u) for u in np.linspace(0,band,18)],.003,z)

    def damage(self):
        # Actual open faces with irregular outlines on the display cloth.
        # The underlying twill keeps its original mechanical chart.
        n=len(self.waist[0])
        for col,row,width,height in [(15,9,7,5),(-11,4,9,4),(11,2,5,3)]:
            for j in range(height):
                lo=col-width//2+(j%2)
                hi=col+width//2-(j==0)
                for i in range(lo,hi):
                    f=2*((row+j)*n+(i%n))
                    self.skip.update((f,f+1))
                for line in range(3):
                    path=[]
                    for k,u in enumerate(np.linspace(0,1,6)):
                        y=row+j+(line+.5)/3+.14*np.sin(k*5+j+line)
                        path.append(((lo-1+(hi-lo+2)*u)/n,y/(len(self.waist)-1)))
                    self.ribbon(path,.00077,.00095,thread=True)

    def legs(self):
        for leg in self.p.legs:
            a=np.array(leg)
            m,n=a.shape
            self.ribbon([(4*self.p.res/n,v) for v in np.linspace(0,1,m)],
                        .003,self.p.thickness,chart=a)
            if not self.shorts:
                for v in (.972,.994):
                    self.ribbon([(t,v) for t in np.linspace(0,1,n+1)],.003,
                                self.p.thickness+.0004,chart=a)
                continue
            # Split cotton tufts along the raw hem. Vary both hang and
            # bias. Each end travels with its own local cut edge.
            for k in range(n*2):
                t=k/(2*n)
                q,ref=self.point(t,1,.0006,a)
                x=unit(self.point(t+.001,1,0,a)[0]-self.point(t-.001,1,0,a)[0])
                d=.004+.009*(.5+.5*np.sin(91*k))
                tip=q-[0,d,0]+x*.003*np.cos(53*k)
                prev=None
                for j,u in enumerate((0,.48,1)):
                    mid=(1-u)*q+u*tip+x*.001*np.sin(pi*u+k)
                    row=[self.node(mid+s*x*(.0011-.0008*u),ref) for s in (-1,1)]
                    if prev is not None:
                        self.fabric([*prev,*row[::-1]],2,edge_uv(0,.04,.46,.54),self.thread)
                    prev=row

    def sew(self):
        self.p.dressed=list(self.base)
        self.waist_details()
        self.legs()
        if self.shorts:self.damage()
        p=self.p
        # Remove interior vertices of the tears together with their faces.
        used=sorted({v for j,f in enumerate(p.faces) if j not in self.skip for v in f})
        renumber={v:i for i,v in enumerate(used)}
        p.tape={j for j,i in enumerate(i for i in range(len(p.faces)) if i not in self.skip) if i in p.tape}
        for key in ('faces','layers','texture','stock','rest','limits'):
            setattr(p,key,[value for i,value in enumerate(getattr(p,key)) if i not in self.skip])
        p.faces=[[renumber[v] for v in face] for face in p.faces]
        p.dressed=[p.dressed[i] for i in used]
        p.placement=np.array(p.dressed)
        return b''.join(struct.pack('<Iff',*self.links[i]) for i in used)


def bake(root):
    b=Tailor(root)
    header=struct.pack('<4sIf',b'XPD4',1,tape_modulus)
    for name,shirt,pants,grid,refine in [('intello',knit,cord,(16,3,2,17),5),
                                          ('artiste',rib,denim,(16,4,4,2),8)]:
        visual,controls,links=BytesIO(),BytesIO(),BytesIO()
        counts=[]
        for cut,cloth,args,detail in [(upper,shirt,(),shirt_detail),(trousers,pants,grid,refine)]:
            style=Cut(name,cloth)
            control=cut(b,style,1,*args)
            surface=cut(b,style,detail,*args)
            b.lay(control)
            bindings=surface.bind(control)
            # Check skin clearance on the actual interpolated positions.
            b.lay(surface)
            if not control.top:bindings=Finish(surface,bindings).sew()
            counts.append(len(surface.dressed))
            links.write(bindings)
            write_piece(controls,b,control,name,control.top)
            write_piece(visual,b,surface,name+' HD',control.top)
        stem=root/('Lara17.'+name)
        Path(str(stem)+'.xpbd').write_bytes(header+visual.getvalue())
        Path(str(stem)+'.drape').write_bytes(struct.pack('<4sII',b'DRP1',*counts)+links.getvalue()+header+controls.getvalue())

if __name__=='__main__':
    bake(Path('art/social'))
