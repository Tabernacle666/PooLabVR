"""Bake measured patterns and initial donning maps. Python + NumPy + SciPy, offline only."""
import sys
from functools import lru_cache
from scipy.optimize import minimize_scalar
from scipy.spatial import ConvexHull, cKDTree
from patterns import cut, styles, shell, pitch, inch
from pathlib import Path
import numpy as np, struct
scale=1.6002/(1.806-.0159375)
def mannequin(root):
    rig=(root/'Lara17.rig').read_bytes()
    r=4+9*21*12
    for ext in ('bin','face'):
        s=(root/('Lara17.'+ext)).read_bytes()
        p=4
        while s[p]<254:
            g,rgb,metal,n,m=struct.unpack_from('<B3sBII',s,p)
            poses=(1,9,21,1)[g%4]
            assert struct.unpack_from('<I',rig,r)[0]==n
            if g<3 and rgb.hex()=='b87956':
                f=np.frombuffer(s,'<u2',m,p+13).reshape(-1,3)
                x=np.frombuffer(s,'u1',9*n*poses,p+13+m*2).reshape(poses,n,9)[:,:,:6].copy().view('<i2').astype(float)/16000*scale
                w=np.frombuffer(rig,'u1',n*8,r+4).reshape(n,8)
                yield g,x,w,f
            p+=13+2*m+9*n*poses
            r+=4+n*8


def unit(a):
    return a/np.linalg.norm(a,axis=-1,keepdims=True)


class Fitting:
    # Construct a donning envelope solely for the FIRST position. Never consulted
    # by mass, strain, flexion, contacts or the running simulation.
    def __init__(self,root):
        self.bodies=list(mannequin(root))[:2]
        # The same anatomical domain defines both the envelope and its
        # moving frames. Sleeveless panels cannot be donned on a nearby hand.
        arms=(7,8,9,13,14,15,34,35)
        blocks=[]
        for g,x,w,f in self.bodies:
            arm=np.isin(w[:,0],arms)
            blocks.append((g,x[0],~arm,f[~arm[f].any(1)]))
        self.skin=np.concatenate([x[keep] for g,x,keep,f in blocks])
        self.faces=np.concatenate([x[f] for g,x,keep,f in blocks])
        self.ids=[(a,b,c,g) for g,x,keep,f in blocks for a,b,c in f.tolist()]
        self.limbs=self.bodies[0][1][0][~blocks[0][2]]
        self.near=cKDTree(self.faces.mean(axis=1))
        # Anatomical landmarks from the bind pose, only to position the cut.
        trunk=self.bodies[0]
        chest=trunk[1][0][trunk[2][:,0]==23]
        self.shoulder=trunk[1][0][np.isin(trunk[2][:,0],[1,7,13,23,34,35])]
        self.apex=chest[np.argmin(chest[:,2]),1]
        self.crotch=self.bodies[1][1][0]
        self.crotch=self.crotch[abs(self.crotch[:,0])<=pitch/2,1].min()
        # For donning only, centre the waistband on the waist hollow.
        self.waist=min(np.arange(self.crotch,self.apex,pitch/2),
                       key=lambda h: np.linalg.norm(np.diff(self.contour(h)[0],axis=0),axis=1).sum())

        # At a band, measure the tape on the actual triangle section. The
        # broader envelope below is only for dressing without intersections.
        a=self.faces.reshape(-1,3)
        b=np.roll(self.faces,-1,axis=1).reshape(-1,3)
        up=a[:,1]<b[:,1]
        self.edges=a[up],b[up]
        self.natural=minimize_scalar(self.tour, bounds=(self.waist-pitch,self.waist+pitch),
                                     method="bounded").x
        # Use the established 14-inch tennis tape as the source of negative ease.
        self.ease=14/self.tour(self.natural)

    @lru_cache(None)
    def tour(self,y):
        a,b=self.edges
        mask=(a[:,1]<=y)&(b[:,1]>y)
        a,b=a[mask],b[mask]
        p=a+(b-a)*((y-a[:,1])/(b[:,1]-a[:,1]))[:,None]
        return ConvexHull(p[:,[0,2]]).area/inch  # Qhull 2D area is perimeter

    def relaxed(self,y):
        return self.tour(y)*self.ease

    @lru_cache(None)
    def contour(self,y):
        p=self.skin[abs(self.skin[:,1]-y)<=pitch/2][:,[0,2]]
        p=np.vstack((p,p*[-1,1]))
        p=p[ConvexHull(p).vertices]
        center=(p.min(axis=0)+p.max(axis=0))/2
        # Begin at mid-front, increasing towards +X.
        i=np.where((p[:,0]<=0)&(np.roll(p[:,0],-1)>0))[0][0]
        p=np.roll(p,-i,axis=0)
        if p[0,0]!=0:
            p=np.vstack([[0,p[0,1]],p[1:],p[0]])
        p=np.vstack([p,p[0]])
        d=np.cumsum(np.r_[0,np.linalg.norm(np.diff(p,axis=0),axis=1)])
        return p,d/d[-1],center

    @lru_cache(None)
    def clearance(self,y):
        # In each transverse slice find the separating direction between
        # the trunk/legs and each arm. The centre plane of the free corridor
        # bounds only the initial drape, including the peaks of the pleats.
        ring=self.contour(y)[0][:-1]
        result=[]
        for side in (-1,1):
            v=self.limbs
            a=v[(abs(v[:,1]-y)<=pitch/2)&(side*v[:,0]>0)][:,[0,2]]
            if not len(a):continue
            e=np.roll(ring,-1,axis=0)-ring
            d=a[:,None,:]-ring
            t=np.clip((d*e).sum(2)/(e*e).sum(1),0,1)
            diff=d-t[:,:,None]*e
            k=np.unravel_index((diff*diff).sum(2).argmin(),t.shape)
            if not np.any(diff[k]):continue
            n=unit(diff[k])
            inside=(ring@n).max()
            outside=(a@n).min()
            if outside>inside:result.append((n,(inside+outside)/2))
        return result

    def shoulder_path(self,front,back):
        x0,ya,za=front
        x1,yb,zb=back
        # Cover the full path from the front to the back attachment.
        # Leave half a drafting cell of free fall on the outer hull.
        x=self.shoulder[:,0]
        s=self.shoulder[(x>=min(x0,x1)-pitch/2)&(x<=max(x0,x1)+pitch/2)
                        &(self.shoulder[:,1]>=min(ya,yb))]
        s=np.vstack([[ya,za],s[:,1:], [yb,zb]])
        e=s[ConvexHull(s).vertices]
        e=np.roll(e,-np.argmin(np.linalg.norm(e-[ya,za],axis=1)),axis=0)
        end=np.argmin(np.linalg.norm(e-[yb,zb],axis=1))
        if e[:end+1,0].max()<e[:,0].max():e=np.vstack([e[:1],e[:end-1:-1]])
        else:e=e[:end+1]
        return e

    def start(self,pattern):
        thickness=pattern.material.mm/1000
        pts=[]
        for which,*args in pattern.place:
            if which=='court':
                t,row,span,pleat,band=args
                y=self.waist+(row-band/2)*inch
                p,d,c=self.contour(y)
                perimeter=np.linalg.norm(np.diff(p,axis=0),axis=1).sum()
                a=np.array([np.interp(t,d,axis) for axis in p.T])
                x,z=c+(a-c)*max(1,span*inch/perimeter)+unit(a-c)*(pleat*inch+pitch/2)
                v=[x,y,z]
            elif which=='gown':
                t,row,height,span,lip=args
                y=self.apex+(row-height+3)*inch
                p,d,c=self.contour(y)
                perimeter=np.linalg.norm(np.diff(p,axis=0),axis=1).sum()
                t+=lip*thickness/perimeter
                a=np.array([np.interp(t,d,axis) for axis in p.T])
                x,z=c+(a-c)*max(1,span*inch/perimeter)+unit(a-c)*thickness*shell
                v=[x,y,z]
            elif which=='leg':
                idx,side,t,length=args
                v=np.array(pts[idx])
                y=self.crotch-t*length*inch
                leg=self.skin[(abs(self.skin[:,1]-y)<=pitch/2)&(self.skin[:,0]*side>0)][:,[0,2]]
                center=(leg.max(0)+leg.min(0))/2
                radius=(leg.max(0)-leg.min(0))/2+thickness
                a=v[[0,2]]-center
                x,z=center+a*max(1,1/np.linalg.norm(a/radius))
                v=[x,y,z]
            elif which in ('hip','bust'):
                if which=='hip':
                    t,f,level,rise,high,belt=args
                    height=(self.waist-self.crotch-pitch/2) if high else rise*inch
                    y=self.crotch+height*(f+(1-f)*level/rise)+belt*pitch
                else:
                    t,f,level,last=args
                    # Centre the cup/bandeau over the bust. The camisole hangs
                    # from the shoulders down to its own pattern length.
                    y=self.apex+(f-level/2 if last in ("soft","mould") else f-level+3)*inch
                p,d,c=self.contour(y)
                a=np.array([np.interp(t,d,axis) for axis in p.T])
                # The envelope may bridge hollows in the body. The cloth is
                # subsequently free to settle into them.
                x,z=a+unit(a-c)*thickness*shell/2
                v=[x,y,z]
            elif which=='strap':
                a,b,t=args
                x0,ya,za=pts[a];x1,yb,zb=pts[b]
                e=self.shoulder_path(pts[a],pts[b])
                d=np.cumsum(np.r_[0,np.linalg.norm(np.diff(e,axis=0),axis=1)])
                y,z=[np.interp(t*d[-1],d,axis) for axis in e.T]
                outward=unit(np.array([y,z])-np.array([min(ya,yb),(za+zb)/2]))
                y,z=np.array([y,z])+outward*(pitch/2+thickness)
                v=[x0+t*(x1-x0),y,z]
            else:
                i,t,cols=args
                # Keep the gusset folded between the legs while dressing.
                a=np.asarray(pts[i%cols])
                b=np.asarray(pts[cols//2-i])
                v=a+(b-a)*t
                v[0]*=1-np.sin(np.pi*t)*(1-thickness/pitch)
                v[1]=self.crotch-thickness
            if which in ('court','gown','hip'):
                q=np.array([v[0],v[2]])
                for n,limit in self.clearance(v[1]):
                    q-=n*max(0.,q@n-limit)
                v=[q[0],v[1],q[1]]
            pts.append(v)
        return np.asarray(pts)

    def attach(self,p):
        # Local moving frame transports the initial placement to the current
        # animated pose, including seated samples, on change of outfit only.
        f=self.near.query(p)[1]
        a,b,c=self.faces[f].transpose(1,0,2)
        x=unit(b-a)
        z=unit(np.cross(x,c-a))
        y=np.cross(z,x)
        local=np.stack([np.sum((p-a)*ax,axis=1) for ax in (x,y,z)],axis=1)
        return np.array([self.ids[i] for i in f],'<u4'),local


def colour(indices):
    # Disjoint writes within a colour. No assumed maximum valence.
    groups=[]
    used={}
    for j,row in enumerate(indices):
        mask=0
        for i in row:mask|=used.get(i,0)
        c=(mask+1 & ~mask).bit_length()-1
        if c==len(groups):groups.append([])
        groups[c].append(j)
        for i in row:used[i]=used.get(i,0)|(1<<c)
    return groups


def mechanics(pattern):
    # This function depends on the garment alone. No skin, weights or body poses.
    density=pattern.material.density
    thickness=pattern.material.mm/1000
    B=np.array(pattern.material.bend)*1e-6
    C11,C12,C22,C33=pattern.material.tensor
    faces=np.asarray(pattern.faces)
    triangles=np.asarray(pattern.rest)
    plies=np.asarray(pattern.layers)
    a,b,c=triangles.transpose(1,0,2)
    cr=np.cross(b-a,c-a)
    area=np.linalg.norm(cr,axis=1)/2
    assert area.min()>0
    n=unit(cr)
    u=unit(np.cross([0,1,0],n))
    v=np.cross(n,u)
    grad=np.cross(n[:,None,:],np.roll(triangles,1,axis=1)-np.roll(triangles,-1,axis=1))/(2*area[:,None,None])
    du=(u[:,None,:]*grad).sum(axis=2)
    dv=(v[:,None,:]*grad).sum(axis=2)
    assert np.allclose((du[:,:,None]*triangles).sum(axis=1),u)
    assert np.allclose((dv[:,:,None]*triangles).sum(axis=1),v)
    mass=np.zeros(len(pattern.place))
    radius=np.zeros_like(mass)
    edges={}
    hinges=[]
    for j,t in enumerate(faces):
        mass[t]+=area[j]*density*plies[j]/3
        radius[t]=np.maximum(radius[t],thickness*plies[j]/2)
        for k in range(3):
            i,l,r=t[k],t[(k+1)%3],t[(k+2)%3]
            assert (i,l) not in edges
            edge=triangles[j,(k+1)%3]-triangles[j,k]
            d=np.linalg.norm(edge)
            bias=abs(edge@v[j])/d
            bend=np.interp(np.arcsin(min(1,bias)),[0,np.pi/4,np.pi/2],B)
            if (l,i) not in edges:
                edges[i,l]=(j,r,bend,d)
                continue
            other,s,bo,do=edges.pop((l,i))
            rigid=plies[j]==plies[other]==shell
            pressed=j in pattern.creases and other in pattern.creases
            rest=np.arctan2((edge/d)@np.cross(n[j],n[other]),n[j]@n[other]) if rigid or pressed else 0
            # Two half triangles in series. Folded layers can slide in bending.
            compliance=0 if rigid else 2*(area[j]/(bend*plies[j])+area[other]/(bo*plies[other]))/(3*d*do)
            hinges.append(((i,l,r,s),rest,compliance))
    assert np.all(mass>0)
    assert len(set(i for i,j in edges))==len(edges)==len(set(j for i,j in edges))
    stretch=colour(faces)
    bend=colour([h[0] for h in hinges])
    # Signed rest angle and compliance for each hinge. Each field is 16-byte aligned.
    rows=bytearray()
    offsets=[0]
    for group in stretch:
        for i in group:
            inv=0 if plies[i]==shell else 1/(area[i]*plies[i])
            tag=int(plies[i])|((i in pattern.tape)<<31)
            rows+=struct.pack('<4I8f',*faces[i],tag,*du[i],inv,*dv[i],0)
        offsets.append(len(rows)//48)
    for group in bend:
        for i in group:
            ids,theta,alpha=hinges[i]
            rows+=struct.pack('<4I8f',*ids,theta,alpha,0,0,0,0,0,0)
        offsets.append(len(rows)//48)
    # Small Steps: one stress wave crossing the mean material edge, as in Hair02.
    frequency=np.sqrt(max(C11,C22,C33)/density)/np.linalg.norm(
        triangles-np.roll(triangles,1,axis=1),axis=2).mean()
    return mass,radius,rows,offsets,len(stretch),frequency


def bake(root):
    fit=Fitting(root)
    with (root/'Lara17.xpbd').open('wb') as out:
        out.write(struct.pack('<4sI',b'XPD2',len(styles)))
        for style,name in enumerate(styles):
            for top in (True,False):
                pattern=cut(style,top,fit)
                mass,radius,rows,offsets,ns,hz=mechanics(pattern)
                p=fit.start(pattern)
                ids,local=fit.attach(p)
                faces=np.asarray(pattern.faces,dtype='<u4')
                assert np.isfinite(local).all() and np.isfinite(p).all()
                out.write(struct.pack('<8s4f',pattern.material.name.encode(),*pattern.material.tensor))
                out.write(struct.pack('<4If',len(p),len(faces),len(offsets),ns,hz))
                for i in range(len(p)):
                    out.write(struct.pack('<4I8f',*ids[i],*local[i],1/mass[i],*p[i],radius[i]))
                out.write(faces.tobytes())
                out.write(np.asarray(offsets,'<u4').tobytes())
                out.write(rows)
                print(name,'top' if top else 'bottom',len(p),len(faces),
                      round(mass.sum()*1000,1),'g',int(np.ceil(hz/72)),'substeps at 72 Hz')


if __name__=='__main__':
    bake(Path(sys.argv[1] if len(sys.argv)>1 else 'art/social'))
