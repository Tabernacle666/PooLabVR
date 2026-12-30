"""Paper cuts in inches, converted to metres. Measurements are baked offline. Grain runs around the body.
An edge shared by two panels is a sewn seam, with independent rest metrics.
The placement hints (row fraction, circumferential fraction) are NOT rest data.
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
    def __init__(self,material):
        self.material=material
        self.tape=set()
        self.creases=set()
        self.place, self.faces, self.rest, self.layers = [], [], [], []

    def node(self, *hint):
        self.place.append(hint)
        return len(self.place)-1

    def quad(self, ids, points, plies):
        # Coordinates in a panel's individual paper pattern or mould.
        for tri in ([0, 1, 2], [0, 2, 3]):
            self.faces.append([ids[i] for i in tri])
            self.rest.append(np.array(points)[tri]*inch)
            self.layers.append(plies)

    def strip(self, rows, length, plies, width=.5):
        # Rows go from attachment A to attachment B, transverse grain.
        for j,(lo,hi) in enumerate(zip(rows,rows[1:])):
            for i in range(len(lo)-1):
                self.quad([lo[i],lo[i+1],hi[i+1],hi[i]],
                          [[0,0,0],[width,0,0],[width,length/(len(rows)-1),0],
                           [0,length/(len(rows)-1),0]],plies)

    def briefs(self, style, fit):
        # A continuous folded waistband is sewn to the upper row.
        high = not style.leg
        sleep = style.upper=="sleep"
        if sleep:
            rise=(fit.natural-fit.crotch-pitch/2)/inch
            arch=0
            seat=fit.tour(fit.crotch)+2
            waist=fit.tour(fit.natural)
        else:
            waist,seat,rise,arch=style.bottom
        mid=fit.natural if high else fit.crotch+rise*inch+pitch/2
        band=fit.relaxed(mid)
        cols=round(seat/style.grid/4)*4
        # Sample the stretched rise at the same pitch as the rest of the kit.
        # The UV pattern, mass and gusset retain the original 4 or 5 inch rise.
        if high:self.material=stretch_knit(rise)
        rows = round((high_rise if high else rise)/style.grid)
        gusset = round(2/style.grid)
        spans=np.linspace(seat,waist,rows+1)
        if sleep:
            # Follow the seat and hip, releasing two inches at the leg openings.
            for j,f in enumerate(np.linspace(0,1,rows+1)):
                spans[j]=fit.tour(fit.crotch+f*rise*inch)+2*(1-f)
        def leg(i):
            t = min(i%cols,cols-i%cols)/cols
            return arch*np.sin(2*np.pi*t)**2
        rings=[]
        for j in range(rows+1):
            rings.append([self.node('hip',i/cols,j/rows,leg(i),rise,high,False)
                          for i in range(cols)])
        rings.append([self.node('hip',i/cols,1.,0.,rise,high,True) for i in range(cols)])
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
                if (high or sleep) and j==rows:self.tape.update((len(self.faces),len(self.faces)+1))
                self.quad([rings[j][i],rings[j+1][i],rings[j+1][k],rings[j][k]],
                          [uv(i,j),uv(i,j+1),uv(i+1,j+1),uv(i+1,j)],
                          fold if j==rows else plain)
        # The crotch joins front to back, leaving two separate leg openings.
        span=range(-gusset//2,gusset//2+1)
        bridge=[[rings[0][i] for i in span]]
        length=4
        steps=round(length/style.grid)
        for j in range(1,steps):
            bridge.append([self.node('gusset',i,j/steps,cols) for i in span])
        bridge.append([rings[0][cols//2-i] for i in span])
        self.strip(bridge,length,fold,2/gusset)

        if style.leg:
            # Extrude each complete opening, including its side of the gusset.
            # Neither the inseam nor the hem attaches to an anatomical point.
            half=cols//2
            for side in (1,-1):
                a=0 if side==1 else half
                cuff=[rings[0][i] for i in range(a+gusset//2,a+half-gusset//2+1)]
                extra=bridge[-2:0:-1] if side==1 else bridge[1:-1]
                cuff += [r[-1 if side==1 else 0] for r in extra]
                n=len(cuff)
                prev=cuff
                steps=round(style.leg/style.grid)
                for j in range(1,steps+1):
                    ring=[self.node('leg',idx,side,j/steps,style.leg) for idx in cuff]
                    for i in range(n):
                        k=(i+1)%n
                        def point(col,row):
                            return [col*(seat/2+length+row/steps)/n,-row*style.leg/steps,0]
                        self.quad([ring[i],prev[i],prev[k],ring[k]],
                                  [point(i,j),point(i,j-1),point(i+1,j-1),point(i+1,j)],
                                  fold if j==steps else plain)
                    prev=ring

    def evening(self,style):
        # The panel closes along one side seam. Below the slit tip, each
        # lip owns its vertices and its own free boundary.
        n=style.cols
        height,width=zip(*style.skirt)
        prev=[]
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
                ring.append(self.node("gown",t,level,style.height,np.interp(y,height,width),
                                      (1 if i==0 else -1) if y<style.slit and i in (0,n) else 0))
            if prev:
                def point(i,row):
                    _,t,level,_,span,_=self.place[row[i]]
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
                ring.append(self.node("court",i/n,y-length,span,z,band))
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
        # Independent elastic at the actual centre height of each lower fold.
        # Band and sling lengths are independent of the two cup moulds.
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
        band=fit.relaxed(base-pitch/2)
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
                ring.append(self.node('bust',i/cols,level(i,j) if j>=0 else -.5,
                                      height,style.upper))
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
                self.quad([lo[i],hi[i],hi[k],lo[k]],
                          [uv(i,j),uv(i,j+1),uv(i+1,j+1),uv(i+1,j)],
                          shell if cup and mould else fold if mould or j==-1 else plain)
        if not (style.strap or sleep):return
        if sleep:placed=fit.start(self)
        for side in (-1,1):
            span=range(0,2) if bra else range(-1,2)
            a=[grid[-1][side*(front//2)+i] for i in span]
            b=[grid[-1][2*front-side*(front//2)-i] for i in span]
            length=style.strap
            if sleep:
                # Measure the shoulder path between the actual peaks.
                path=fit.shoulder_path(placed[a[1]],placed[b[1]])
                length=np.linalg.norm(np.diff(path,axis=0),axis=1).sum()/inch
            steps=round(length*2)
            straps=[a]+[[self.node('strap',a[q],b[q],j/steps)
                        for q in range(len(a))] for j in range(1,steps)]+[b]
            # Front hem traverses +i on this edge. Reverse for consistent winding.
            self.strip([r[::-1] for r in straps],length,fold if mould else plain)


def cut(style,top,fit):
    recipe=catalogue[style]
    p=Cut(recipe.cloth[0 if top else 1])
    if top and recipe.skirt:p.evening(recipe)
    elif top:p.upper(recipe,fit)
    else:
        p.briefs(recipe,fit)
        if recipe.pleats:p.court(recipe,fit)
    return p
