from core import *
from nose import hinge,curve
import wheels
def check():
    points=[]
    def vertices(o):
        a=np.empty(len(o.data.vertices)*3,'f')
        o.data.vertices.foreach_get('co',a)
        mat=np.asarray(o.matrix_world)
        return (a.reshape(-1,3)@mat[:3,:3].T+mat[:3,3])*1000
    for o in ALL['TILT_FRONT'].children_recursive:
        if o.type=='MESH':points.append(vertices(o))
    x,y,z=np.concatenate(points).T
    wheel=np.abs(np.abs(x)-1017.27)<wheels.width*.5+3
    bump=np.abs(x)<1165
    gap=clear=1e5
    for degree in range(63):
        a=rad(degree)
        yy=hinge.y+(y-hinge.y)*cos(a)+(z-hinge.z)*sin(a)
        zz=hinge.z+(z-hinge.z)*cos(a)-(y-hinge.y)*sin(a)
        gap=min(gap,np.min(np.hypot(yy[wheel],zz[wheel]-radius))-radius)
        hit=bump&(yy>=665)&(yy<839)
        if np.any(hit):clear=min(clear,np.min(zz[hit])-637.5)
    p=curve(rad(62),1);L=(p[-1]-p[0]).length
    err=0;deviation=0
    for a in np.linspace(0,rad(62),25):
        p=curve(a,1)
        err=max(err,max(abs((b-c).length-L/32) for b,c in zip(p,p[1:])))
        deviation=max(deviation,(p[-1]-hinge-Matrix.Rotation(-a,3,'X')@(V((605,102,1245))-hinge)).length)
    def edges(n):
        x=np.concatenate([vertices(o)[:,0] for o in ALL[n].children_recursive if o.type=='MESH'])
        return np.min(x),np.max(x)
    dual=edges('TYRE_ARO')[0]-edges('TYRE_ARI')[1]
    result=dict(hood_bumper_z_mm=round(float(clear),3),hood_radial_mm=round(float(gap),3),chain_mm=round(L,4),max_link_error_mm=round(err,6),end_error_mm=round(deviation,6),dual_mesh_clearance_mm=round(float(dual),3))
    print(result,flush=True)
    assert err<.01 and deviation<.01 and dual>0 and clear>0 and gap>0
    return result
