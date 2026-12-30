"""Paper cuts in inches, converted to metres. Measurements are baked offline. Grain runs around the body.
An edge shared by two panels is a sewn seam, with independent rest metrics.
The measured donning map is independent of the rest data.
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
    # Declared working extension in percent, across and along the grain.
    # Sources and correspondence to the Wang swatches in docs/social/Hair02.md.
    extension: tuple

rib=Material("rib",.276,.65,(42.871021,-.234556,65.166023,83.175644),(46.237591,30.015930,32.243889),(100,20))
swim=Material("swim",.204,.55,(47.971176,6.834521,104.615456,60.773663),(60.237942,58.803211,51.018833),(50.80,58.24))
denim=Material("denim",.324,1.12,(205.352005,10.234077,1013.88629,53.387184),(64.196457,73.384567,96.951576),(15.30,11.40))
satin=Material("satin",.113,.3,(43.067627,54.373299,171.424835,14.314700),(14.293814,21.951700,20.345654),(10,0))
plain, fold, shell = 1, 2, 3
# Bound elastics share the extension of the shorter of tape and casing.
waist_extension=125
# Balaji Super Spandex, lower specified pull at 50% extension per cm
# of width. Convert gram-force to N, then to membrane stiffness in N/m.
tape_modulus=.240*9.80665/(.01*.50)
stretch=Material("stretch",rib.density,rib.mm,rib.tensor,rib.bend,rib.extension)

# Centre-front distances down from the neckline, stock petite dress block.
# Both dresses retain eight gores. Only the hem sweep and opening differ.
bodice = ((0,27),(3,30),(6,20),(9,15),(12,20),(16,27),(19,28))

def dress_widths(length, hem):
    return ((0,hem),)+tuple((length-down,width) for down,width in reversed(bodice))


@dataclass(frozen=True)
class Recipe:
    name: str
    bottom: tuple
    upper: str
    height: int
    side_drop: float = 0.
    tank: tuple = ()
    strap: int = 0
    cols: int = 56
    leg: int = 0
    skirt: tuple = ()  # (height above hem in inches, circumference)
    slit: int = 0
    cloth: tuple = (rib,rib)
    pleats: int = 0
    grid: float = pitch/inch

catalogue = (
    Recipe("Brume", (24,26,4,2), "soft", 6,strap=12),
    Recipe("Galbe", (23,26,5,3), "mould", 6,strap=11,cols=88,cloth=(swim,rib)),
    Recipe("Riviera", (24,29,7,0), "tank", 9,1.5,tank=(26,27),strap=10,cols=48,leg=3,cloth=(rib,denim),grid=1),
    Recipe("Opale", (23,26,4,2), "evening", 32,1,cols=48,
           skirt=dress_widths(32,29),cloth=(satin,rib)),
    Recipe("Minuit", (23,26,4,2), "evening", 43,2,cols=56,slit=22,
           skirt=dress_widths(43,36),cloth=(satin,rib)),
    Recipe("Tennis", (23,27,7,0), "tank", 8,1.5,tank=(20,29),strap=10,cols=80,
           leg=2,cloth=(swim,swim),pleats=20),
    Recipe("Noel", (), "sleep", 7,cols=56,leg=2),
)
styles=tuple(r.name for r in catalogue)


class Cut:
    def __init__(self,material,nordic):
        self.material=material
        # Keep the original repeat scale. Use a whole number of repeats
        # around closed panels so the knit meets at the sewing line.
        self.repeat=10 if nordic else 9
        self.turn=[]
        self.texture=[]
        self.tape=set()
        self.creases=set()
        self.dressed, self.faces, self.rest, self.layers = [], [], [], []

    def node(self,position,t=None):
        self.turn.append(t)
        self.dressed.append(np.array(position))
        return len(self.dressed)-1

    @property
    def thickness(self):
        return self.material.mm/1000

    def wrap(self,fit,y,t,*,base=None,sweep=0.,pleat=0.,gap=None,lip=0):
        # Placement is independent of the paper pattern and its material.
        if gap is None:gap=self.thickness*shell/2
        p,d,c=fit.contour(y,base)
        a=np.array([np.interp(t*d[-1],d,axis) for axis in p.T])-c
        outward=a/np.linalg.norm(a)
        start=c+a*max(1,sweep/d[-1])+outward*(gap+pleat)
        start+=lip*self.thickness*np.array([-outward[1],outward[0]])
        if sweep or pleat:
            for n,limit in fit.clearance(y):
                start-=n*max(0.,start@n+self.thickness-limit)
        return self.node([start[0],y,start[1]],t)

    def quad(self,ids,points,plies,uv=None):
        # Independent corners on either side of a seam share a physical
        # vertex. A back or side panel must not collapse in projection.
        if uv is None:
            t=np.array([self.turn[i] for i in ids])
            t-=np.rint(t-t[0])
            uv=np.column_stack([t*self.around,[self.dressed[i][1]*self.repeat for i in ids]])
        uv=np.asarray(uv)+.5
        for tri in ([0, 1, 2], [0, 2, 3]):
            self.faces.append([ids[i] for i in tri])
            self.rest.append(np.array(points)[tri]*inch)
            self.layers.append(plies)
            self.texture.append(uv[tri])

    def strip(self, rows, length, plies, width=.5):
        # Rows go from attachment A to attachment B, transverse grain.
        for j,(lo,hi) in enumerate(zip(rows,rows[1:])):
            for i in range(len(lo)-1):
                step=length/(len(rows)-1)
                chart=np.array([[i,j],[i+1,j],[i+1,j+1],[i,j+1]])*[width,step]
                self.quad([lo[i],lo[i+1],hi[i+1],hi[i]],
                          np.column_stack([chart,np.zeros(4)]),plies,chart*(inch*self.repeat))

    def briefs(self, style, fit):
        # A continuous folded waistband is sewn to the upper row.
        sleep = style.upper=="sleep"
        if sleep:
            rise=(fit.natural-fit.crotch-pitch/2)/inch
            arch=0
            seat=fit.tour(fit.crotch)+2
            waist=fit.tour(fit.natural)
        else:
            waist,seat,rise,arch=style.bottom
        # Keep the paper rise and the width of the side seam. The actual
        # wearing line of briefs comes from the hip girth of the design.
        mid=fit.crotch+rise*inch+pitch/2 if style.leg else fit.high_hip(waist)
        worn=rise if style.leg else (mid-fit.crotch-pitch/2)/inch
        band=fit.relaxed(mid)
        self.around=8 if sleep else round(seat*inch*self.repeat)
        cols=round(seat/style.grid/4)*4
        if not style.leg:self.material=stretch
        rows=round(rise/style.grid)
        gusset = round(2/style.grid)
        spans=np.linspace(seat,waist,rows+1)
        if sleep:
            # Follow the seat and hip, releasing two inches at the leg openings.
            for j,f in enumerate(np.linspace(0,1,rows+1)):
                spans[j]=fit.tour(fit.crotch+f*rise*inch)+2*(1-f)
        def leg(i,height=rise):
            t=min(i%cols,cols-i%cols)/cols
            return (height-(rise-arch))*np.sin(2*np.pi*t)**2
        rings=[]
        for j in range(rows+1):
            ring=[]
            for i in range(cols):
                y=fit.crotch+inch*(leg(i,worn)*(1-j/rows)+worn*j/rows)
                ring.append(self.wrap(fit,y,i/cols,base=mid-pitch/2 if j<rows else None,
                                      sweep=spans[j]*inch if style.leg else 0))
            rings.append(ring)
        rings.append([self.wrap(fit,mid+pitch/2,i/cols) for i in range(cols)])
        for j in range(rows+1):
            for i in range(cols):
                k=(i+1)%cols
                def uv(col,row):
                    if j==rows:
                        return [col*band/cols,(row-j)*.5,0]
                    v=row/rows
                    # Join front and back at the two side seams.
                    panel=cols//8 if sleep else cols//2
                    centre=round((i+.5)/panel)*panel
                    return [(col-centre)*spans[row]/cols,
                            leg(col)*(1-v)+v*rise,0]
                if j==rows:self.tape.update((len(self.faces),len(self.faces)+1))
                self.quad([rings[j][i],rings[j+1][i],rings[j+1][k],rings[j][k]],
                          [uv(i,j),uv(i,j+1),uv(i+1,j+1),uv(i+1,j)],
                          fold if j==rows else plain)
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
                x,_,z=(1-t)*self.dressed[a]+t*self.dressed[b]
                wall=walls[int(i>0)]
                width=np.max((wall[:,1]*z+wall[:,2])/abs(wall[:,0]))
                x=np.sign(i)*min(abs(x),width*abs(i)/(gusset/2))
                row.append(self.node([x-np.sign(i)*self.thickness*abs(i)/(gusset/2),y,z]))
            bridge.append(row)
        bridge.append(back)
        self.strip(bridge,4,fold,2/gusset)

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
                    a=self.dressed[idx][[0,2]]-c
                    ray=a/np.linalg.norm(a)
                    n=planes[:,:2]
                    hit=n@ray
                    valid=hit>0
                    radius=np.min((-(n@c+planes[:,2]))[valid]/hit[valid])
                    x,z=c+ray*max(radius,np.linalg.norm(a))
                    ring.append(self.node([x+ray[0]*self.thickness,y,z+ray[1]*self.thickness]))
                n=len(cuff)
                for i in range(n):
                    k=(i+1)%n
                    def point(col,row):
                        return [col*(seat/2+4+row/steps)/n,-row*style.leg/steps,0]
                    turns=round((seat/2+4)*inch*self.repeat)
                    chart=np.array([[i,j],[i,j-1],[i+1,j-1],[i+1,j]])*[turns/n,-style.leg*inch*self.repeat/steps]
                    self.quad([ring[i],prev[i],prev[k],ring[k]],
                              [point(i,j),point(i,j-1),point(i+1,j-1),point(i+1,j)],
                              fold if j==steps else plain,chart)
                prev=ring

    def evening(self,style,fit):
        # The panel closes along one side seam. Below the slit tip, each
        # lip owns its vertices and its own free boundary.
        n=style.cols
        height,width=zip(*style.skirt)
        self.around=round(max(width)*inch*self.repeat)
        prev=[]
        paper=[]
        # Long straight grain below the waist uses inch rows. Preserve
        # half-inch sampling over the bodice, and exact slit and hem levels.
        waist=style.height-9
        levels=sorted({0.,.5,style.slit,*range(1,waist),*np.arange(waist,style.height+.5,.5)})
        for j,y in enumerate(levels):
            ring=[]
            for i in range(n+1):
                if i==n and y>=style.slit:
                    ring.append(ring[0])
                    break
                t=(i/n+1/8)%1
                hem=style.side_drop*(1-np.cos(t*4*np.pi))/2
                level=y-hem*max(0,(y-height[-2])/(style.height-height[-2]))
                span=np.interp(y,height,width)
                lip=(1 if i==0 else -1) if y<style.slit and i in (0,n) else 0
                ring.append(self.wrap(fit,fit.apex+(level-style.height+3)*inch,t,
                                      base=fit.natural,sweep=span*inch,lip=lip,
                                      gap=self.thickness*shell+rib.mm/1000))
                paper.append((level,span))
            if prev:
                def point(i,row):
                    level,span=paper[row[i]]
                    # Cut eight symmetric gores. A changing circumference
                    # must not shear a single flat sheet at the closing seam.
                    return [(i-centre)*span/n,level,0]
                for i in range(n):
                    gore=n//8
                    centre=(i//gore+.5)*gore
                    self.quad([prev[i],ring[i],ring[i+1],prev[i+1]],
                              [point(i,prev),point(i,ring),point(i+1,ring),point(i+1,prev)],
                              fold if j in (1,len(levels)-1) else plain)
            prev=ring

    def court(self, style, fit):
        # A pleated outer skirt over independent stretch shorts. The folded
        # casing carries a shorter, tension-only elastic tape along its grain.
        n=4*style.pleats
        self.around=round(fit.tour(fit.seat)*inch*self.repeat)
        length,band,relaxed=14,1.5,fit.relaxed(fit.natural)
        def panel(i,h):
            width=np.interp(h,[0,6,10,length],[35,31,27,17])
            depth=.75*(1-h/length)
            return width,depth*(0,1,1,0)[i%4]
        rows=[]
        for j in range(2*length+int(2*band)+1):
            y=j*.5
            ring=[]
            for i in range(n):
                span,z=panel(i,y)
                h=fit.natural+(y-length-band/2)*inch
                ring.append(self.wrap(fit,h,i/n,base=fit.natural-band*inch/2 if y<length else None,
                                      sweep=span*inch if y<length else 0,pleat=z*inch,
                                      gap=self.thickness*shell))
            if rows:
                belt=y>length
                for i in range(n):
                    k=(i+1)%n
                    def point(col,h):
                        if belt:return [col*relaxed/n,h,0]
                        span,z=panel(col,h)
                        return [(col-4*(i//4)-2)*span/n,h,-z]
                    tags=(len(self.faces),len(self.faces)+1)
                    if belt:self.tape.update(tags)
                    else:self.creases.update(tags)
                    self.quad([rows[-1][i],ring[i],ring[k],rows[-1][k]],
                              [point(i,y-.5),point(i,y),point(i+1,y),point(i+1,y-.5)],
                              fold if belt or j==1 else plain)
            rows.append(ring)

    def upper(self, style, fit):
        # A turned camisole hem has two plies but no sewn-in elastic.
        # Only a bra has a tensioned underband.
        bra = style.upper in ("mould","soft")
        mould = style.upper=="mould"
        cols=style.cols
        front=cols//4
        height=style.height
        sleep=style.upper=="sleep"
        if sleep:
            # Crop the hem above the waist and take the peaks three inches
            # above the bust. The remaining gap exposes the natural waist.
            height=(fit.apex-fit.natural)/inch+2
        base=fit.apex-(height/2 if bra else height-3)*inch
        band=fit.relaxed(base-pitch/2) if bra else fit.tour(base)
        self.around=8 if sleep else round(fit.tour(fit.apex)*inch*self.repeat)
        rows=round(height*inch/pitch*cols/56)
        def level(i,j):
            side=abs((i+front)%(2*front)-front)/front
            if bra:
                # Narrow wing at centre back, rise to the cup on either side.
                if front<=i<=3*front:
                    return j/rows*(2+side)
                # V between the moulds
                return j/rows*np.interp(side,[0.,1/front,.5,1],[2.375,5.,6.,3.])
            if sleep:
                # Scalloped V at centre front, rising to the two strap roots.
                if front<=i<=3*front:
                    drop=np.interp(side,[0,.5,1],[1.5,0,2])
                else:
                    drop=np.interp(side,[0,.25,.5,1],[3.25,.75,0,2])
                return j/rows*(height-drop)
            return j/rows*(height-style.side_drop*side**2)
        grid=[]
        for j in range(-1,rows+1):
            ring=[]
            for i in range(cols):
                y=base+(level(i,j)*inch if j>=0 else -pitch)
                ring.append(self.wrap(fit,y,i/cols,base=max(base,fit.natural) if j>0 else None))
            grid.append(ring)
        # Size the shaped knit at each horizontal section. The straight
        # grain of each gore passes through its centre, including at the seam.
        if not bra:
            if sleep:
                spans=[fit.tour(base+height*inch*j/rows) for j in range(rows+1)]
            else:
                # Keep the original neck opening and take in the excess at
                # the lower seam without drawing an oversized tube into it.
                waist,neck=style.tank
                spans=np.interp(np.arange(rows+1),[0,rows/2,rows],
                                [band,(waist+neck)/2,neck])
        def arc(i,j):
            # Two separate domed moulds, generated in their own material frames.
            # The dart opens towards the apex. Rest dihedrals retain the shape.
            u=(i%front)/front
            if i>0 and i%front==0:u=1.
            if i>=3*front:u=(i-3*front)/front
            v=j/rows
            chord=6.
            return [chord*u,level(i,j),
                    -2.25*np.sin(np.pi*u)*np.sin(np.pi*v)]
        for j in range(-1,rows):
            for i in range(cols):
                k=(i+1)%cols
                lo,hi=grid[j+1],grid[j+2]
                cup=bra and j>=0 and (0<i<front or 3*front<=i<cols-1)
                def uv(col,row):
                    if cup:return arc(col,row)
                    if j<0:return [col*band/cols,(row+1)*.5,0]
                    if bra:
                        if i in (0,cols-1):
                            return [(col-i)*(.25+(2.25-.25)*(1-row/rows))/2,
                                    level(col,row),0]
                        return [(col-2*front)*(band/2)/(2*front),level(col,row),0]
                    gore=cols//8
                    centre=(i//gore+.5)*gore
                    return [(col-centre)*spans[row]/cols,level(col,row),0]
                if bra and j<0:self.tape.update((len(self.faces),len(self.faces)+1))
                self.quad([lo[i],hi[i],hi[k],lo[k]],
                          [uv(i,j),uv(i,j+1),uv(i+1,j+1),uv(i+1,j)],
                          shell if cup and mould else fold if mould or j==-1 else plain)
        if not (style.strap or sleep):return
        placed=np.asarray(self.dressed)
        for side in (-1,1):
            span=range(0,2) if bra else range(-1,2)
            a=[grid[-1][side*(front//2)+i] for i in span]
            b=[grid[-1][2*front-side*(front//2)-i] for i in span]
            start,end=placed[a],placed[b]
            arc,d=fit.shoulder_path(start,end)
            length=d[-1]/inch if sleep else style.strap
            steps=round(length*2)
            straps=[a]
            for j in range(1,steps):
                t=j/steps
                rail=(1-t)*start+t*end
                yz=np.array([np.interp(t*d[-1],d,axis) for axis in arc.T])
                rail[:,1:]+=yz-rail[:,1:].mean(0)
                k=np.searchsorted(d,t*d[-1])
                tangent=arc[k]-arc[k-1]
                normal=np.array([0,tangent[1],-tangent[0]])/np.linalg.norm(tangent)
                straps.append([self.node(p+normal*self.thickness) for p in rail])
            straps.append(b)
            # Front hem traverses +i on this edge. Reverse for consistent winding.
            self.strip([r[::-1] for r in straps],length,fold if mould else plain)


def cut(style,top,fit):
    recipe=catalogue[style]
    p=Cut(recipe.cloth[0 if top else 1],recipe.upper=="sleep")
    if top and recipe.skirt:p.evening(recipe,fit)
    elif top:p.upper(recipe,fit)
    else:
        p.briefs(recipe,fit)
        if recipe.pleats:p.court(recipe,fit)
    return p
