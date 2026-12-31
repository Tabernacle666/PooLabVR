"""Build the Brume realHD cut for Clothe01. Units are metres, including the
neutral surface and its immutable calipers. No pose or force is authored."""
from pathlib import Path
import struct
import sys
import numpy as np
from scipy.spatial import ConvexHull
from dress import Fitting, mannequin, unit
from patterns import Cut, inch, pitch, rib, swim, stretch, plain, fold, shell, tape_modulus

# Brume's 1/2" strapping, shoulder length and 6" cup height. One third of
# a strap width per interval. The two inside rails carry the shoulder curve.
detail=3
# Four woven fields of the atlas. No motif spans a seam or a stretch insert.
jersey, mesh, jacquard, tape=range(4)
stable=(0.,0.)
# Sinclair Kiki control waist finish. The hip follows Brume's own ease.
waist_ease=.85
trim=.15+2*pitch  # Original 15 cm trim plus two half-inch rows of rise.
strap_takeup=.05  # Front of each strap, from cup to shoulder seam, metres.
back_takeup=.10   # Total across both wings of the underband, metres.
hip_lift=.02      # Additional waistband lift at donning only, metres.
coverage=.03      # Observed vertical loss at the cup edge in VR, metres.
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

    def piece(self,i,stock,plies,limits,ease,field,uv,across,xyz):
        # Flatten this fitted triangle isometrically in its local grain.
        # Apply the requested take-up only along U.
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

    def panel(self,ids,stock,plies,limits,ease,field,uv,elastic=False,pattern=None,
              lengthwise=False):
        # Lower edge runs from corner 0 to 3. The two ends of a strap
        # are sewn to the full width of the cup and wing, including rails.
        paper=np.asarray([self.dressed[k] for k in ids] if pattern is None else pattern)
        a,b,c,d=paper
        # The existing sewn tape resists extension along the U yarn.
        across=(b-a)+(c-d) if lengthwise else (d-a)+(c-b)
        for tri in ([0,1,2],[0,2,3]):
            i=len(self.faces)
            self.faces.append([ids[k] for k in tri])
            self.texture.append(None)
            self.rest.append(None)
            self.layers.append(None)
            self.piece(i,stock,plies,limits,ease,field,np.asarray(uv)[tri],across,paper[tri])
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

def neckline(fit,root,tilt=None):
    # The front of the neck belongs to the face mesh. Include both sides
    # of its seam with the torso over the full width of the neckband.
    low=fit.shoulder[:,1].max()
    high=low+pitch
    points=[]
    # The same seam crosses the front of both shoulders. Stop at the
    # collar base to exclude the head from the strap envelope.
    shoulders=[]
    for g,x,_,f in mannequin(root):
        if g==1:continue
        skin=x[0]
        shoulders.append(skin[skin[:,1]<=low])
        if tilt is not None:
            origin,axes=tilt
            skin=(skin-origin)@axes+origin
        a=skin[f.ravel()]
        b=skin[np.roll(f,-1,axis=1).ravel()]
        up=a[:,1]<b[:,1]
        edges=a[up],b[up]
        points.extend([fit.section(edges,low),fit.section(edges,high),
                       skin[(skin[:,1]>low)&(skin[:,1]<high)]])
    return low,np.vstack(points)[:,[0,2]],np.vstack(shoulders),tilt

def v_neck(fit,root,neck):
    # The collar rests above the nape and dips to the hollow of the
    # throat. Measure that plane before cutting the two front straps.
    low,q,skin,_=neck
    profile=skin[(abs(skin[:,0])<=pitch/2)&(skin[:,2]<q[:,1].mean())&
                 (skin[:,1]>fit.apex+3*inch)]
    front=profile[profile[:,2].argmax()]
    nape=np.array([0,low,q[:,1].max()])
    z=unit((nape-front)*[0,1,1])
    x=np.array([1,0,0])
    return neckline(fit,root,(nape,np.column_stack([x,np.cross(z,x),z])))

def collar(p,neck,shoulders,rails):
    low,q,_,tilt=neck
    halter=shoulders is None
    # Space the vertices by polar angle. Intersect each ray with the
    # neck, then clear the chord between rays by half the folded caliper.
    hull=ConvexHull(q)
    count=4*int(np.ceil(hull.area/(4*pitch)))*rails
    centre=(q.min(0)+q.max(0))/2
    # The V straddles a centre-front stitch. Brume's side tabs are
    # centred on spans instead, so keep their half-span rotation.
    angle=2*np.pi*(np.arange(count)-(0 if halter else rails/2))/count
    rays=np.stack([np.sin(angle),-np.cos(angle)],axis=1)
    normals=hull.equations[:,:2]
    depth=-(normals@centre+hull.equations[:,2])
    outline=rays/np.max(rays@(normals/depth[:,None]).T,axis=1)[:,None]
    outward=unit((np.roll(outline,-1,axis=0)-outline)[:,::-1]*[1,-1])
    support=((q-centre)@outward.T).max(0)+fold*p.thickness/2
    scale=support/(outline*outward).sum(1)
    contour=centre+outline*np.maximum(scale,np.roll(scale,1))[:,None]

    def sew(rows):
        width=len(rows[0])-1
        p.inserts.append((len(p.faces),width,len(rows)-1))
        for j,(a,b) in enumerate(zip(rows,rows[1:])):
            for i in range(width):
                uv=np.array([[i,j],[i,j+1],[i+1,j+1],[i+1,j]])*pitch*p.repeat/rails
                p.panel([a[i],b[i],b[i+1],a[i+1]],rib,fold,rib.extension,1,jersey,uv,
                        elastic=halter)

    rings=[]
    for j in range(rails+1):
        row=np.array([[x,low+j*pitch/rails,z] for x,z in contour])
        if tilt is not None:
            origin,axes=tilt
            row=(row-origin)@axes.T+origin
        ring=[p.node(v) for v in row]
        rings.append(ring+[ring[0]])
    sew(rings)
    if halter:return rings[0][:-1]
    for sign,edge in shoulders:
        start=sign*count//4 % count
        end=rings[0][start:start+rails+1]
        # Reuse both open edges in opposite winding. There is no separate
        # attachment to the body, and no free end inside the joint.
        a,b=(np.array([p.dressed[i] for i in seam]) for seam in (edge,end))
        length=rails*round(np.linalg.norm((b-a).mean(0))/pitch)
        rows=[edge]
        for j in range(1,length):
            rows.append([p.node(v) for v in a+(b-a)*(j/length)])
        sew(rows+[end])

def front_v(p,neck,peaks,start,end,rails,source):
    # Two adjacent seams share the centre stitch. Each strap is cut
    # directly between its own sewn edges, including their angle.
    rim=collar(p,neck,None,rails)
    for sign in (-1,1):
        cols=range(start,end+1) if sign>0 else range(-end,-start+1)
        cup=[peaks[i] for i in cols]
        first=-rails if sign<0 else 0
        tab=[rim[first+i] for i in range(rails+1)]
        a,b=(np.asarray([p.dressed[i] for i in edge]) for edge in (cup,tab))
        spans=round(np.linalg.norm((b-a).mean(0))/pitch) if source is None else source.inserts[len(p.inserts)][2]
        length=spans*rails
        p.inserts.append((len(p.faces),rails,length))
        prev=cup
        for j in range(1,length+1):
            row=tab if j==length else [p.node(v) for v in a+(b-a)*(j/length)]
            for i in range(rails):
                uv=np.array([[j-1,i],[j,i],[j,i+1],[j-1,i+1]])*[pitch*p.repeat/rails,1/rails]
                p.panel([prev[i],row[i],row[i+1],prev[i+1]],rib,fold,stable,1,
                        tape,uv,elastic=True,lengthwise=True)
            prev=row

def upper(fit,neck,rails=detail,source=None,style='brume'):
    step,around,height,length=pitch/rails,56*rails,12*rails,24*rails
    p=Real(True)
    base=fit.apex-3*inch
    # Read the same sections on both sides of the sewn back band in
    # both grids. The wing is shallower than the cup, so interpolating
    # between whole cup rows would cut across the curve of the ribs.
    stride=detail//rails
    extra=coverage if style!='brume' else 0
    wings=front_block(fit,base,(height+int(np.ceil(extra/step)))*stride,pitch/detail)
    cups=wings[::stride]
    side=around//4
    half=around//2
    start=(side-rails)//2
    end=start+rails
    band=fit.ease
    def sample(section,col):
        q,d=section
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
            if extra and j>0:
                # Continue both cup sections over the chest, tapering the
                # added coverage to zero at centre back. Keep the cradle.
                width=min(1,(half-col)/side)
                h+=(extra/step)*(j/height)*np.sin(width*np.pi/2)**2
            y=base+h*step
            if j<0:
                # Double the depth of the folded cradle under each cup.
                # Return to the original band at the bridge and side seam.
                if style!='brume' and rails<col<side:
                    y+=j*step*np.sin(np.pi*(col-rails)/(side-rails))**2
                ring.append(p.wrap(fit,y,i/around))
                continue
            paths=cups if col<=side else wings
            if col>side:h*=stride
            k=min(int(h),len(paths)-2)
            xz=sample(paths[k],col)*(1-h+k)+sample(paths[k+1],col)*(h-k)
            xz[0]*=1 if i<=half else -1
            q=paths[k][0]
            centre=np.array([0,(q[:,1].min()+q[:,1].max())/2])
            xz+=unit(xz-centre)*p.thickness*(shell if col<=side else fold)/2
            ring.append(p.node([xz[0],y,xz[1]]))
        rings.append(ring)
    # Take the entire circumference adjustment out of the rear half.
    # Use the actual lower edge of the sewn band, including its clearance.
    rear_edge=np.asarray(p.dressed)[rings[0][side:around-side+1]]
    rear_span=np.linalg.norm(np.diff(rear_edge,axis=0),axis=1).sum()
    rear_band=band-back_takeup/rear_span
    if style!='brume':
        rim=np.asarray(p.dressed)[rings[-1]]
        upper_span=np.linalg.norm(rim-np.roll(rim,1,axis=0),axis=1).sum()
        upper_band=band-back_takeup/upper_span
    # Bridge only. Reserve the peak transverse stretch ratio measured on
    # the original bridge (7341b80, donning + 6 s breathing at 72 Hz).
    # Fitted / relaxed times motion / fitted must fit the knit's draw.
    bridge_draw=1.12204
    bridge_ease=bridge_draw/(1+swim.extension[0]/100)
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
                p.panel(ids,rib,fold,rib.extension,band if col<side else rear_band,tape,uv,True)
            elif style!='brume' and j>=height-rails:
                # The upper casing continues over the bridge and centre
                # back to form a second closed loop around the bust.
                uv[:,1]=(idx[:,1]-height+rails)/rails
                p.panel(ids,rib,fold,rib.extension,upper_band,tape,uv,True)
            elif col<rails:
                p.panel(ids,swim,fold,swim.extension,bridge_ease,mesh,uv)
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
                # Double only the power mesh, between the two bound edges.
                else:p.panel(ids,swim,fold,swim.extension,band,mesh,uv)
    if style!='brume':
        p.grid=(around,height+rails,start,end,0,rails)
        p.inserts=[]
        if style=='v':front_v(p,neck,rings[-1],start,end,rails,source)
        return p
    placed=np.asarray(p.dressed)
    shoulders=[]
    ends={}
    p.routes={} if source is None else source.routes
    for sign in (-1,1):
        front=[rings[-1][sign*k] for k in range(start,end+1)]
        rear=[rings[-1][half-sign*k] for k in range(start,end+1)]
        if sign<0:front.reverse();rear.reverse()
        ends[sign]=front,rear
        if source is not None:continue
        first,last=placed[front],placed[rear]
        arc,d=fit.shoulder_path(first,last,neck[2])
        # Space stitches by arc length one strap width outside the bend.
        # Turning by theta adds pitch*theta there, refining the crown.
        tangent=unit(np.diff(arc,axis=0))
        theta=np.arccos(np.clip((tangent[1:]*tangent[:-1]).sum(1),-1,1))
        seam=d+pitch*np.cumsum(np.r_[0,theta,0])
        p.routes[sign]=first,last,arc,d,seam
    for sign,(front,rear) in ends.items():
        first,last,arc,d,seam=p.routes[sign]
        # Share the physical track. Blend out the difference between cup
        # and wing grids on the straight runs before they reach the skin.
        if source is not None:
            front_offset=placed[front]-np.linspace(*first,rails+1)
            rear_offset=placed[rear]-np.linspace(*last,rails+1)
        stations=np.interp(np.linspace(0,seam[-1],length+1),seam,d)
        first_row=int(seam[arc[:,0].argmax()]/seam[-1]*(length//rails))*rails
        front_span=stations[first_row]
        front_ease=1-strap_takeup/front_span
        inside=[front[0 if sign>0 else -1]]
        previous=front
        for j in range(1,length+1):
            dist=stations[j]
            t=dist/d[-1]
            if j==length:row=rear
            else:
                yz=np.array([np.interp(dist,d,axis) for axis in arc.T])
                tangent=unit(arc[np.searchsorted(d,dist)]-arc[np.searchsorted(d,dist)-1])
                normal=np.array([tangent[1],-tangent[0]])
                rail=(1-t)*first+t*last
                rail[:,1:]+=yz-rail[:,1:].mean(0)+normal*p.thickness
                if source is not None:
                    rail=np.linspace(*rail,rails+1)
                    rail+=front_offset*max(0,1-dist/d[1])
                    rail+=rear_offset*max(0,(dist-d[-2])/(d[-1]-d[-2]))
                row=[p.node(a) for a in rail]
            # Only take up the length in front of the collar seam.
            ease=front_ease if j<=first_row else 1
            for i in range(rails):
                chart=np.array([[j-1,i],[j,i],[j,i+1],[j-1,i+1]])*[step*p.repeat,1/rails]
                p.panel([previous[i],row[i],row[i+1],previous[i+1]],rib,fold,(rib.extension[0],0),ease,
                        tape,chart,elastic=True,lengthwise=True)
            previous=row
            inside.append(row[0 if sign>0 else -1])
        edge=inside[first_row:first_row+rails+1]
        shoulders.append((sign,edge[::sign]))
    p.grid=(around,height+rails,start,end,length,rails)
    p.inserts=[]
    collar(p,neck,shoulders,rails)
    return p

def lower(fit,top,rails=detail,source=None):
    step,around,length=pitch/rails,56*rails,24*rails
    p=Real(False)
    # Remove the upper panels and transfer the original half-inch casing.
    # Keep the original circumferential sampling of Brume.
    full_rise=fit.natural-fit.crotch-pitch/2
    rise=full_rise-trim
    rows=round(rise/step)
    gw,gl=4*rails,8*rails
    # Size the quarters on the uncut block, before adding the neckband.
    top_edges=2*around+4*(length-rails)
    reserved=2*top.inserts[0][0]+4*gw*gl+8*(top_edges+2*(gl-gw))
    count=4*((budget-reserved)//(4*(4*(round(full_rise/step)+rails)+16)))
    if source is not None:
        count=4*round(source.grid[0]*rails/(4*detail))
    p.grid=(count,rows+rails,gw,gl,rows)
    assert count>2*gw
    # The old half-pitch search includes vertices down the inner thigh.
    # Don the cut at the actual meeting of the legs on the sagittal plane.
    a,b=fit.edges
    cross=(a[:,0]<0)!=(b[:,0]<0)
    a,b=a[cross],b[cross]
    mid=a-a[:,:1]*(b-a)/(b[:,:1]-a[:,:1])
    crotch=mid[:,1].min()
    waist=crotch+rise
    casing=Real(False)
    for j in range(rails+1):
        for i in range(count):
            casing.wrap(fit,fit.natural+j*step-pitch/2,i/count)
    # Split the chord between the thighs at centre front. Use the same
    # half-inch centre strip on the pattern and the donning surface.
    def wrap_front(cut,y,i):
        k=cut.wrap(fit,y,i/count)
        v=cut.dressed[k]
        if min(i,count-i)<count//4 and y<waist:
            section=fit.section(fit.edges,y)
            x,z=np.abs(section[:,0]),section[:,2]
            thigh=z.argmin()
            if abs(v[0])<x[thigh]:
                centre=z[x<=pitch/2].min()
                v[2]=np.interp(abs(v[0]),[0,x[thigh]],[centre,z[thigh]])-cut.thickness
        return k
    rings=[]
    for j in range(rows+rails+1):
        ring=[]
        for i in range(count):
            arch=2*inch*np.sin(2*np.pi*i/count)**2
            if min(i,count-i)<=count//4:
                # Turn the front half a gusset width above the crotch.
                arch=max(arch,step*gw/2)
            y=crotch+arch+(rise-arch)*j/rows if j<rows else waist+(j-rows)*step
            ring.append(wrap_front(p,y,i))
        rings.append(ring)
    for j in range(rows+rails):
        lo,hi=rings[j:j+2]
        for i in range(count):
            k=(i+1)%count
            ids=[lo[i],hi[i],hi[k],lo[k]]
            # Gather the retained panel into the original relaxed casing.
            y=np.mean([p.dressed[a][1] for a in ids])
            ease=np.interp(y,[fit.seat,fit.natural-pitch/2],[fit.ease,waist_ease])
            idx=np.array([[i,j],[i,j+1],[i+1,j+1],[i+1,j]],float)
            uv=idx*[round(fit.tour(fit.seat)*inch*p.repeat)/count,step*p.repeat]
            col=min(i,count-1-i)
            if j>=rows:
                uv[:,1]=(idx[:,1]-rows)/rails
                paper=[casing.dressed[a-rows*count] for a in ids]
                p.panel(ids,rib,fold,rib.extension,waist_ease,tape,uv,True,pattern=paper)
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

    y=crotch-p.thickness
    walls=[]
    for side in (-1,1):
        _,eq=fit.thigh(y,side)
        walls.append(eq[eq[:,0]*side<0])
    # Follow the lower sagittal envelope between the two seams. Cut
    # the folded knit lengthwise on the original four-inch block.
    ends=np.array([p.dressed[seam[gw//2]] for seam in (front,back)])[:,1:]
    section=np.vstack([ends,mid[mid[:,1]<=ends[0,0],1:]-[p.thickness,0]])
    hull=ConvexHull(section)
    edge=hull.simplices[hull.equations[:,0]<0]
    arc=section[np.unique(edge)]
    arc=arc[arc[:,1].argsort()]
    distance=np.cumsum(np.r_[0,np.linalg.norm(np.diff(arc,axis=0),axis=1)])
    ease=min(1,gl*step/distance[-1])
    # Resolve the two inner-leg curves at the cut spacing. The turning
    # and the narrow centre must have the same width on both grids.
    stations=np.arange(0,gl+1,rails)
    zs=np.interp(stations*distance[-1]/gl,distance,arc[:,1])
    widths=[np.max((wall[:,1,None]*zs+wall[:,2,None])/abs(wall[:,0,None]),axis=0)
            for wall in walls]
    for j in range(1,gl+1):
        if j==gl:row=back
        else:
            row=[]
            h,z=np.array([np.interp(j*distance[-1]/gl,distance,c) for c in arc.T])
            for i,a,b in zip(span,front,back):
                x=(1-j/gl)*p.dressed[a][0]+j/gl*p.dressed[b][0]
                half=np.interp(j,stations,widths[int(i>0)])
                x=np.sign(i)*min(abs(x),max(0.,half-p.thickness)*abs(i)/(gw/2))
                row.append(p.node([x,h,z]))

        for i in range(gw):
            uv=np.array([[i,j-1],[i,j],[i+1,j],[i+1,j-1]])*step*p.repeat
            p.panel([previous[i+1],row[i+1],row[i],previous[i]],rib,fold,rib.extension,
                    ease,jersey,uv[::-1],lengthwise=True)
        previous=row
    # Keep the original fit for grading and the fabric chart. Only the
    # donning map follows the higher hip sections, tapering to zero lift
    # at the leg openings so the gusset stays outside the body.
    fitted,placement=Real(False),Real(False)
    for j,ring in enumerate(rings):
        fraction=min(j/rows,1)
        for i,k in enumerate(ring):
            y=p.dressed[k][1]+pitch*fraction
            wrap_front(fitted,y,i)
            wrap_front(placement,y+hip_lift*fraction,i)
    p.dressed[:len(fitted.dressed)]=fitted.dressed
    p.placement=placement.dressed+p.dressed[len(fitted.dressed):]
    return p

def finish_lower(p):
    # Detail only. The cut, sewing lines and mechanical archive are shared
    # with the previous fit. Use the same four weaves as the top.
    n,m,gw,gl,rows=p.grid
    rails=m-rows
    xyz=np.asarray(p.dressed)
    rings=np.arange(n*(m+1)).reshape(m+1,n)
    gusset=np.asarray(p.faces[2*n*m:]).reshape(gl,gw,2,3)
    facing=np.zeros(len(xyz))

    def paint(quad,field,st):
        for face,tri in ((2*quad,[0,1,2]),(2*quad+1,[0,2,3])):
            p.texture[face]=atlas(field,np.asarray(st)[tri])
            if field==tape:facing[p.faces[face]]=p.thickness

    def stitches(path):
        # Close a whole repeat at the join. Running distance follows the
        # actual edge, including the arch and the return under the gusset.
        d=np.r_[0,np.cumsum(np.linalg.norm(np.diff(xyz[path],axis=0),axis=1))]
        return d*round(d[-1]*p.repeat)/d[-1]

    def binding_strip(i,j,u):
        a,b=u
        v,w=j/rails,(j+1)/rails
        paint(i,tape,[[a,v],[a,w],[b,w],[b,v]])

    waist=stitches(np.r_[rings[-1],rings[-1,0]])
    for i in range(n):
        for j in range(rails):
            binding_strip((rows+j)*n+i,j,waist[i:i+2])

    for side in range(2):
        start=side*n//2+gw//2
        end=(side+1)*n//2-gw//2
        # The two leg openings wind in opposite directions on the bridge.
        back=gusset[:,0,1,1] if side else gusset[::-1,-1,0,0]
        seam=stitches(np.r_[rings[0,start:end+1],back])
        for i in range(end-start):
            for j in range(rails):
                binding_strip(j*n+start+i,j,seam[i:i+2])
        under=seam[end-start:]
        if not side:under=under[::-1]
        for j in range(gl):
            a,b=under[j:j+2]
            for k in range(rails):
                i=k if side else gw-1-k
                v,w=k/rails,(k+1)/rails
                if side:v,w=w,v
                paint(n*m+j*gw+i,tape,[[a,v],[b,v],[b,w],[a,w]])

    # A narrow stitched join frames each open diamond panel. Measure the
    # yarn vertically from the waistband so the leg arch cannot squash it.
    first,last=n//8,3*n//8
    repeat=round(np.linalg.norm(np.diff(xyz[np.r_[rings[0],0]],axis=0),axis=1).sum()*p.repeat)
    for j in range(rails,rows):
        for i in range(n):
            col=min(i,n-1-i)
            ids=[*p.faces[2*(j*n+i)],p.faces[2*(j*n+i)+1][2]]
            height=(xyz[ids,1]-xyz[rings[rows,0],1])*p.repeat
            if col in (first-1,last):
                paint(j*n+i,tape,np.column_stack([height,[0,0,1,1]]))
            elif col<last:
                u=np.array([i,i,i+1,i+1])*repeat/n
                if col<first and i>=n//2:u=repeat-u
                paint(j*n+i,jacquard if col<first else mesh,np.column_stack([u,height]))
    return facing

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
        for (first,a,b),(base,u,v) in zip(surface.inserts,control.inserts,strict=True):
            grid(first,base,a,b,u,v,np.linspace(0,u,a+1),np.linspace(0,v,b+1))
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
    neck=neckline(fit,root)
    from io import BytesIO
    styles=('brume','bustier','v')  # Wardrobe.h, in D-pad order.
    header=struct.pack('<4sIf',b'XPD4',len(styles),tape_modulus)

    def piece(cut,name,outer=None):
        out=BytesIO()
        write_piece(out,fit,cut,name,cut.top,outer=outer)
        return out.getvalue()

    def triangles(cut):
        faces=np.asarray(cut.faces)
        edges=np.sort(np.vstack([faces[:,[k,(k+1)%3]] for k in range(3)]),axis=1)
        rim=2*len(np.unique(edges,axis=0))-len(edges)
        return 2*len(faces)+8*rim

    # Cut and bind the bottom once. All three looks use the exact same
    # bytes, independently of the amount of trim on the upper piece.
    visual,controls,links=BytesIO(),BytesIO(),BytesIO()
    for style in styles:
        neckline_cut=v_neck(fit,root,neck) if style=='v' else neck
        coarse=upper(fit,neckline_cut,1,style=style)
        top=upper(fit,neckline_cut,source=coarse,style=style)
        if style=='brume':
            bottom=lower(fit,top)
            base=lower(fit,coarse,1,bottom)
            bottom_hd=piece(bottom,'Brume realHD',finish_lower(bottom))
            bottom_grid=piece(base,'Brume')
            bottom_links=binding(bottom,base)
        assert triangles(top)+triangles(bottom)<=budget
        visual.write(piece(top,style+' realHD'))
        visual.write(bottom_hd)
        controls.write(piece(coarse,style))
        controls.write(bottom_grid)
        links.write(struct.pack('<II',len(top.dressed),len(bottom.dressed)))
        links.write(binding(top,coarse))
        links.write(bottom_links)
    (root/'Lara17.brume.xpbd').write_bytes(header+visual.getvalue())
    (root/'Lara17.brume.drape').write_bytes(b'DRP1'+links.getvalue()+header+controls.getvalue())

if __name__=='__main__':
    bake(Path(sys.argv[1] if len(sys.argv)>1 else 'art/social'))
