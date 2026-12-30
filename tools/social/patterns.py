"""Grade the seven designs on the measured body block, in metres.
Rest lengths include cut, ease and pleats. Clearance belongs only to donning.
"""
from dataclasses import dataclass
import numpy as np

inch = .0254
pitch = inch/2                  # drafting grid, half-inch squares
# SI tangents at zero extension and rest bending stiffness from Wang et al.
# Calipers in mm are garment specifications, independent of flexural stiffness.
@dataclass(frozen=True)
class Material:
    name: str
    density: float
    mm: float
    tensor: tuple
    bend: tuple

rib=Material("rib",.276,.65,(42.871021,-.234556,65.166023,83.175644),(46.237591,30.015930,32.243889))
swim=Material("swim",.204,.55,(47.971176,6.834521,104.615456,60.773663),(60.237942,58.803211,51.018833))
denim=Material("denim",.324,1.12,(205.352005,10.234077,1013.88629,53.387184),(64.196457,73.384567,96.951576))
satin=Material("satin",.113,.3,(43.067627,54.373299,171.424835,14.314700),(14.293814,21.951700,20.345654))
plain, fold, shell = 1, 2, 3
high_rise = 12      # nominal worn rise of the stretch-knit block, in inches

def stretch_knit(rise):
    # Design assumption: grade the compliance along the long draw of the
    # knit. A material strain scaled by the draw ratio keeps the same
    # quadratic energy. The circumferential modulus stays unchanged.
    ratio=high_rise/rise
    a,b,c,shear=rib.tensor
    return Material("stretch",rib.density,rib.mm,
                    (a,b/ratio,c/ratio**2,shear/ratio**2),rib.bend)

# Design dimensions are in inches. Widths and lengths on the wearer are
# measured by Fitting. Keep the original sampling of each style.
@dataclass(frozen=True)
class Recipe:
    name: str
    bottom_cols: int
    rise: int
    arch: int
    upper: str
    height: int
    side_drop: float = 0.
    cols: int = 56
    leg: int = 0
    hem: int = 0
    slit: int = 0
    cloth: tuple = (rib,rib)
    pleats: int = 0
    grid: float = pitch/inch

catalogue = (
    Recipe("Brume", 52,4,2, "soft", 6),
    Recipe("Galbe", 52,5,3, "mould", 6,cols=88,cloth=(swim,rib)),
    Recipe("Riviera", 28,7,0, "tank", 9,1.5,cols=48,leg=3,cloth=(rib,denim),grid=1),
    Recipe("Opale", 52,4,2, "evening", 32,1,cols=48,hem=29,cloth=(satin,rib)),
    Recipe("Minuit", 52,4,2, "evening", 43,2,cols=56,slit=22,hem=36,cloth=(satin,rib)),
    Recipe("Tennis", 56,7,0, "tank", 8,1.5,cols=80,leg=2,cloth=(swim,swim),pleats=20),
    Recipe("Noel", 60,high_rise,0, "sleep", 7,cols=56,leg=2),
)
styles=tuple(r.name for r in catalogue)


class Cut:
    def __init__(self,material):
        self.material=material
        self.tape=set()
        self.creases=set()
        self.block,self.dressed=[],[]
        self.faces,self.grain,self.layers=[],[],[]

    @property
    def thickness(self):
        return self.material.mm/1000

    @property
    def rest(self):
        # One rest position per sewn vertex gives the two sides of every
        # seam exactly the same intrinsic edge length, including the diagonals.
        return np.asarray(self.block)[self.faces]

    def node(self,rest,start):
        self.block.append(np.asarray(rest))
        self.dressed.append(np.asarray(start))
        return len(self.block)-1

    def quad(self,ids,plies,strip=False):
        for tri,edge in [((0,1,2),(0,1) if strip else (1,2)),
                         ((0,2,3),(3,2) if strip else (0,3))]:
            self.faces.append([ids[i] for i in tri])
            a,b=edge
            self.grain.append(self.block[ids[b]]-self.block[ids[a]])
            self.layers.append(plies)

    def join(self,lo,hi,plies,tape=False,pressed=False):
        for i in range(len(lo)-1):
            tags=(len(self.faces),len(self.faces)+1)
            if tape:self.tape.update(tags)
            if pressed:self.creases.update(tags)
            self.quad([lo[i],hi[i],hi[i+1],lo[i+1]],plies)

    def strip(self,rows,plies):
        for lo,hi in zip(rows,rows[1:]):
            for i in range(len(lo)-1):
                self.quad([lo[i],lo[i+1],hi[i+1],hi[i]],plies,strip=True)

    def wrap(self,fit,y,t,scale=1.,*,base=None,sweep=0.,pleat=0.,gap=None,lip=0):
        # Draft the midsurface first. Only the donning map expands a shorter
        # band, separates neighbouring layers and opens the lips of a slit.
        if gap is None:gap=self.thickness*shell/2
        p,d,c=fit.contour(y,base)
        a=np.array([np.interp(t*d[-1],d,axis) for axis in p.T])-c
        outward=a/np.linalg.norm(a)
        a=a*max(1,sweep/d[-1])+outward*pleat
        start=c+a+outward*gap+lip*self.thickness*np.array([-outward[1],outward[0]])
        if sweep or pleat:
            for n,limit in fit.clearance(y):
                start-=n*max(0.,start@n+self.thickness-limit)
        x,z=c+a*scale
        return self.node([x,y,z],[start[0],y,start[1]])

    def briefs(self,style,fit):
        sleep=style.upper=="sleep"
        high=not style.leg or sleep
        cols=style.bottom_cols
        full=fit.natural-fit.crotch-pitch/2
        rise=full if high else full*style.rise/high_rise
        mid=fit.crotch+rise+pitch/2
        band=fit.band_scale(mid,cols)
        if not style.leg:self.material=stretch_knit(style.rise)
        rows=round((rise/inch if sleep else high_rise if high else style.rise)/style.grid)
        # Grade the reduction continuously from the seat to the casing.
        # Keep the high-cut leg arch as a fraction of the actual rise.
        rings=[]
        for j in range(rows+2):
            ring=[]
            for i in range(cols):
                arch=rise*style.arch/style.rise*np.sin(2*np.pi*i/cols)**2
                y=fit.crotch+arch+(rise-arch)*min(j,rows)/rows
                if j==rows+1:y+=pitch
                scale=np.interp(y,[fit.seat,mid-pitch/2],[1.,band])
                ease=2*inch*max(0,1-j/rows) if sleep else 0
                base=mid-pitch/2 if j<rows else None
                sweep=fit.contour(y,base)[1][-1]+ease if ease else 0
                ring.append(self.wrap(fit,y,i/cols,scale,base=base,sweep=sweep))
            if rings:
                belt=j>rows
                self.join(rings[-1]+rings[-1][:1],ring+ring[:1],fold if belt else plain,
                          tape=high and belt)
            rings.append(ring)

        # Follow the available width between the two inner thigh sections
        # through the entire gusset, from the front seam to the back seam.
        gusset=round(2/style.grid)
        span=range(-gusset//2,gusset//2+1)
        front=[rings[0][i] for i in span]
        back=[rings[0][cols//2-i] for i in span]
        bridge=[front]
        y=fit.crotch-self.thickness
        walls=[]
        for side in (-1,1):
            _,eq=fit.thigh(y,side)
            walls.append(eq[eq[:,0]*side<0])
        steps=round(4/style.grid)
        for j in range(1,steps):
            t=j/steps
            row=[]
            for i,a,b in zip(span,front,back):
                x,_,z=(1-t)*self.block[a]+t*self.block[b]
                wall=walls[int(i>0)]
                width=np.max((wall[:,1]*z+wall[:,2])/abs(wall[:,0]))
                x=np.sign(i)*min(abs(x),width*abs(i)/(gusset/2))
                row.append(self.node([x,y,z],[x-np.sign(i)*self.thickness*abs(i)/(gusset/2),y,z]))
            bridge.append(row)
        bridge.append(back)
        self.strip(bridge,fold)

        if not style.leg:return
        half=cols//2
        for side in (1,-1):
            a=0 if side==1 else half
            cuff=[rings[0][i] for i in range(a+gusset//2,a+half-gusset//2+1)]
            extra=bridge[-2:0:-1] if side==1 else bridge[1:-1]
            cuff += [r[-1 if side==1 else 0] for r in extra]
            prev=cuff
            steps=round(style.leg/style.grid)
            for j in range(1,steps+1):
                t=j/steps
                y=fit.crotch-t*style.leg*inch
                c,planes=fit.thigh(y,side)
                ring=[]
                for idx in cuff:
                    # Intersect each ray with the actual thigh section.
                    a=self.block[idx][[0,2]]-c
                    ray=a/np.linalg.norm(a)
                    n=planes[:,:2]
                    hit=n@ray
                    valid=hit>0
                    radius=np.min((-(n@c+planes[:,2]))[valid]/hit[valid])
                    x,z=c+ray*max(radius,np.linalg.norm(a))
                    ring.append(self.node([x,y,z],[x+ray[0]*self.thickness,y,z+ray[1]*self.thickness]))
                self.join(ring+ring[:1],prev+prev[:1],fold if j==steps else plain)
                prev=ring

    def evening(self,style,fit):
        # Fit the bodice to the bust and the natural waist. Release the
        # sweep below the seat. Each lip below the slit has a free edge.
        n=style.cols
        neck=fit.apex+3*inch
        bottom=neck-style.height*inch
        waist=(fit.natural-bottom)/inch
        levels=sorted({0.,.5,style.slit,*np.arange(1,waist),waist,
                       *np.arange(style.height,waist,-.5)})
        seat=fit.contour(fit.seat,fit.natural)[1][-1]
        prev=[]
        for j,h in enumerate(levels):
            ring=[]
            for i in range(n+1):
                if i==n and h>=style.slit:
                    ring.append(ring[0])
                    break
                t=(i/n+1/8)%1
                drop=style.side_drop*(1-np.cos(t*4*np.pi))/2
                y=bottom+h*inch
                y-=drop*inch*max(0,(y-fit.apex)/(neck-fit.apex))
                sweep=np.interp(y,[bottom,fit.seat],[style.hem*inch,seat]) if y<fit.seat else 0
                lip=(1 if i==0 else -1) if h<style.slit and i in (0,n) else 0
                ring.append(self.wrap(fit,y,t,base=fit.natural,sweep=sweep,lip=lip,gap=self.thickness*shell+rib.mm/1000))
            if prev:self.join(prev,ring,fold if j in (1,len(levels)-1) else plain)
            prev=ring

    def court(self,style,fit):
        n=4*style.pleats
        length,band=14*inch,1.5*inch
        waist=fit.natural-band/2
        elastic=fit.band_scale(fit.natural,n)
        seat=fit.contour(fit.seat,waist)[1][-1]
        prev=[]
        for j in range(round((length+band)/pitch)+1):
            h=j*pitch
            y=waist+h-length
            belt=h>length
            scale=np.interp(y,[fit.seat,waist],[1.,elastic])
            flare=np.interp(h,[0,6*inch,fit.seat-waist+length],[8,4,0])*inch
            sweep=seat+flare if y<=fit.seat else 0
            depth=.75*inch*max(0,1-h/length)
            ring=[self.wrap(fit,y,i/n,scale,base=waist if h<length else None,
                            sweep=sweep,pleat=depth*(0,1,1,0)[i%4],
                            gap=self.thickness*shell) for i in range(n)]
            ring.append(ring[0])
            if prev:self.join(prev,ring,fold if belt or j==1 else plain,tape=belt,pressed=not belt)
            prev=ring

    def upper(self,style,fit):
        bra=style.upper in ("mould","soft")
        mould=style.upper=="mould"
        sleep=style.upper=="sleep"
        cols=style.cols
        front=cols//4
        height=(fit.apex-fit.natural)/inch+2 if sleep else style.height
        base=fit.apex-(height/2 if bra else height-3)*inch
        lower=max(base,fit.natural)
        band=fit.band_scale(base-pitch/2,cols)
        rows=round(height*inch/pitch*cols/56)
        def level(i):
            side=abs((i+front)%(2*front)-front)/front
            if bra:
                if front<=i<=3*front:return 2+side
                return np.interp(side,[0.,1/front,.5,1],[2.375,5.,6.,3.])
            if sleep:
                if front<=i<=3*front:
                    drop=np.interp(side,[0,.5,1],[1.5,0,2])
                else:
                    drop=np.interp(side,[0,.25,.5,1],[3.25,.75,0,2])
                return height-drop
            return height-style.side_drop*side**2
        prev=[]
        for j in range(-1,rows+1):
            ring=[]
            for i in range(cols):
                y=base+(j/rows*level(i)*inch if j>=0 else -pitch)
                scale=np.interp(y,[base,fit.apex],[band,1.])
                ring.append(self.wrap(fit,y,i/cols,scale,base=lower if j>0 else None))
            if prev:
                for i in range(cols):
                    k=(i+1)%cols
                    cup=mould and j>0 and (0<i<front or 3*front<=i<cols-1)
                    self.quad([prev[i],ring[i],ring[k],prev[k]],
                              shell if cup else fold if mould or j==0 else plain)
            prev=ring

        for side in (-1,1):
            span=range(0,2) if bra else range(-1,2)
            a=[prev[side*(front//2)+i] for i in span]
            b=[prev[2*front-side*(front//2)-i] for i in span]
            start,end=np.asarray(self.block)[a],np.asarray(self.block)[b]
            arc,d=fit.shoulder_path(start,end)
            steps=round(d[-1]/pitch)
            straps=[a]
            for j in range(1,steps):
                t=j/steps
                rail=(1-t)*start+t*end
                yz=np.array([np.interp(t*d[-1],d,axis) for axis in arc.T])
                rail[:,1:]+=yz-rail[:,1:].mean(0)
                k=np.searchsorted(d,t*d[-1])
                tangent=arc[k]-arc[k-1]
                normal=np.array([0,tangent[1],-tangent[0]])/np.linalg.norm(tangent)
                straps.append([self.node(p,p+normal*self.thickness) for p in rail])
            straps.append(b)
            self.strip([r[::-1] for r in straps],fold if mould else plain)


def cut(style,top,fit):
    recipe=catalogue[style]
    p=Cut(recipe.cloth[0 if top else 1])
    if top and recipe.hem:p.evening(recipe,fit)
    elif top:p.upper(recipe,fit)
    else:
        p.briefs(recipe,fit)
        if recipe.pleats:p.court(recipe,fit)
    return p
