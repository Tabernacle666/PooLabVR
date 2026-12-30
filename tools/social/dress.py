"""Bake measured patterns and initial donning maps. Python + NumPy + SciPy, offline only."""
import sys
from functools import lru_cache
from scipy.optimize import brentq, minimize_scalar
from scipy.spatial import ConvexHull, cKDTree
from patterns import cut, styles, shell, pitch, inch, waist_extension, tape_modulus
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
    # The block is measured from the bind mesh once, in metres. Only the
    # finished pattern and the separate donning map go into the game.
    def __init__(self,root):
        self.bodies=list(mannequin(root))[:2]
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
        trunk=self.bodies[0]
        chest=trunk[1][0][trunk[2][:,0]==23]
        self.shoulder=trunk[1][0][np.isin(trunk[2][:,0],[1,7,13,23,34,35])]
        self.apex=chest[np.argmin(chest[:,2]),1]
        legs=self.bodies[1][1][0]
        self.crotch=legs[abs(legs[:,0])<=pitch/2,1].min()
        a=self.faces.reshape(-1,3)
        b=np.roll(self.faces,-1,axis=1).reshape(-1,3)
        up=a[:,1]<b[:,1]
        self.edges=a[up],b[up]
        hollow=min(np.arange(self.crotch,self.apex,pitch/2),key=self.tour)
        self.natural=minimize_scalar(self.tour,bounds=(hollow-pitch,hollow+pitch),
                                     method="bounded").x
        self.seat=legs[legs[:,2].argmax(),1]
        # Keep the negative ease of the original tennis waistband.
        self.ease=14/self.tour(self.natural)

    @staticmethod
    def section(edges,y):
        a,b=edges
        mask=(a[:,1]<=y)&(b[:,1]>=y)
        a,b=a[mask],b[mask]
        return a+(b-a)*((y-a[:,1])/(b[:,1]-a[:,1]))[:,None]

    @lru_cache(None)
    def tour(self,y):
        return ConvexHull(self.section(self.edges,y)[:,[0,2]]).area/inch

    @lru_cache(None)
    def high_hip(self,waist):
        # Use the upper branch of the hip profile. The same circumference
        # can also occur below the seat, where a band would slide off.
        return brentq(lambda h:self.tour(h)-waist,self.seat,self.natural)

    def relaxed(self,y):
        return self.tour(y)*self.ease

    @lru_cache(None)
    def envelope(self,bottom,top):
        # A taut cloth bridges hollows between contacts. Split at the
        # waist (or a higher underband) so the bust cannot span the hips.
        y=self.skin[:,1]
        p=np.vstack([self.skin[(y>bottom)&(y<top)],
                     self.section(self.edges,bottom),self.section(self.edges,top)])
        h=ConvexHull(p)
        f=h.simplices
        edges=np.vstack([f[:,[0,1]],f[:,[1,2]],f[:,[2,0]]])
        a,b=p[np.unique(np.sort(edges,axis=1),axis=0)].transpose(1,0,2)
        lo=a[:,1]<b[:,1]
        hi=a[:,1]>b[:,1]
        return np.vstack([a[lo],b[hi]]),np.vstack([b[lo],a[hi]])

    @lru_cache(None)
    def contour(self,y,base):
        if base is None or y<self.crotch:
            edges=self.edges
        elif y>=base:
            edges=self.envelope(base,self.shoulder[:,1].max())
        else:
            edges=self.envelope(self.crotch,base)
        q=self.section(edges,y)[:,[0,2]]
        p=np.vstack((q,q*[-1,1]))
        p=p[ConvexHull(p).vertices]
        center=(p.min(axis=0)+p.max(axis=0))/2
        # Begin at mid-front, increasing towards +X.
        i=np.where((p[:,0]<=0)&(np.roll(p[:,0],-1)>0))[0][0]
        p=np.roll(p,-i,axis=0)
        if p[0,0]!=0:
            p=np.vstack([[0,p[0,1]],p[1:],p[0]])
        p=np.vstack([p,p[0]])
        d=np.cumsum(np.r_[0,np.linalg.norm(np.diff(p,axis=0),axis=1)])
        return p,d,center

    @lru_cache(None)
    def thigh(self,y,side):
        q=self.section(self.edges,y)[:,[0,2]]
        q=q[q[:,0]*side>0]
        hull=ConvexHull(q)
        return (q.max(0)+q.min(0))/2,hull.equations

    @lru_cache(None)
    def clearance(self,y):
        # In each transverse slice find the separating direction between
        # the trunk/legs and each arm. Use the available space all the way
        # to the arm so a loose outer layer can keep its pleats.
        ring=self.contour(y,self.natural)[0][:-1]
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
            if outside>inside:result.append((n,outside))
        return result

    def shoulder_path(self,front,back):
        # One path across the whole strap width. Keep the exact attachment
        # edges at either end, even on a sloping neckline.
        ends=np.vstack([front,back])
        x=self.shoulder[:,0]
        a,b=front.mean(0),back.mean(0)
        s=self.shoulder[(x>=ends[:,0].min()-pitch/2)&(x<=ends[:,0].max()+pitch/2)
                        &(self.shoulder[:,1]>=min(a[1],b[1]))]
        q=np.vstack([a[1:],s[:,1:],b[1:]])
        hull=q[ConvexHull(q).vertices]
        hull=np.roll(hull,-np.argmin(np.linalg.norm(hull-a[1:],axis=1)),axis=0)
        end=np.argmin(np.linalg.norm(hull-b[1:],axis=1))
        arc=hull[:end+1]
        if arc[:,0].max()<hull[:,0].max():
            arc=np.vstack([hull[0],hull[:end-1:-1]])
        arc[0],arc[-1]=a[1:],b[1:]
        d=np.cumsum(np.r_[0,np.linalg.norm(np.diff(arc,axis=0),axis=1)])
        return arc,d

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


def grade(pattern,faces,plies):
    # The pattern specifies ease and grain. Give each panel enough yarn to
    # reach the fitting surface in both directions without exceeding its
    # working draw. Never take material away from a looser cut or a pleat.
    paper=np.asarray(pattern.rest)
    target=np.asarray(pattern.dressed)[faces]
    extension=np.tile(np.array(pattern.material.extension,float),(len(faces),1))
    tape=np.zeros(len(faces),bool)
    tape[list(pattern.tape)]=True
    extension[tape,0]=np.minimum(extension[tape,0],waist_extension)
    bounds=1+extension/100
    # Moulded shells retain the fitted shape with zero compliance.
    rigid=plies==shell
    paper[rigid]=target[rigid]
    edges=paper[:,1:]-paper[:,:1]
    n=unit(np.cross(edges[:,0],edges[:,1]))
    u=unit(np.cross([0,1,0],n))
    v=np.cross(n,u)
    # Local fabric chart: the long axis of the strap remains along V
    # even at the top of the shoulder. The skin is only used at fitting.
    axes=np.stack([u,v],axis=2)
    chart=edges@axes
    mapping=np.linalg.solve(chart,target[:,1:]-target[:,:1])
    allowance=np.maximum(1,np.linalg.norm(mapping,axis=2)/bounds)
    chart*=allowance[:,None,:]
    triangles=paper.copy()
    triangles[:,1:]=paper[:,:1]+chart@axes.transpose(0,2,1)
    area=abs(np.linalg.det(chart))/2
    assert np.all(area>0)
    inv=np.linalg.inv(chart)
    gradients=np.concatenate([-inv.sum(axis=2,keepdims=True),inv],axis=2)
    # Two 14-bit fields in hundredths of a percent, separate from plies and tape.
    rates=np.rint(100*extension).astype(np.int64)
    assert np.all((rates>=0)&(rates<1<<14)) and np.all((plies>0)&(plies<4))
    tags=plies|(rates[:,0]<<2)|(rates[:,1]<<16)|(tape.astype(np.int64)<<31)
    return triangles,area,n,v,gradients[:,0],gradients[:,1],tags


def mechanics(pattern):
    density=pattern.material.density
    thickness=pattern.material.mm/1000
    B=np.array(pattern.material.bend)*1e-6
    faces=np.asarray(pattern.faces)
    plies=np.asarray(pattern.layers)
    triangles,area,n,v,du,dv,tags=grade(pattern,faces,plies)
    mass=np.zeros(len(pattern.dressed))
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
            rows+=struct.pack('<4I8f',*faces[i],tags[i],*du[i],inv,*dv[i],0)
        offsets.append(len(rows)//48)
    for group in bend:
        for i in group:
            ids,theta,alpha=hinges[i]
            rows+=struct.pack('<4I8f',*ids,theta,alpha,0,0,0,0,0,0)
        offsets.append(len(rows)//48)
    return mass,radius,rows,offsets,len(stretch)


def bake(root):
    fit=Fitting(root)
    with (root/'Lara17.xpbd').open('wb') as out:
        out.write(struct.pack('<4sIf',b'XPD4',len(styles),tape_modulus))
        for style,name in enumerate(styles):
            for top in (True,False):
                pattern=cut(style,top,fit)
                mass,radius,rows,offsets,ns=mechanics(pattern)
                p=np.asarray(pattern.dressed)
                ids,local=fit.attach(p)
                faces=np.asarray(pattern.faces,dtype='<u4')
                assert np.isfinite(local).all() and np.isfinite(p).all()
                out.write(struct.pack('<8s4f',pattern.material.name.encode(),*pattern.material.tensor))
                # Keep the per-piece layout. The old material clock is reserved.
                out.write(struct.pack('<4I4x',len(p),len(faces),len(offsets),ns))
                for i in range(len(p)):
                    out.write(struct.pack('<4I8f',*ids[i],*local[i],1/mass[i],*p[i],radius[i]))
                out.write(faces.tobytes())
                out.write(np.asarray(pattern.texture,'<f4').tobytes())
                out.write(np.asarray(offsets,'<u4').tobytes())
                out.write(rows)
                print(name,'top' if top else 'bottom',len(p),len(faces),
                      round(mass.sum()*1000,1),'g')


if __name__=='__main__':
    bake(Path(sys.argv[1] if len(sys.argv)>1 else 'art/social'))
