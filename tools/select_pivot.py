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
    stages=[];locations=[];sizes=[];pairs=[]
    for p in files[1::2]:
        name,lat,lon=re.match(r'(.+?)\.(-?\d+\.\d+)\.(-?\d+\.\d+)\.',p.name).groups()
        raw=np.load(p.with_name(p.name.replace('dem.npy','cover.npy')))
        protected=blocks(maximum_filter(np.isin(raw,[50,80,90,95]),3))
        ok=((blocks(raw)==80).sum((1,2))<=60)&np.isfinite(blocks(np.load(p))).all((1,2))
        z=heights(p)[ok];protected=protected[ok]
        if not len(z):continue
        b,err,bias=residuals(z)
        ids=tree.query(err,workers=-1)[1]
        q=b.copy()
        q[:,1:-1,1:-1]+=(book[ids]+bias[:,None]).reshape(-1,3,3,3,3).transpose(0,1,3,2,4).reshape(-1,9,9)
        # identical boundaries and material labels are common to all options
        cost=np.stack([1+size(words(z-b).reshape(-1,81)),np.ones(len(z),int),19+size(bias.reshape(-1,9))],1)
        m=np.stack([measure(z,h) for h in [z,b,q]],1)
        for j,h in enumerate([z,b,q]):
            m[((z!=h)&protected).any((1,2)),j]=np.inf
        sizes.append(cost);stages.append(m);pairs.append(np.stack([z,b,q],1))
        iy,ix=np.divmod(np.flatnonzero(ok),(raw.shape[1]-1)//10)
        step=50*180/(6371000*math.pi)
        for row,col in zip(iy,ix):
            locations.append((name,float(lat)-(row*10+5-raw.shape[0]//2)*step,float(lon)+(col*10+5-raw.shape[1]//2)*step/math.cos(math.radians(float(lat)))))
    return tuple(map(np.concatenate,[stages,sizes,pairs])),locations

def analyse(data,loc):
    m,cost,pairs=data
    limits=[(0,0,0)]+[(i,1.5,3.2) for i in range(1,6)]+[(5,1.5,4.5),(5,2,4.5),(6,2,4.5),(7,2,4.5)]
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

# Rows are six material × cover lanes. Every lane has a matched 4/5 pair,
# an independent probe and one further probe or an identity control.
# The raw samples and decoded alternatives ship together. No user files needed.
lanes=[[4,5,1,0],[5,4,2,6],[4,5,3,8],[5,4,3,7],[4,5,2,0],[5,4,9,0]]
def export(data,loc,costs,modes):
    m,cost,pairs=data
    names=np.array([v[0] for v in loc])
    pools={}
    for j in range(10):
        ids=np.where(costs[j]<costs[j-1])[0] if j else np.arange(len(m))
        h=modes[j,ids]
        a=pairs[ids,0];q=pairs[ids,h]
        r=q-a
        # Put the actual maximum inside the field, not beyond its cut edge.
        valid=(np.abs(r[:,4:7,4:7]).max((1,2))==np.abs(r).max((1,2)))
        local=a[:,3:8,3:8]
        span=np.ptp(local,axis=(1,2))
        valid&=span>0
        if j in (4,5):valid&=(h==2)
        if not j:valid&=np.ptp(a,axis=(1,2))>0
        # Select representative errors, tilt, span and economic benefit within each increment.
        energy=np.mean(r[:,3:8,3:8].astype(float)**2,(1,2))**.5
        features=np.column_stack((energy,m[ids,h,2],span,costs[0,ids]-costs[j,ids]))
        median=np.median(features[valid],axis=0)
        scale=np.std(features[valid],axis=0)
        score=(((features-median)/np.where(scale==0,1,scale))**2).sum(1)
        pools[j]=[(int(ids[i]),int(h[i]),features[i]) for i in np.argsort(score,kind='stable') if valid[i]]
    # No geographical repeat. Resolve the rarest cells first.
    chosen={};used=set()
    for j in sorted(pools,key=lambda j:len(pools[j])):
        for t,line in enumerate(lanes):
            if j not in line:continue
            i,h,features=next(row for row in pools[j] if names[row[0]] not in used)
            used.add(names[i]);chosen[t,line.index(j)]=(i,h)
    assert len(chosen)==len(used)==24
    out=['#pragma once','// Generated by tools/select_pivot.py. GLO-30 / ESA WorldCover. No runtime fetch.',
         'namespace Relief {','struct Site {const char* name; double lat,lon; int band,mode,before,after; short z[121],delta[81];};',
         'inline constexpr Site sites[]={']
    def packed(a):return '{'+','.join(map(str,a.ravel()))+'}'
    for t,line in enumerate(lanes):
        for slot,j in enumerate(line):
            i,h=chosen[t,slot];name,lat,lon=loc[i]
            a=pairs[i,0];q=pairs[i,h]
            d=q-a
            assert not np.any(d[[0,-1]]) and not np.any(d[:,[0,-1]])
            assert not j or costs[0,i]>costs[j,i]
            out.append('{"%s",%.8f,%.8f,%d,%d,%d,%d,%s,%s},'%(name,float(lat),float(lon),j,h,costs[0,i],costs[j,i],packed(a),packed(d[1:-1,1:-1])))
    out+=['};','inline constexpr int blocksMeasured=%d;'%len(m),
          'inline constexpr int interiorBytes[]='+packed(costs.sum(1))+';','}']
    (Path(__file__).resolve().parents[1]/'src/acuite/Pivot.h').write_text('\n'.join(out)+'\n',encoding='utf8')
if __name__=='__main__':
    data,loc=generate(Path(sys.argv[1]))
    export(data,loc,*analyse(data,loc))
