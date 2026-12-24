"""Newton VBD sidecar. Windows named section layout matches LaraTextile.h."""
import mmap, struct, sys, time
from pathlib import Path
import numpy as np
import warp as wp
import newton

def parts(path):
    f=open(path,'rb'); f.read(4)
    r=open(path.with_suffix('.rig'),'rb'); r.seek(4+9*21*12)
    while True:
        g=f.read(1)[0]
        if g==254:
            f=open(path.with_suffix('.face'),'rb'); f.read(4); continue
        if g==255: break
        c,m,v,n=struct.unpack('<3sBII',f.read(12))
        I=np.fromfile(f,'<u2',n).reshape(-1,3).astype('i4')
        D=np.fromfile(f,'u1',[1,9,21,1][g%4]*v*9).reshape(-1,v,9)
        assert struct.unpack('<I',r.read(4))[0]==v
        W=np.fromfile(r,'u1',8*v).reshape(v,8)
        if (g,v) in [(0,30580),(1,15362),(36,17339),(8,23716),(12,23716),(13,5879)] or (g==36 and c.hex()=='204337'):
            yield g,v,D[:,:,:6].copy().view('<i2').astype('f')*(1.6002/(1.806-.0159375)/16000),W,I

def fabric(data,kit):
    panels=[]
    for g,v,X,W,I in data:
        if kit==13 and g<2:
            # Same original vertex IDs as Midnight. Only simulate referenced vertices.
            y=X[0,I,1].mean(1)/(1.6002/(1.806-.0159375))
            I=I[(y>=.101)&(y<=1.565)]
            if not len(I): continue
            a,b,c=X[0,I].transpose(1,0,2)
            I=I[np.linalg.norm(np.cross(b-a,c-a),axis=1)>1.e-8]
            ids,inv=np.unique(I.flatten(),return_inverse=True)
            panels.append((g,X[:,ids],W[ids],inv.reshape(-1,3).astype('i4'),ids+(30580 if g else 0)))
            continue
        if kit==10 and g==36 and v!=17339:
            rows=65 if v==8970 else 93
            grid=np.arange(v//3).reshape(-1,rows)
            a=grid[:,:-1].flatten(); b=np.roll(grid,-1,0)[:,:-1].flatten()
            I=np.vstack((np.stack((a,b,b+1),1),np.stack((a,b+1,a+1),1)))
            X=X.reshape(1,-1,3,3).mean(2); W=W[::3]
            # Smooth the yarn path for the load-bearing sheet.
            X[:,1:-1]=(X[:,:-2]+2*X[:,1:-1]+X[:,2:])*0.25
        elif (kit,g) in [(11,12),(12,8)]:
            X=X[:,:11858]; W=W[:11858]; I=I[I.max(1)<11858]
        elif kit!=11 or g!=13: continue
        panels.append((g,X,W,I))
    return sorted(panels,key=lambda p:p[0])

def build(panels,kit):
    builder=newton.ModelBuilder(up_axis='Y')
    for g,X,W,I in panels:
        a,b,c=X[0,I].transpose(1,0,2)
        I=I[np.linalg.norm(np.cross(b-a,c-a),axis=1)>1.e-8]
        rest=X[0]
        if kit==13:
            # Negative ease across the panel width. Skin targets stay full-size.
            rest=rest.copy()
            rest[:,0]*=1.-.003/np.max(np.abs(rest[:,0]))
        builder.add_cloth_mesh(pos=wp.vec3(0.),rot=wp.quat_identity(),scale=1.,vel=wp.vec3(0.),
            vertices=rest,indices=I.flatten().tolist(),density=.36 if kit==10 else .19,
            tri_ke=110. if kit==10 else 240.,tri_ka=180.,tri_kd=.002,
            edge_ke=.00012 if kit==10 else .00004,edge_kd=.003,particle_radius=.001)
    builder.color(include_bending=True)
    model=builder.finalize()
    solver=newton.solvers.SolverVBD(model,iterations=4,particle_enable_self_contact=True,
        particle_self_contact_margin=.003,particle_self_contact_gap=.001)
    return model,solver

@wp.kernel
def skin(x:wp.array(dtype=wp.vec3), w:wp.array2d(dtype=wp.uint8),
         mat:wp.array2d(dtype=float), lift:float, dst:wp.array(dtype=wp.vec3)):
    i=wp.tid()
    p=x[i]
    q=wp.vec3(0.0)
    total=float(0.0)
    for k in range(4):
        j=int(w[i,k])
        weight=float(w[i,4+k])
        total+=weight
        for r in range(3):
            a=r*4
            q[r]+=weight*(mat[j,a]*p[0]+mat[j,a+1]*p[1]+mat[j,a+2]*p[2]+mat[j,a+3])
    dst[i]=q/total+wp.vec3(0.0,lift,0.0)

@wp.kernel
def follow(q:wp.array(dtype=wp.vec3),v:wp.array(dtype=wp.vec3),
           target:wp.array(dtype=wp.vec3),prev:wp.array(dtype=wp.vec3),reset:int):
    i=wp.tid()
    d=target[i]-prev[i]
    if reset!=0 or wp.length(d)>0.06:
        q[i]=target[i]
        v[i]=wp.vec3(0.0)
    else:
        q[i]+=0.92*d
        v[i]*=0.91
    prev[i]=target[i]

@wp.kernel
def project(mesh:wp.uint64,q:wp.array(dtype=wp.vec3),v:wp.array(dtype=wp.vec3),
            target:wp.array(dtype=wp.vec3),limits:wp.array(dtype=float),gap:float):
    i=wp.tid()
    p=q[i]
    d=p-target[i]
    p=target[i]+d*wp.min(0.975,limits[i]/wp.max(0.000001,wp.length(d)))
    hit=wp.mesh_query_point_no_sign(mesh,p,0.045)
    if hit.result:
        n=wp.mesh_eval_face_normal(mesh,hit.face)
        h=wp.mesh_eval_position(mesh,hit.face,hit.u,hit.v)
        depth=gap-wp.dot(p-h,n)
        if depth>0.0:
            p+=n*wp.min(depth,0.016)
            v[i]=0.82*(v[i]-n*wp.min(0.0,wp.dot(v[i],n)))
    floor=0.08
    if wp.abs(p[0])<5.0 and wp.abs(p[2]-5.4)<2.5:
        floor=0.16
    if wp.abs(p[0])<1.525 and wp.abs(p[2]-6.22)<0.21 and p[1]>0.60:
        floor=0.66
    if p[1]<floor+gap:
        p[1]=floor+gap
        v[i]=wp.vec3(v[i][0],wp.max(0.0,v[i][1]),v[i][2])
    q[i]=p

class Surface:
    def __init__(self,panels):
        self.panels=panels
        self.weights=wp.array(np.vstack([w for _,_,w,_ in panels]),dtype=wp.uint8)
        self.dst=wp.zeros(len(self.weights),dtype=wp.vec3)
        self.pose=-1

    def update(self,pose,mat,lift=0.):
        if self.pose!=pose:
            self.x=wp.array(np.vstack([x[pose%len(x)] for _,x,_,_ in self.panels]),dtype=wp.vec3)
            self.pose=pose
        wp.launch(skin,len(self.dst),[self.x,self.weights,mat,lift,self.dst])

class Outfit:
    def __init__(self,data,kit):
        self.kit=kit
        panels=fabric(data,kit)
        if kit==13:
            self.scatter=np.concatenate([p[4] for p in panels])
            panels=[p[:4] for p in panels]
        self.model,self.solver=build(panels,kit)
        self.a,self.b=self.model.state(),self.model.state()
        self.control=self.model.control()
        self.sheet=Surface(panels)
        self.prev=wp.zeros_like(self.sheet.dst)
        self.mat=wp.zeros((255,12),dtype=float)
        body=[(g,x,w,i) for g,v,x,w,i in data if g<2 or (kit==10 and v==17339)]
        self.body=Surface(body)
        ids=[]; start=0
        for _,x,w,i in body:
            ids.append(i+start); start+=len(w)
        self.indices=wp.array(np.vstack(ids).flatten(),dtype=wp.int32)
        self.mesh=None
        limits=[]
        for g,x,w,i in panels:
            y=x[0,:,1]
            pin=y>1.31
            if g==13: pin=y>.88
            if g==36 and len(w)==1581: pin|=y<.94
            limits.append(np.where(pin,.002,.041 if kit==10 else .019))
        self.limits=wp.array(np.concatenate(limits),dtype=float)
        self.n=len(self.prev)
        print('VBD ready',kit,self.n,wp.get_device(),flush=True)

    def step(self,pose,mat,reset):
        self.mat.assign(mat)
        self.body.update(pose,self.mat,.0133 if self.kit==12 else 0.)
        if self.mesh is None:
            self.mesh=wp.Mesh(points=self.body.dst,indices=self.indices)
        else: self.mesh.refit()
        self.sheet.update(pose,self.mat,.0133 if self.kit==12 else 0.)
        target=self.sheet.dst
        wp.launch(follow,self.n,[self.a.particle_q,self.a.particle_qd,target,self.prev,int(reset)])
        for _ in range(2):
            self.a.clear_forces()
            self.solver.step(self.a,self.b,self.control,None,1./144.)
            self.a,self.b=self.b,self.a
            wp.launch(project,self.n,[self.mesh.id,self.a.particle_q,self.a.particle_qd,target,self.limits,.005 if self.kit==10 else .003])
        diff=self.a.particle_q.numpy()-target.numpy()
        if not np.isfinite(diff).all(): raise RuntimeError('VBD diverged')
        if self.kit==13:
            out=np.zeros((30580+15362,3),dtype='f')
            out[self.scatter]=diff
            return out
        return diff

def run(name,path):
    shared=mmap.mmap(-1,16400+12*(30580+15362),tagname=name)
    wp.set_device('cuda:0' if wp.is_cuda_available() else 'cpu')
    data=list(parts(path))
    outfits={}
    last=seq=0
    last_key=None
    while True:
        s,k,pose,epoch=struct.unpack_from('<4I',shared)
        if s==last or s&1 or k not in (11,12,13):
            time.sleep(.002 if k>=10 else .03)
            continue
        if k not in outfits:
            outfits[k]=Outfit(data,k)
            continue  # rebuild from the newest pose after setup
        mat=np.frombuffer(shared,dtype='<f4',count=255*12,offset=16).copy().reshape(255,12)
        if struct.unpack_from('<I',shared)[0]!=s: continue
        last=s
        key=(epoch,k,pose)
        d=outfits[k].step(pose,mat,last_key!=key)
        if last_key!=key: print('VBD active',k,outfits[k].n,pose,flush=True)
        last_key=key
        struct.pack_into('<4I',shared,16384,seq+1,k,epoch,len(d))
        struct.pack_into('<I',shared,16380,outfits[k].n)
        shared[16400:16400+d.nbytes]=d.tobytes()
        seq=(seq+2)&0xffffffff
        struct.pack_into('<I',shared,16384,seq)

if __name__=='__main__':
    run(sys.argv[1],Path(sys.argv[2]))
