"""Build the Brume realHD cut for Clothe01. Units are metres, including the
neutral surface and its immutable calipers. No pose or force is authored."""
from pathlib import Path
import struct
import sys
import numpy as np
from scipy.spatial import ConvexHull
from dress import Fitting, unit
from patterns import Cut, inch, pitch, rib, swim, stretch, plain, fold, shell, tape_modulus

# Brume's 1/2" strapping, shoulder length and 6" cup height. One third of
# a strap width per interval. The two inside rails carry the shoulder curve.
detail=3
# Four woven fields of the atlas. No motif spans a seam or a stretch insert.
jersey, mesh, jacquard, tape=range(4)
stable=(0.,0.)
# Sinclair Kiki control waist finish. The hip follows Brume's own ease.
waist_ease=.85
budget=70000

def atlas(field,st):
    # A single repeat occupies half a tile, with a repeated gutter for
    # filtering. Wrap the entire triangle together, never its corners.
    t=np.asarray(st)
    t=t-np.floor(t.mean(0))-.5
    return (np.array([field%2,field//2])+.5+t/2)/2

class Real(Cut):
    def __init__(self,top):
        super().__init__(rib if top else stretch)
        self.stock=[]
        self.limits=[]
        self.top=top

    def piece(self,i,stock,plies,limits,ease,field,uv,across):
        ids=self.faces[i]
        xyz=np.asarray([self.dressed[k] for k in ids])
        # Flatten this fitted triangle isometrically in its local grain.
        # Shorten the cross-grain only. Do not preload the lengthwise yarn.
        edge=xyz[1:]-xyz[0]
        normal=unit(np.cross(*edge))
        u=unit(across-normal*(normal@across))
        v=np.cross(normal,u)
        rest=xyz-xyz[0]
        self.rest[i]=np.stack([ease*(rest@u),rest@v,np.zeros(3)],axis=1)
        self.layers[i]=plies
        self.texture[i]=atlas(field,uv)
        self.stock.append(stock)
        self.limits.append(limits)

    def panel(self,ids,stock,plies,limits,ease,field,uv,elastic=False):
        # Lower edge runs from corner 0 to 3. The two ends of a strap
        # are sewn to the full width of the cup and wing, including rails.
        a,b,c,d=[self.dressed[k] for k in ids]
        across=(d-a)+(c-b)
        for tri in ([0,1,2],[0,2,3]):
            i=len(self.faces)
            self.faces.append([ids[k] for k in tri])
            self.texture.append(None)
            self.rest.append(None)
            self.layers.append(None)
            self.piece(i,stock,plies,limits,ease,field,np.asarray(uv)[tri],across)
            if elastic:self.tape.add(i)

def front_block(fit,base,height,step):
    # A separate convex envelope for each breast retains the centre bridge.
    # Intersect the torso with the sagittal plane for the two ends of each
    # half-section, rather than spanning both cups with one straight chord.
    p=fit.skin.copy()
    p[:,0]=abs(p[:,0])
    # The mesh also has horizontal edges in the sagittal cut.
    a=fit.faces.reshape(-1,3)
    b=np.roll(fit.faces,-1,axis=1).reshape(-1,3)
    mask=(a[:,0]<0)&(b[:,0]>=0)
    a,b=a[mask],b[mask]
    mid=a+(b-a)*(-a[:,0]/(b[:,0]-a[:,0]))[:,None]
    mid[:,0]=0
    p=np.vstack([p,mid])
    p=p[(p[:,1]>=base)&(p[:,1]<=fit.shoulder[:,1].max())]
    bottom=fit.section(fit.edges,base)
    bottom[:,0]=abs(bottom[:,0])
    seam=bottom[abs(bottom[:,0])<=pitch/2].copy()
    seam[:,0]=0
    p=np.vstack([p,bottom,seam])
    f=ConvexHull(p).simplices
    e=np.unique(np.sort(np.vstack([f[:,[0,1]],f[:,[1,2]],f[:,[2,0]]]),axis=1),axis=0)
    a,b=p[e].transpose(1,0,2)
    low=a[:,1]<b[:,1]
    high=a[:,1]>b[:,1]
    edges=np.vstack([a[low],b[high]]),np.vstack([b[low],a[high]])
    paths=[]
    for j in range(height+1):
        q=fit.section(edges,base+j*step)[:,[0,2]]
        q=q[ConvexHull(q).vertices]
        # ConvexHull orders the X,Z section counterclockwise. The closing
        # sagittal edge runs from rear to front.
        k=np.argmax(np.where((q[:,0]==0)&(np.roll(q[:,0],-1)==0),
                             q[:,1]-np.roll(q[:,1],-1),-np.inf))
        q=np.roll(q,-k-1,axis=0)
        assert q[0,0]==q[-1,0]==0 and q[0,1]<q[-1,1]
        d=np.r_[0,np.cumsum(np.linalg.norm(np.diff(q,axis=0),axis=1))]
        paths.append((q,d))
    return paths

def upper(fit,rails=detail):
    step,around,height,length=pitch/rails,56*rails,12*rails,24*rails
    p=Real(True)
    base=fit.apex-3*inch
    paths=front_block(fit,base,height,step)
    side=around//4
    half=around//2
    start=(side-rails)//2
    end=start+rails
    band=fit.ease
    def sample(j,col):
        q,d=paths[j]
        # Preserve a half-inch landing at both ends of the strap.
        mid=(start+end)/2
        run=mid*d[-1]/half
        x=np.interp(col,[0,start,end,side,half-end,half-start,half],
                    [0,run-pitch/2,run+pitch/2,d[-1]/2,
                     d[-1]-run-pitch/2,d[-1]-run+pitch/2,d[-1]])
        return np.array([np.interp(x,d,c) for c in q.T])
    # Cup peaks are flat across the strap width. Smooth the neckline
    # down to Brume's 2 3/8" centre, 3" underarm and 2" centre back.
    def rise(col):
        a,b= (col,start) if col<=start else (side-col,side-end)
        if col>=side:
            u=min(1,(half-col)/start)
            return 2+np.sin(np.pi*u/2)**2
        low=2.375 if col<start else 3
        return low+(6-low)*np.sin(np.pi*min(1,a/b)/2)**2
    rings=[]
    for j in range(-rails,height+1):
        ring=[]
        for i in range(around):
            col=min(i,around-i)
            h=j*rise(col)/6 if j>0 else j
            y=base+h*step
            if j<0:
                ring.append(p.wrap(fit,y,i/around))
                continue
            k=min(int(h),height-1)
            xz=sample(k,col)*(1-h+k)+sample(k+1,col)*(h-k)
            xz[0]*=1 if i<=half else -1
            q=paths[k][0]
            centre=np.array([0,(q[:,1].min()+q[:,1].max())/2])
            xz+=unit(xz-centre)*p.thickness*(shell if col<=side else fold)/2
            ring.append(p.node([xz[0],y,xz[1]]))
        rings.append(ring)
    for j in range(-rails,height):
        lo,hi=rings[j+rails:j+rails+2]
        for i in range(around):
            k=(i+1)%around
            col=min(i,around-i-1)
            ids=[lo[i],hi[i],hi[k],lo[k]]
            idx=np.array([[i,j],[i,j+1],[i+1,j+1],[i+1,j]],float)
            uv=idx*step*p.repeat
            if j<0:
                # Continuous underband, one sewn elastic in a folded casing.
                uv[:,1]=(idx[:,1]+rails)/rails
                p.panel(ids,rib,fold,rib.extension,band,tape,uv,True)
            elif col<rails:
                p.panel(ids,rib,fold,stable,1,jersey,uv)
            elif col<side:
                # Independent shaped cups. A seam line runs through each
                # apex to the strap, with a second seam around the cradle.
                line=col==int((start+end)/2) or col==side-1
                edge=j==0 or j==height-1
                field=jacquard
                if line or edge:
                    field=tape
                    uv=uv[:,::-1].copy() if line else uv
                    uv[:,1]=idx[:,0]-i if line else idx[:,1]-j
                p.panel(ids,rib,shell,stable,1,field,uv)
            else:
                # Power mesh wings with bound upper edge and a stable
                # centre-back tab. The side join runs into the lower band.
                tab=col>=half-rails
                binding=j>=height-rails
                if binding:uv[:,1]=(idx[:,1]-height+rails)/rails
                if tab:p.panel(ids,rib,fold,stable,1,jersey,uv)
                elif binding:p.panel(ids,rib,fold,rib.extension,band,tape,uv,True)
                else:p.panel(ids,swim,plain,swim.extension,band,mesh,uv)
    p.grid=(around,height+rails,start,end,length,rails)
    placed=np.asarray(p.dressed)
    for sign in (-1,1):
        front=[rings[-1][sign*k] for k in range(start,end+1)]
        rear=[rings[-1][half-sign*k] for k in range(start,end+1)]
        if sign<0:front.reverse();rear.reverse()
        first,last=placed[front],placed[rear]
        arc,d=fit.shoulder_path(first,last)
        summit=d[arc[:,0].argmax()]
        previous=front
        for j in range(1,length+1):
            t=j/length
            dist=t*d[-1]
            if j==length:row=rear
            else:
                yz=np.array([np.interp(dist,d,axis) for axis in arc.T])
                tangent=unit(arc[np.searchsorted(d,dist)]-arc[np.searchsorted(d,dist)-1])
                normal=np.array([tangent[1],-tangent[0]])
                rail=(1-t)*first+t*last
                rail[:,1:]+=yz-rail[:,1:].mean(0)+normal*p.thickness
                row=[p.node(a) for a in rail]
            for i in range(rails):
                chart=np.array([[j-1,i],[j,i],[j,i+1],[j-1,i+1]])*[step*p.repeat,1/rails]
                limits=stable if dist<=summit else (0,rib.extension[1])
                p.panel([previous[i],row[i],row[i+1],previous[i+1]],rib,fold,limits,1,tape,chart)
            previous=row
    return p

def lower(fit,top,rails=detail,source=None):
    step,around,length=pitch/rails,56*rails,24*rails
    p=Real(False)
    # Natural waist centred in a half-inch double casing. The original
    # 2 x 4 inch gusset and two-inch leg arch stay in garment coordinates.
    rise=fit.natural-fit.crotch-pitch/2
    rows=round(rise/step)
    gw,gl=4*rails,8*rails
    # Two skins per triangle and eight triangles per rounded boundary.
    # Reserve the full gusset, then fit symmetric quarter panels into 70k.
    top_edges=2*around+4*(length-rails)
    reserved=2*len(top.faces)+4*gw*gl+8*(top_edges+2*(gl-gw))
    count=4*((budget-reserved)//(4*(4*(rows+rails)+16)))
    if source is not None:
        count=4*round(source.grid[0]*rails/(4*detail))
    p.grid=(count,rows+rails,gw,gl,rows)
    assert count>2*gw
    rings=[]
    for j in range(rows+rails+1):
        ring=[]
        for i in range(count):
            arch=2*inch*np.sin(2*np.pi*i/count)**2
            y=fit.crotch+arch+(rise-arch)*j/rows if j<rows else fit.natural+(j-rows)*step-pitch/2
            ring.append(p.wrap(fit,y,i/count))
        rings.append(ring)
    for j in range(rows+rails):
        lo,hi=rings[j:j+2]
        for i in range(count):
            k=(i+1)%count
            ids=[lo[i],hi[i],hi[k],lo[k]]
            # The physical waist taper follows the measured cross-sections.
            # Ease changes continuously from the hip to the sewn control tape.
            y=np.mean([p.dressed[a][1] for a in ids])
            ease=np.interp(y,[fit.seat,fit.natural-pitch/2],[fit.ease,waist_ease])
            idx=np.array([[i,j],[i,j+1],[i+1,j+1],[i+1,j]],float)
            uv=idx*[round(fit.tour(fit.seat)*inch*p.repeat)/count,step*p.repeat]
            col=min(i,count-1-i)
            if j>=rows:
                uv[:,1]=(idx[:,1]-rows)/rails
                p.panel(ids,rib,fold,rib.extension,waist_ease,tape,uv,True)
            elif j<rails and gw//2<=col<count//2-gw//2:
                uv[:,1]=idx[:,1]/rails
                p.panel(ids,rib,fold,rib.extension,fit.ease,tape,uv,True)
            elif count//8<=col<3*count//8 and j>=rails:
                # Side inserts only. Solid knit covers front, seat and gusset.
                p.panel(ids,swim,plain,swim.extension,ease,mesh,uv)
            else:
                p.panel(ids,stretch,plain,stretch.extension,ease,jersey,uv)
    span=range(-gw//2,gw//2+1)
    front=[rings[0][i] for i in span]
    back=[rings[0][count//2-i] for i in span]
    previous=front
    y=fit.crotch-p.thickness
    walls=[]
    for side in (-1,1):
        _,eq=fit.thigh(y,side)
        walls.append(eq[eq[:,0]*side<0])
    for j in range(1,gl+1):
        if j==gl:row=back
        else:
            row=[]
            for i,a,b in zip(span,front,back):
                t=j/gl
                x,_,z=(1-t)*p.dressed[a]+t*p.dressed[b]
                wall=walls[int(i>0)]
                half=np.max((wall[:,1]*z+wall[:,2])/abs(wall[:,0]))
                x=np.sign(i)*min(abs(x),max(0.,half-p.thickness)*abs(i)/(gw/2))
                row.append(p.node([x,y,z]))
        for i in range(gw):
            uv=np.array([[i,j-1],[i,j],[i+1,j],[i+1,j-1]])*step*p.repeat
            p.panel([previous[i+1],row[i+1],row[i],previous[i]],rib,fold,rib.extension,1,jersey,uv[::-1])
        previous=row
    return p

def binding(surface,control):
    # Every quad uses (lower left, upper left, upper right, lower right).
    # Match the two cuts in the paper chart, never by 3D proximity.
    # In particular the two sides of the gusset cannot swap in a fold.
    refs=[None]*len(surface.dressed)
    def grid(first,base,wide,tall,w,h,x,y,reverse=False):
        for j in range(tall):
            for i in range(wide):
                k=first+2*(j*wide+i)
                ids=[*surface.faces[k],surface.faces[k+1][2]]
                for a,(di,dj) in zip(ids,((0,0),(0,1),(1,1),(1,0))):
                    if refs[a] is not None:continue
                    t=x[i+di] if not reverse else w-x[i+1-di]
                    z=y[j+dj]
                    col=min(int(t),w-1)
                    row=min(int(z),h-1)
                    dx=t-col if not reverse else col+1-t
                    dy=z-row
                    face=base+2*(row*w+col)
                    refs[a]=(face,dy-dx,dx) if dy>=dx else (face+1,dy,dx-dy)
    n,m,*f=surface.grid
    w,h,*c=control.grid
    def mirror(xs):
        half=n//2
        return np.array([np.interp(min(i,n-i),xs[0],xs[1]) if i<=half else
                         w-np.interp(n-i,xs[0],xs[1]) for i in range(n+1)])
    if surface.top:
        def seams(count,start,end,length,rails):
            mid=count//2
            return [0,rails,start,end,count//4,mid-end,mid-start,mid-rails,mid]
        x=mirror((seams(n,*f),seams(w,*c)))
        grid(0,0,n,m,w,h,x,np.linspace(0,h,m+1))
        for side in range(2):
            a,b=f[3],f[2]
            u,v=c[3],c[2]
            grid(2*(n*m+side*a*b),2*(w*h+side*u*v),a,b,u,v,
                 np.linspace(0,u,a+1),np.linspace(0,v,b+1))
    else:
        a,b,row=f
        u,v,r=c
        def seams(count,width):
            return [0,width//2,count//2-width//2,count//2]
        x=mirror((seams(n,a),seams(w,u)))
        grid(0,0,n,m,w,h,x,np.interp(np.arange(m+1),[0,row,m],[0,r,h]))
        grid(2*n*m,2*w*h,a,b,u,v,np.linspace(u,0,a+1),np.linspace(0,v,b+1),True)
    assert None not in refs
    # Each corner shared by two panels has exactly one embedding.
    assert all(0<=face<len(control.faces) and min(u,v)>=0 and u+v<=1 for face,u,v in refs)
    return b''.join(struct.pack('<Iff',*v) for v in refs)


def bake(root):
    from dress import write_piece
    fit=Fitting(root)
    top=upper(fit)
    bottom=lower(fit,top)
    total=0
    with (root/'Lara17.brume.xpbd').open('wb') as out:
        out.write(struct.pack('<4sIf',b'XPD4',1,tape_modulus))
        for cut in (top,bottom):
            write_piece(out,fit,cut,'Brume realHD',cut.top)
            # Paired interior edges occur twice, free edges once.
            faces=np.asarray(cut.faces)
            edges=np.sort(np.vstack([faces[:,[k,(k+1)%3]] for k in range(3)]),axis=1)
            rim=2*len(np.unique(edges,axis=0))-len(edges)
            total+=2*len(faces)+8*rim
    print(total,'drawn triangles')
    assert total<=budget
    # The half-inch construction grid has one span across a strap. Only
    # shading, outlines and the turned edge need the two interior rails.
    coarse=upper(fit,1)
    pieces=(coarse,lower(fit,coarse,1,bottom))
    with (root/'Lara17.brume.drape').open('wb') as out:
        out.write(struct.pack('<4sII',b'DRP1',len(top.dressed),len(bottom.dressed)))
        for fine,cut in zip((top,bottom),pieces):
            out.write(binding(fine,cut))
        out.write(struct.pack('<4sIf',b'XPD4',1,tape_modulus))
        for cut in pieces:
            write_piece(out,fit,cut,'Brume',cut.top)

if __name__=='__main__':
    bake(Path(sys.argv[1] if len(sys.argv)>1 else 'art/social'))
