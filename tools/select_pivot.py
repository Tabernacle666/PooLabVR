"""Offline only. Rebuild Pivot.h from an OASIS visit-cache, not the live .gpu file.
python tools/select_pivot.py /path/to/visit-cache  (numpy, scipy)
"""
import sys, re, math
from pathlib import Path
import numpy as np
from scipy.spatial import cKDTree
from scipy.ndimage import maximum_filter

def blocks(a):
    views=np.lib.stride_tricks.sliding_window_view(a,(11,11))[::10,::10]
    return views.reshape(-1,11,11)

def words(a):
    return a[:,1:-1,1:-1].reshape(-1,3,3,3,3).transpose(0,1,3,2,4).reshape(-1,9)

def residuals(z):
    y,x=np.mgrid[:11,:11]
    # Coons interpolation rounded to nearest metre (ties to even).
    b=(z[:,0:1,:]*(10-y)+z[:,-1:,:]*y+z[:,:,:1]*(10-x)+z[:,:,-1:]*x)*10
    b-=((10-y)*((10-x)*z[:,:1,:1]+x*z[:,:1,-1:])+y*((10-x)*z[:,-1:,:1]+x*z[:,-1:,-1:]))
    b=np.rint(b/100).astype('i2')
    v=words(z-b)
    bias=np.rint(v.mean(1)).astype('i2')
    return b,v-bias[:,None],bias

def measure(z,q):
    def slopes(a):
        dx=np.diff(a,axis=2)/50.
        dy=np.diff(a,axis=1)/50.
        return np.concatenate([dx[:,:-1],dx[:,1:]],1),np.concatenate([dy[:,:,:-1],dy[:,:,1:]],1)
    x,y=slopes(z);u,v=slopes(q)
    tilt=np.degrees(np.arctan2(np.sqrt((x-u)**2+(y-v)**2+(x*v-y*u)**2),1+x*u+y*v))
    return np.stack([abs(q-z).max((1,2)),np.sqrt(((q.astype(float)-z)**2).mean((1,2))),np.sqrt((tilt**2).mean((1,2)))],1)

def size(a):
    # Same signed packed residual payload as the 500 m experiment, one length byte.
    v=a.astype('i4')
    width=np.ceil(np.log2(1+((v<<1)^(v>>31)).max(1))).astype(int)
    return 1+(a.shape[1]*width+7)//8

def detrend(v):
    # slopes in metres per step along the two tangent axes
    yy,xx=np.mgrid[-1:2,-1:2]
    xy=np.stack([xx,yy],-1).reshape(9,2).astype('i4')
    coeff=np.rint(v@xy/6).astype('i2')
    return v-coeff@xy.T,coeff

def dihedral(book):
    # Index has 16 bits, each square symmetry takes three more.
    tile=book.reshape(-1,3,3)
    return np.stack([np.rot90(t,k,(1,2)).reshape(-1,9)
                     for t in (tile,tile[:,:,::-1]) for k in range(4)])

def match(err,tree,orbit):
    # Query the transformed source against the small tree instead of expanding the tree.
    dist,ids=tree.query(err,workers=-1)
    best=orbit[0,ids].copy()
    for k,v in enumerate(dihedral(err)[1:],1):
        other,idx=tree.query(v,workers=-1,distance_upper_bound=float(dist.max()+1))
        win=other<dist
        inv=(-k)%4 if k<4 else k
        best[win]=orbit[inv,idx[win]]
        dist[win]=other[win]
    assert np.allclose(dist**2,np.sum((err.astype(float)-best)**2,axis=1))
    return orbit[0,ids],best

def generate(cache):
    files=sorted(cache.glob('*.50.7000.dem.npy'))
    assert len(files)==112, len(files)
    def heights(p):
        return blocks(np.rint(np.nan_to_num(np.load(p))).astype('i2'))
    # Keep geographical sites separate from training.
    learn=np.concatenate([residuals(heights(p)[np.isfinite(blocks(np.load(p))).all((1,2))])[1] for p in files[::2]])
    patterns,counts=np.unique(learn,axis=0,return_counts=True)
    book=patterns[np.argsort(-counts,kind='stable')[:65536]]
    assert len(book)==65536
    tree=cKDTree(book)
    orbit=dihedral(book)
    stages=[];locations=[];sizes=[];pairs=[]
    for p in files[1::2]:
        name,lat,lon=re.match(r'(.+?)\.(-?\d+\.\d+)\.(-?\d+\.\d+)\.',p.name).groups()
        raw=np.load(p.with_name(p.name.replace('dem.npy','cover.npy')))
        protected=blocks(maximum_filter(np.isin(raw,[50,80,90,95]),3))
        ok=((blocks(raw)==80).sum((1,2))<=60)&np.isfinite(blocks(np.load(p))).all((1,2))
        z=heights(p)[ok];protected=protected[ok]
        if not len(z):continue
        b,err,bias=residuals(z)
        plain,aligned=match(err,tree,orbit)
        def rebuild(matches):
            q=b.copy()
            q[:,1:-1,1:-1]+=(matches+bias[:,None]).reshape(-1,3,3,3,3).transpose(0,1,3,2,4).reshape(-1,9,9)
            return q
        # A local trend is optional. Reuse the same book and put the exact
        # quantized coefficients back in world orientation before scoring.
        flat,coeff=detrend(err)
        simple,turned=match(flat,tree,orbit)
        trend=err-flat
        options=[z,b,rebuild(plain),rebuild(aligned),rebuild(simple+trend),rebuild(turned+trend)]
        # One mode byte, nine indices, optional 27 bits for orientation, then local offsets.
        offsets=size(bias.reshape(-1,9))
        planes=size(coeff.reshape(-1,18))
        cost=np.stack([1+size(words(z-b).reshape(-1,81)),np.ones(len(z),int),
                       19+offsets,23+offsets,19+offsets+planes,23+offsets+planes],1)
        m=np.stack([measure(z,h) for h in options],1)
        for j,h in enumerate(options):
            m[((z!=h)&protected).any((1,2)),j]=np.inf
        sizes.append(cost);stages.append(m);pairs.append(np.stack(options,1))
        iy,ix=np.divmod(np.flatnonzero(ok),(raw.shape[1]-1)//10)
        step=50*180/(6371000*math.pi)
        for row,col in zip(iy,ix):
            locations.append((name,float(lat)-(row*10+5-raw.shape[0]//2)*step,float(lon)+(col*10+5-raw.shape[1]//2)*step/math.cos(math.radians(float(lat)))))
    return tuple(map(np.concatenate,[stages,sizes,pairs])),locations

def analyse(data,loc):
    m,cost,pairs=data
    limits=[(0,0,0)]+[(i,1.5,3.2) for i in range(1,5)]
    costs=[];modes=[]
    for limit in limits:
        feasible=(m<=limit).all(2)
        chosen=np.where(feasible,cost,100000).argmin(1)
        costs.append(cost[np.arange(len(m)),chosen]);modes.append(chosen)
    costs=np.array(costs)
    names=np.array([p[0] for p in loc])
    for j,lim in enumerate(limits):
        active=costs[j]<costs[max(0,j-1)]
        print(j,lim,costs[j].sum(),(costs[max(0,j-1)]-costs[j]).sum(),active.sum(),len(set(names[active])))
    return costs,np.array(modes)

# Six contexts, four presentations each. Include each landform on bare ground first.
lanes=[[5,3,2,0],[8,6,1,9],[7,1,3,2],[5,2,1,4],[6,3,9,0],[7,1,8,0]]

def gradients(a):
    x=np.diff(a,axis=2)/50.
    y=np.diff(a,axis=1)/50.
    return np.degrees(np.arctan(np.hypot(np.concatenate([x[:,:-1],x[:,1:]],1),
                                         np.concatenate([y[:,:,:-1],y[:,:,1:]],1))))

def audit(data,costs,modes):
    m,cost,pairs=data
    a=pairs[:,0]
    slope=gradients(a).max((1,2))
    n=np.arange(len(a))
    legal=(m[:,:3] <= (4,1.5,3.2)).all(2)
    old=np.where(legal,cost[:,:3],np.inf).argmin(1)
    before=cost[n,old]
    plain=(m[:,:4] <= (4,1.5,3.2)).all(2)
    d4=np.where(plain,cost[:,:4],np.inf).min(1).astype(int)
    print('old / orientations / orientations and planes',before.sum(),d4.sum(),costs[4].sum())
    result=[]
    for deg in (0,30,45,60):
        sel=slope>=deg
        row=[deg,sel.sum()]
        for choice in (old,modes[4]):
            row.append((sel & (pairs[n,choice]!=a).any((1,2))).sum())
        row.extend([(sel & (costs[4]<costs[3])).sum(),(before-d4)[sel].sum(),(d4-costs[4])[sel].sum()])
        print('slope, blocks, changed old/new, marginal blocks, bytes saved by D4, by trend:',*row)
        result.append(row)
    return result

def camera(a,q,t,slot,target):
    # For the nominal eye trace each changed node through the actual triangles.
    # A half-turn preserves the mesh diagonal. Prefer the view exposing the
    # diagnostic feature, then other 4 m errors, then the complete change.
    side=bool(t%2)!=(slot>=2)
    angle=np.radians(42 if (t in (1,2,3))!=(slot>=2) else 16)
    dist=1000 if side else 600
    # Respect the nominal 45° half-field, existing gap and downward placement.
    # Shift the common target vertically and retreat as needed, without scaling.
    mid=(int(min(a.min(),q.min()))+int(max(a.max(),q.max())))/2
    c,s=np.cos(angle),np.sin(angle)
    def frame(turn):
        distance=dist
        for g in [a,q]:
            z=(5-y)*50*(-1 if turn else 1)
            height=g-mid
            dz=c*z-s*height
            projected=s*z+c*height
            distance=max(distance,np.max(abs(projected)/np.tan(np.radians(40))-dz),
                     np.max(abs((x-5)*50)/np.tan(np.radians(21.5 if side else 40))-dz))
        return math.ceil(distance)
    y,x=np.mgrid[:11,:11]
    first=(11*y[:-1,:-1]+x[:-1,:-1]).reshape(-1,1)
    tri=np.vstack([first+[0,1,11],first+[12,11,1]])
    def visible(g,turn):
        sign=-1 if turn else 1
        eye=frame(turn)*np.array([0,s,-c])
        pts=np.stack([(x-5)*50*sign,g-mid,(5-y)*50*sign],axis=-1).reshape(-1,3)
        v=pts[tri]
        e=v[:,1]-v[:,0];f=v[:,2]-v[:,0];o=eye-v[:,0]
        p=np.cross(pts[:,None,:]-eye,f)
        det=(p*e).sum(-1)
        with np.errstate(divide='ignore',invalid='ignore'):
            u=(p*o).sum(-1)/det
            k=np.cross(o,e)
            w=((pts[:,None,:]-eye)*k).sum(-1)/det
            d=(k*f).sum(-1)/det
        # Do not count triangles incident on the target vertex as blockers.
        incident=(tri[None,:,:]==np.arange(121)[:,None,None]).any(-1)
        return ~((u>=0)&(w>=0)&(u+w<=1)&(d>0)&(d<1)&~incident).any(1).reshape(11,11)
    def score(turn):
        v=visible(a,turn)&visible(q,turn)
        return (v[target],(v&(abs(a-q)==4)).sum(),(v*abs(a-q)).sum())
    turn=max((0,1),key=score)
    return turn,score(turn),frame(turn)

def export(data,loc,costs,modes):
    m,cost,pairs=data
    names=np.array([v[0] for v in loc])
    ids=np.where(costs[4]<costs[3])[0]
    h=modes[4,ids]
    a=pairs[ids,0];q=pairs[ids,h]
    r=q-a
    assert np.all(m[ids,h,0]==4)
    tilt=m[ids,h,2]
    rms=m[ids,h,1]
    count=(abs(r)==4).sum((1,2))
    # Rank relief at the actual displacement, not at an unrelated corner.
    y,x=np.mgrid[1:10,1:10]
    center=a[:,1:10,1:10]
    sides=[a[:,y+dy,x+dx] for dy in (-1,0,1) for dx in (-1,0,1) if dx or dy]
    peak=center-np.maximum.reduce(sides)
    ridge=np.maximum.reduce([center-np.maximum(sides[k],sides[7-k]) for k in range(4)])
    slope=gradients(a)
    steep=np.maximum.reduce([slope[:,y,x],slope[:,y-1,x],slope[:,y,x-1],
                             slope[:,y+9,x-1],slope[:,y+10,x-1],slope[:,y+9,x]])
    ledge=np.maximum(abs(np.diff(a[:,1:-1,:],2,axis=2)),abs(np.diff(a[:,:,1:-1],2,axis=1)))
    delta=abs(r[:,1:10,1:10])
    features={3:ridge,5:steep,6:ledge,7:np.where(peak>0,steep,-np.inf)}
    scores={1:tilt,2:rms,4:count,8:np.ptp(a,axis=(1,2)),9:np.where(h>=4,costs[0,ids]-costs[4,ids],-np.inf)}
    pools={}
    for j in range(1,10):
        mask=delta>0 if j==7 else delta==4
        field=np.where(mask,features.get(j,delta),-np.inf)
        score=scores[j] if j in scores else field.max((1,2))
        order=np.lexsort((ids,costs[4,ids]-costs[0,ids],-score))
        pools[j]=[(k,np.unravel_index(field[k].argmax(),(9,9))) for k in order if np.isfinite(score[k])]
    used=set();chosen={}
    for j in (5,8,7,6,3,9,1,2,4):
        for t,line in enumerate(lanes):
            if j not in line:continue
            slot=line.index(j)
            for k,(y,x) in pools[j]:
                i=ids[k]
                if names[i] in used:continue
                target=(y+1,x+1)
                turn,view,dist=camera(a[k],q[k],t,slot,target)
                if not view[0] or not view[1]:continue
                used.add(names[i]);chosen[t,slot]=(i,h[k],turn,dist)
                print(t,j,names[i],h[k],slope[k].max().round(1),np.ptp(a[k]),int(r[k][target]),view[1])
                break
    span=np.ptp(pairs[:,0],axis=(1,2))
    med=np.median([span[i] for i,h,d,r in chosen.values()])
    for t,line in enumerate(lanes):
        if 0 in line:
            i=next(i for i in np.argsort(abs(span-med),kind="stable") if names[i] not in used)
            slot=line.index(0)
            dist=camera(pairs[i,0],pairs[i,0],t,slot,(5,5))[2]
            chosen[t,slot]=(i,0,0,dist);used.add(names[i])
    assert len(chosen)==len(used)==24
    out=['#pragma once','// Generated by tools/select_pivot.py. GLO-30 / ESA WorldCover. No runtime fetch.',
         'namespace Relief {','struct Site {const char* name; double lat,lon; int band,mode,turn,distance,before,after; short z[121],delta[81];};',
         'inline constexpr Site sites[]={']
    def packed(a):return '{'+','.join(map(str,a.ravel()))+'}'
    for t,line in enumerate(lanes):
        for slot,j in enumerate(line):
            i,h,turn,dist=chosen[t,slot];name,lat,lon=loc[i]
            a=pairs[i,0];q=pairs[i,h]
            if turn:a=a[::-1,::-1];q=q[::-1,::-1]
            d=q-a
            assert not np.any(d[[0,-1]]) and not np.any(d[:,[0,-1]])
            assert not j or costs[0,i]>costs[4 if j else 0,i]
            out.append('{"%s",%.8f,%.8f,%d,%d,%d,%d,%d,%d,%s,%s},'%(name,float(lat),float(lon),j,h,turn,dist,costs[0,i],costs[4 if j else 0,i],packed(a),packed(d[1:-1,1:-1])))
    rows=audit(data,costs,modes)
    out+=['};','inline constexpr int slopeAudit[][7]={'+','.join(packed(np.array(row)) for row in rows)+'};',
          'inline constexpr int blocksMeasured=%d;'%len(m),
          'inline constexpr int interiorBytes[]='+packed(costs.sum(1))+';','}']
    (Path(__file__).resolve().parents[1]/'src/acuite/Pivot.h').write_text('\n'.join(out)+'\n',encoding='utf8')
if __name__=='__main__':
    data,loc=generate(Path(sys.argv[1]))
    export(data,loc,*analyse(data,loc))
