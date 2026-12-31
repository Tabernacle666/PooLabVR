"""Atelier 94. Draft Lara17 separates in metres. Run from the repository root.
Brume is read only. Geometry, paper charts and donning are prepared offline.
"""
from dataclasses import dataclass
from functools import lru_cache
from io import BytesIO
from pathlib import Path
import struct
import sys
import numpy as np
from scipy.optimize import minimize_scalar
from scipy.spatial import ConvexHull, cKDTree
from brume import (Real, atlas, front_block, neckline, waist_ease, budget,
                   jersey, mesh, jacquard, tape, coverage, detail)
from dress import Fitting, mannequin, unit, write_piece
from patterns import inch, pitch, rib, swim, plain, fold, shell, tape_modulus, waist_extension

# Dimensions in half-inch drafting squares. Front and side waistband heights
# are taken from the saddle. Leg arch and band widths are independent.
@dataclass(frozen=True)
class Style:
    name: str
    back: str
    strap: int
    band: int
    front: float
    side: float
    arch: float
    belt: int
    cloth: object = rib

styles=(
    Style('elan',    'racer',   2, 2,  9, 10, 5, 1),
    Style('aube',    'classic', 1, 2, 12, 12, 5, 1),
    Style('sillage', 'single',  3, 2,  9, 13, 5, 1),
    Style('rivage',  'halter',  2, 2, 10, 12, 9, 1, swim),
    Style('iris',    'bare',    0, 4,  0,  0, 4, 2),  # zero = natural waist
)

def lengths(points):
    return np.r_[0,np.cumsum(np.linalg.norm(np.diff(points,axis=0),axis=1))]

def at(points,d,s):
    return np.stack([np.interp(s,d,v) for v in np.asarray(points).T],axis=-1)

class Section:
    """All skin crossings of a line through the orthographic drafting plane."""
    def __init__(self,triangles,axes):
        self.xyz=triangles[:,:,axes]
        uv=self.xyz[:,:,:2]
        self.center=uv.mean(1)
        self.tree=cKDTree(self.center)
        self.radius=np.linalg.norm(uv-self.center[:,None],axis=2).max()

    def __call__(self,x,y):
        ids=self.tree.query_ball_point([x,y],self.radius)
        a,b,c=self.xyz[ids].transpose(1,0,2)
        v,w=b-a,c-a
        delta=np.array([x,y])-a[:,:2]
        def cross(u,v):return u[:,0]*v[:,1]-u[:,1]*v[:,0]
        d=cross(v,w)
        with np.errstate(divide='ignore',invalid='ignore'):
            u=cross(delta,w)/d
            t=cross(v,delta)/d
            inside=(u>=0)&(t>=0)&(u+t<=1)
        return np.unique((a[inside,2]+u[inside]*v[inside,2]+t[inside]*w[inside,2]))

class Block(Fitting):
    def __init__(self,root):
        super().__init__(root)
        self.neck=neckline(self,root)
        a,b=self.edges
        side=(a[:,0]<0)!=(b[:,0]<0)
        a,b=a[side],b[side]
        self.mid=a-a[:,:1]*(b-a)/(b[:,:1]-a[:,:1])
        self.saddle=self.mid[:,1].min()
        self.band=self.apex-3*inch  # same lower breast root as the Brume block
        self.paths=front_block(self,self.band,15*detail+1,pitch/detail)
        self.sides=Section(self.bodies[0][1][0][self.bodies[0][3]],(1,2,0))
        self.front=Section(self.faces,(0,1,2))
        self.triangles=np.concatenate([x[0][f] for _,x,_,f in mannequin(root)])
        centres=self.triangles.mean(1)
        self.skin_tree=cKDTree(centres)
        self.face_radius=np.linalg.norm(self.triangles-centres[:,None],axis=2).max(1)
        self.report(root)

    def lay(self,p):
        # An offset surface for donning only. Keep all pattern lengths, masses,
        # grain and seam locations in the paper chart unchanged. Include the
        # head/torso seam and upper arms omitted by the tape measurements.
        q=np.array(p.dressed)
        caliper=np.zeros(len(q))
        for ids in np.asarray(p.faces).T:
            np.maximum.at(caliper,ids,p.thickness*np.asarray(p.layers)/2)
        p.placement=q.copy()
        def dot(a,b):return np.einsum('ij,ij->i',a,b)
        # Batch by the circumference of one cutting row to bound scratch space.
        for row in np.array_split(np.arange(len(q)),p.patches[0][2]+1):
            pts=q[row]
            upper=self.skin_tree.query(pts)[0]
            ids=self.skin_tree.query_ball_point(pts,upper+self.face_radius.max())
            i=np.repeat(np.arange(len(pts)),list(map(len,ids)))
            k=np.concatenate(ids)
            near=np.linalg.norm(pts[i]-self.skin_tree.data[k],axis=1)<=upper[i]+self.face_radius[k]
            i,k=i[near],k[near]
            a,b,c=self.triangles[k].transpose(1,0,2)
            normal=unit(np.cross(b-a,c-a))
            delta=pts[i]-a
            closest=pts[i]-dot(normal,delta)[:,None]*normal
            inside=np.ones(len(i),bool)
            edges=[]
            for x,y in ((a,b),(b,c),(c,a)):
                w=y-x
                inside&=dot(np.cross(w,pts[i]-x),normal)>=0
                edges.append(x+w*np.clip(dot(pts[i]-x,w)/dot(w,w),0,1)[:,None])
            distance=np.where(inside,np.linalg.norm(pts[i]-closest,axis=1),np.inf)
            for edge in edges:
                gap=np.linalg.norm(pts[i]-edge,axis=1)
                closer=gap<distance
                closest[closer]=edge[closer]
                distance=np.minimum(distance,gap)
            minimum=np.full(len(pts),np.inf)
            np.minimum.at(minimum,i,distance)
            best=distance==minimum[i]
            ids=row[i[best]]
            offset=dot(q[ids]-closest[best],normal[best])
            # Open the shoulder turn along its supporting plane. A narrow
            # underarm is already centred between the measured skin surfaces.
            move=(offset<0)|(distance[best]<caliper[ids])
            p.placement[ids[move]]=(closest[best][move]+normal[best][move]*caliper[ids[move],None])

    def report(self,root):
        # Tape laid around each convex section, without arms, at rest.
        def widest(lo,hi):
            return minimize_scalar(lambda y:-self.tour(y),bounds=(lo,hi),method='bounded').x
        bust=widest(self.band,self.apex+3*inch)
        hip=widest(self.saddle,self.natural)
        report=[]
        for name,y in [('POITRINE',bust),('POINTES',self.apex),('SOUS_POITRINE',self.band),
                       ('TAILLE',self.natural),('BASSIN_MAX',hip),('SIEGE',self.seat)]:
            report.append(f'{name} y={100*y:.2f} tour={2.54*self.tour(y):.2f}')
        x=np.vstack([p[0] for _,p,_,_ in mannequin(root)])
        report.extend([f'STATURE {100*np.ptp(x[:,1]):.2f}',
                       f'TAILLE_ENTREJAMBE_VERTICAL {100*(self.natural-self.saddle):.2f}',
                       f'COU_ENVELOPPE {100*ConvexHull(self.neck[1]).area:.2f}'])
        self.hips=self.tour(hip)*inch
        print('Lara17, cm, pose 0\n'+'\n'.join(report))

    @lru_cache(None)
    def section_at(self,y):
        q,d,c=self.contour(y,None)
        return q,d,c

    def ring(self,y,t,radius):
        q,d,c=self.section_at(y)
        v=at(q,d,t*d[-1])
        x,z=v+unit(v-c)*radius
        return [x,y,z]

    def bust(self,y,t,radius):
        if y<self.band:return self.ring(y,t,radius)
        s=(y-self.band)*detail/pitch
        k=int(s)
        def sample(i):
            q,d=self.paths[i]
            x,z=at(q,d,2*min(t,1-t)*d[-1])
            return np.array([x if t<=.5 else -x,z])
        v=sample(k)*(1-(s-k))+sample(k+1)*(s-k)
        # Keep the centre back on the outside of the spine.
        q,d,c=self.section_at(y)
        if abs(t-.5)<.25:
            back=q[:,1].max()
            v[1]=max(v[1],back-abs(v[0]))
        x,z=v+unit(v-c)*radius
        if min(t,1-t)>=.25:
            hit=self.sides(y,z)*np.sign(x)
            hit=np.sort(hit[hit>0])
            if len(hit)>=3:
                # The first exit is the rib cage, the next entry the arm.
                # Centre the cloth in a gap smaller than its full caliper.
                low,high=hit[0]+radius,hit[1]-radius
                x=np.sign(x)*(np.clip(abs(x),low,high) if low<=high else hit[:2].mean())
        return [x,y,z]

class Pattern(Real):
    def __init__(self,style,top,res):
        super().__init__(top)
        self.style,self.material,self.res=style,style.cloth,res
        self.patches=[]
        self.seams={}

    def seam(self,name,edge):
        self.seams[name]=lengths(np.array([self.dressed[i] for i in edge]))[-1]

    def patch(self,w,h):
        self.patches.append((len(self.faces),w,h))

    def stitch(self,quad,kind,plies,uv,ease=1.,elastic=False,along=False):
        # A moulded cup keeps its three-dimensional form. For knit gores,
        # unfold on the cross-grain and cut the U dimension before sewing.
        self.panel(quad,self.material,plies,self.material.extension,ease,kind,uv,
                   elastic=elastic,lengthwise=along)

    def bind(self,grid):
        # Match panels by their sewing chart, including the turned gusset.
        # No closest-point transfer between different layers of cloth.
        refs=[None]*len(self.dressed)
        r=self.res
        for (first,n,m),(base,w,h) in zip(self.patches,grid.patches,strict=True):
            assert (n,m)==(w*r,h*r)
            for j in range(m):
                for i in range(n):
                    f=first+2*(j*n+i)
                    ids=(*self.faces[f],self.faces[f+1][2])
                    for idx,(u,v) in zip(ids,((i,j),(i,j+1),(i+1,j+1),(i+1,j))):
                        if refs[idx] is not None:continue
                        x,y=min(u//r,w-1),min(v//r,h-1)
                        a,b=u-x*r,v-y*r
                        face=base+2*(y*w+x)
                        refs[idx]=(face,(b-a)/r,a/r) if a<=b else (face+1,b/r,(a-b)/r)
        assert None not in refs
        return b''.join(struct.pack('<Iff',*v) for v in refs)

def edge_uv(a,b,v,w):
    return np.array([[a,v],[a,w],[b,w],[b,v]])

def strap(p,first,last,rails):
    r=p.res
    n=len(first)-1
    prev=first
    p.patch(n,len(rails)-1)
    arc=lengths(np.mean(rails,axis=1))*p.repeat
    for j,rail in enumerate(rails[1:],1):
        row=last if j==len(rails)-1 else [p.node(x) for x in rail]
        for i in range(n):
            uv=edge_uv(i/r,(i+1)/r,arc[j-1],arc[j])
            p.stitch([prev[i],row[i],row[i+1],prev[i+1]],jersey,fold,uv,
                     waist_ease,True,True)
        prev=row

def shoulder(p,block,first,last,spans):
    # Route the strap on the shoulder profile first. Return to the centre
    # back only AFTER rolling over the shoulder, so its inner rail clears the neck.
    a,b=(np.array([p.dressed[i] for i in edge]) for edge in (first,last))
    track=b.copy()
    track[:,0]=a[:,0]
    path,d=block.shoulder_path(a,track,block.neck[2])
    summit=path[:,0].argmax()
    turn=d[summit]
    # Use the same stations at both resolutions. The arc offset follows the
    # outward normal of the actual shoulder, including the face/torso seam.
    distance=np.linspace(0,d[-1],spans*p.res+1)
    yz=at(path,d,distance)
    tangent=unit(np.gradient(yz,axis=0))
    yz+=tangent[:,::-1]*[1,-1]*p.thickness
    t=np.interp(distance,[turn,d[-1]],[0.,1.])[:,None,None]
    rails=a+(b-a)*t
    rails[:,:,1:]+=yz[:,None,:]-rails[:,:,1:].mean(axis=1,keepdims=True)
    rails[0],rails[-1]=a,b
    strap(p,first,last,rails)

def halter(p,block,first,last,spans):
    # A single continuous sling, from one cup around the nape to the other.
    # Follow the convex outer path in plan and climb to the collar at tangency.
    a,b=(np.array([p.dressed[i] for i in edge]) for edge in (first,last))
    y,q,_,_=block.neck
    ends=np.array([a.mean(0),b.mean(0)])
    q=np.vstack([ends[:,[0,2]],q])
    order=ConvexHull(q).vertices
    order=np.roll(order,-np.argwhere(order==0)[0,0])
    if order[1]==1:order=np.r_[0,order[:0:-1]]
    assert order[-1]==1
    path=np.insert(q[order],1,y+pitch,axis=1)
    path[0],path[-1]=ends
    path[1:-1]+=unit((path[1:-1]-path[1:-1].mean(0))*[1,0,1])*p.thickness
    d=lengths(path)
    s=np.linspace(0,d[-1],spans*p.res+1)
    centre=at(path,d,s)
    # Parallel-transport the rail into a standing band around the nape.
    across=np.array([0,1,0])*pitch*p.style.strap
    if (a[-1]-a[0])[0]>0:across=-across
    v=at(np.array([a[-1]-a[0],across,across,b[-1]-b[0]]),d[[0,1,-2,-1]],s)
    # Maintain full width as the sling rotates from horizontal to vertical.
    v=unit(v)*(pitch*p.style.strap)
    rails=centre[:,None,:]+v[:,None,:]*np.linspace(-.5,.5,len(a))[None,:,None]
    rails[0],rails[-1]=a,b
    strap(p,first,last,rails)

def upper(block,style,r,n=56,depth=12):
    p=Pattern(style,True,r)
    n*=r
    half=n//2
    width=style.strap*r
    peak=n//8
    left=peak-(style.strap//2)*r
    right=left+width
    start=style.band*r
    height=depth*r
    p.patch(n,start+height)
    def rise(i):
        col=min(i,n-i)
        # Interpolate between the neckline, strap seams, underarm and back.
        centre,cap,rear={
            'racer':(8,14,10),'classic':(7,12,6),'single':(10,15,9),
            'halter':(4,14,5),'bare':(10,10,8)}[style.back]
        if style.back=='single' and i>half:cap=6+coverage/pitch
        # The upper arm nearly touches the ribs in the reference pose.
        # Scoop the armhole below this contact, leaving the outer cup high.
        hollow=n//4+(peak//r//2)*r
        if style.back=='bare':
            return np.interp(col,[0,peak,n//4,hollow,half],[centre,cap,6,4,rear])*pitch
        points=[0,left,right,n//4,hollow,half]
        y=np.interp(col,points,[centre,cap,cap,6,4,rear])
        if col<left and style.back in ('racer','classic','halter'):
            v=col/left
            y=centre+(cap-centre)*(v**2 if style.back=='racer' else np.sin(v*np.pi/2))
        return y*pitch
    rings=[]
    for j in range(-start,height+1):
        row=[]
        for i in range(n):
            level=rise(i)*j/height if j>=0 else j*pitch/r
            radius=p.thickness*(shell if j>=0 and min(i,n-i)<=n//4 else fold)/2
            row.append(p.node(block.bust(block.band+level,i/n,radius)))
        rings.append(row)
    p.seam('underband',rings[0]+rings[0][:1])
    p.seam('neckline',rings[-1]+rings[-1][:1])
    # Paper width per gore is independent of the donning offset. Both
    # elastic casings use the same reduction for every colour and size.
    for j,(lo,hi) in enumerate(zip(rings,rings[1:])):
        for i in range(n):
            k=(i+1)%n
            col=min(i,n-1-i)
            quad=[lo[i],hi[i],hi[k],lo[k]]
            u=np.array([i,i,k,k],float)
            if k==0:u[2:]=n
            u*=round(block.tour(block.apex)*inch*p.repeat)/n
            v=(np.array([p.dressed[z][1] for z in quad])-block.band)*p.repeat
            if j<start or j>=start+height-r:
                line=j/r if j<start else (j-start-height+r)/r
                uv=edge_uv(u[0],u[2],line,line+1/r)
                p.stitch(quad,tape,fold,uv,waist_ease,True)
            else:
                cup=r<=col<n//4
                kind=jacquard if style.name=='aube' and cup else jersey
                if style.name=='sillage':u+=v
                if style.name=='iris':kind=jacquard
                if style.name=='iris' and col==peak:
                    kind=tape
                    u,v=v,np.array([0,0,1,1])
                p.stitch(quad,kind,shell if cup else fold,np.column_stack((u,v)),
                         1. if cup else waist_ease)
    def seam(cols):
        return [rings[-1][i%n] for i in cols]
    if style.back=='halter':
        halter(p,block,seam(range(left,right+1)),seam(range(-left,-right-1,-1)),32)
    elif width:
        for sign in ((1,) if style.back=='single' else (-1,1)):
            front=seam(range(left,right+1) if sign>0 else range(-right,-left+1))
            back=0 if style.back=='racer' else left
            rear=seam([half-sign*i for i in range(back,back+width+1)])
            if sign<0:rear.reverse()
            shoulder(p,block,front,rear,24)
    return p

def lower(block,style,r,n,rows):
    p=Pattern(style,False,r)
    # A separate, doubled saddle joins the front and back at their actual
    # sagittal seam lines. Its width is limited by the inner thigh contours.
    n*=r
    rows*=r
    belt=style.belt*r
    gw,gl=4*r,8*r
    c=block.saddle
    def hem(i):
        arch=style.arch*pitch*np.sin(2*np.pi*i/n)**2
        return c+max(arch,2*pitch if min(i,n-i)<=n//4 else 0)
    def waist(i):
        if not style.side:return block.natural
        t=min(i,n-i)/(n//4)
        if style.name=='sillage':u=min(1,t)
        else:u=np.sin(np.pi*min(1,t)/2)**2
        return c+pitch*(style.front+(style.side-style.front)*u)
    def point(i,y):
        x,y,z=block.ring(y,i/n,p.thickness)
        if min(i,n-i)<n//4 and y<block.seat:
            # Follow the central front edge up from the saddle rather than
            # spanning both thighs with the full depth of their tangent.
            s=block.section(block.edges,y)
            a=np.abs(s[:,0])
            b=s[:,2]
            end=b.argmin()
            if abs(x)<a[end]:
                centre=b[a<=pitch/2].min()
                z=np.interp(abs(x),[0,a[end]],[centre,b[end]])-p.thickness
                hit=block.front(x,y)
                if len(hit):z=min(z,hit[0]-p.thickness)
        return p.node([x,y,z])
    p.patch(n,rows+belt)
    rings=[]
    for j in range(rows+belt+1):
        ring=[]
        for i in range(n):
            low=hem(i)
            high=waist(i)-style.belt*pitch
            assert high>low
            y=low+(high-low)*j/rows if j<rows else high+(j-rows)*pitch/r
            ring.append(point(i,y))
        rings.append(ring)
    p.seam('belt',rings[-1]+rings[-1][:1])
    # A pull-on waistband must clear the largest hip section within both
    # working stretches. Keep its paper circumference even when worn higher.
    draw=1+min(p.material.extension[0],waist_extension)/100
    belt_ease=max(waist_ease,(block.hips+2*np.pi*p.thickness)/(draw*p.seams['belt']))
    # A geometric pattern line through the hips and a separate binding
    # length. Never use a natural-waist tape on the lower pelvis.
    count=round(block.tour(block.seat)*inch*p.repeat)
    for j,(lo,hi) in enumerate(zip(rings,rings[1:])):
        for i in range(n):
            k=(i+1)%n
            col=min(i,n-1-i)
            quad=[lo[i],hi[i],hi[k],lo[k]]
            leg=j<r and gw//2<=col<n//2-gw//2
            if j>=rows or leg:
                v=(j-rows if j>=rows else j)/r
                uv=edge_uv(i*count/n,(i+1)*count/n,v,v+1/r)
                p.stitch(quad,tape,fold,uv,waist_ease if leg else belt_ease,True)
                continue
            us=np.array([i,i,i+1,i+1])*count/n
            vs=(np.array([p.dressed[z][1] for z in quad])-c)*p.repeat
            field=jersey
            side=n//8<=col<3*n//8
            if style.name=='aube':
                field=mesh if side else jacquard
            if style.name=='iris' and not side:field=jacquard
            # Take in the side gores. Keep the full length over the seat.
            ease=waist_ease if side else 1.
            p.stitch(quad,field,plain,np.column_stack((us,vs)),ease)
    span=range(-gw//2,gw//2+1)
    front=[rings[0][i] for i in span]
    back=[rings[0][n//2-i] for i in span]
    ends=np.array([p.dressed[row[gw//2]] for row in (front,back)])[:,1:]
    section=np.vstack([ends,block.mid[block.mid[:,1]<=ends[0,0],1:]-[p.thickness,0]])
    hull=ConvexHull(section)
    arc=section[np.unique(hull.simplices[hull.equations[:,0]<0])]
    arc=arc[arc[:,1].argsort()]
    d=lengths(arc)
    p.seams['saddle']=d[-1]
    u=np.arange(gl+1)/gl
    yz=at(arc,d,u*d[-1])
    walls=[]
    for sign in (-1,1):
        _,eq=block.thigh(c-p.thickness,sign)
        e=eq[eq[:,0]*sign<0]
        walls.append(np.max((e[:,1,None]*yz[:,1]+e[:,2,None])/abs(e[:,0,None]),axis=0))
    p.patch(gw,gl)
    prev=front
    for j in range(1,gl+1):
        if j==gl:row=back
        else:
            row=[]
            for i,a,b in zip(span,front,back):
                x=(1-u[j])*p.dressed[a][0]+u[j]*p.dressed[b][0]
                limit=max(0.,walls[int(i>0)][j]-p.thickness)
                x=np.sign(i)*min(abs(x),limit*abs(i)/(gw/2))
                row.append(p.node([x,*yz[j]]))
        # Reverse the whole row (including chart order) to keep outward normals.
        for k in range(gw):
            i=gw-k-1
            edge=k<r or k>=gw-r
            uv=edge_uv((j-1)*d[-1]*p.repeat/gl,j*d[-1]*p.repeat/gl,k/r,(k+1)/r)
            p.stitch([prev[i+1],row[i+1],row[i],prev[i]],tape if edge else jersey,fold,
                     uv[[0,3,2,1]],waist_ease if edge else 1.,edge,True)
        prev=row
    return p

# Mechanical drafting grids. Choose even quarters for the saddle and the
# atlas. The more rigid, lighter swim knit needs a longer edge than rib for
# the same wave transit time. Refinement for display never adds constraints.
grids={
    'elan':    ((56,12),(52,6)),
    'aube':    ((56,12),(52,8)),
    'sillage': ((56,12),(44,10)),
    'rivage':  ((40,10),(32,5)),
    'iris':    ((56,11),(44,15))
}

def bake(root):
    block=Block(root)
    header=struct.pack('<4sIf',b'XPD4',1,tape_modulus)
    peaks=[0,0]
    for style in styles:
        visual,controls,links=BytesIO(),BytesIO(),BytesIO()
        counts=[]
        for part,cut in enumerate((upper,lower)):
            grid=grids[style.name][part]
            control=cut(block,style,1,*grid)
            surface=cut(block,style,detail,*grid)
            block.lay(control)
            block.lay(surface)
            counts.append(len(surface.dressed))
            links.write(surface.bind(control))
            write_piece(controls,block,control,style.name,not part)
            write_piece(visual,block,surface,style.name+' HD',not part)
            faces=np.array(surface.faces)
            edges=np.sort(np.vstack([faces[:,[k,(k+1)%3]] for k in range(3)]),axis=1)
            rim=2*len(np.unique(edges,axis=0))-len(edges)
            peaks[part]=max(peaks[part],2*len(faces)+8*rim)
            print('  sewn runs (cm)',{k:round(float(v*100),2) for k,v in control.seams.items()})
        stem=root/('Lara17.'+style.name)
        Path(str(stem)+'.xpbd').write_bytes(header+visual.getvalue())
        Path(str(stem)+'.drape').write_bytes(struct.pack('<4sII',b'DRP1',*counts)+links.getvalue()+header+controls.getvalue())
    assert sum(peaks)<=budget
    print('Maximum drawn triangles',sum(peaks))

if __name__=='__main__':
    bake(Path(sys.argv[1] if len(sys.argv)>1 else 'art/social'))
