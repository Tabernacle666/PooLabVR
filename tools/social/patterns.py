"""Stock cuts in metres. No avatar input. Grain runs around the body.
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
elastic_waist = 14  # inches unstretched, common to high briefs and court skirt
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
    band: float
    side_drop: float = 0.
    width: float = 0.
    neckline: float = 0.
    strap: int = 0
    cols: int = 56
    leg: int = 0
    skirt: tuple = ()  # (height above hem in inches, circumference)
    slit: int = 0
    cloth: tuple = (rib,rib)
    pleats: int = 0
    yoke: float = 0.  # finished upper width of an optional high-rise yoke

catalogue = (
    Recipe("Brume", (24,26,4,2,elastic_waist), "soft", 6,23,strap=12),
    Recipe("Galbe", (23,26,5,3,elastic_waist), "mould", 6,20,strap=11,cols=88,cloth=(swim,rib)),
    Recipe("Riviera", (24,29,7,0,elastic_waist), "tank", 9,25,1.5,26,27,strap=10,cols=72,leg=3,cloth=(rib,denim),yoke=15),
    Recipe("Opale", (23,26,4,2,elastic_waist), "evening", 32,22,1,cols=48,
           skirt=dress_widths(32,29),cloth=(satin,rib)),
    Recipe("Minuit", (23,26,4,2,elastic_waist), "evening", 43,22,2,cols=56,slit=22,
           skirt=dress_widths(43,36),cloth=(satin,rib)),
    Recipe("Tennis", (23,27,7,0,21), "tank", 8,21,1.5,20,29,strap=10,cols=80,
           leg=2,cloth=(swim,swim),pleats=20),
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

    def strip(self, rows, length, plies):
        # Rows go from attachment A to attachment B, transverse grain.
        for j,(lo,hi) in enumerate(zip(rows,rows[1:])):
            for i in range(len(lo)-1):
                self.quad([lo[i],lo[i+1],hi[i+1],hi[i]],
                          [[0,0,0],[.5,0,0],[.5,length/(len(rows)-1),0],
                           [0,length/(len(rows)-1),0]],plies)

    def briefs(self, style):
        # A continuous folded waistband is sewn to the upper row.
        waist, seat, rise, arch, band = style.bottom
        cols = round(seat*inch/pitch/4)*4
        high = not style.leg or bool(style.yoke)
        # Sample the stretched rise at the same pitch as the rest of the kit.
        # The UV pattern, mass and gusset retain the original 4 or 5 inch rise.
        if not style.leg:self.material=stretch_knit(rise)
        rows = round((high_rise if high else rise)*inch/pitch)
        gusset = 4                 # two inches wide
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
                    if style.yoke and j>=round(rise*inch/pitch):
                        # Keep the full seat panel intact. Darts take up the
                        # difference in circumference only above the hips.
                        h=row*high_rise/rows
                        span=np.interp(h,[rise,high_rise],[waist,style.yoke])
                        dart=cols//8
                        centre=(i//dart+.5)*dart
                        return [(col-centre)*span/cols,h,0]
                    v=row/(round(rise*inch/pitch) if style.yoke else rows)
                    # Join front and back at the two side seams.
                    mid=round((i+.5)/(cols/2))*cols/2
                    return [(col-mid)*(seat+(waist-seat)*v)/cols,
                            leg(col)*(1-v)+v*rise,0]
                if high and j==rows:self.tape.update((len(self.faces),len(self.faces)+1))
                self.quad([rings[j][i],rings[j+1][i],rings[j+1][k],rings[j][k]],
                          [uv(i,j),uv(i,j+1),uv(i+1,j+1),uv(i+1,j)],
                          fold if j==rows else plain)
        # The crotch joins front to back, leaving two separate leg openings.
        span=range(-gusset//2,gusset//2+1)
        bridge=[[rings[0][i] for i in span]]
        length=4
        for j in range(1,2*length):
            bridge.append([self.node('gusset',i,j/(2*length),cols) for i in span])
        bridge.append([rings[0][cols//2-i] for i in span])
        self.strip(bridge,length,fold)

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
                for j in range(1,2*style.leg+1):
                    ring=[self.node('leg',idx,side,j/(2*style.leg),style.leg) for idx in cuff]
                    for i in range(n):
                        k=(i+1)%n
                        def point(col,row):
                            return [col*(seat/2+length+row*.5/style.leg)/n,-row*.5,0]
                        self.quad([ring[i],prev[i],prev[k],ring[k]],
                                  [point(i,j),point(i,j-1),point(i+1,j-1),point(i+1,j)],
                                  fold if j==2*style.leg else plain)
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

    def court(self, style):
        # A pleated outer skirt over independent stretch shorts. The folded
        # casing carries a shorter, tension-only elastic tape along its grain.
        n=4*style.pleats
        length,band,relaxed=14,1.5,elastic_waist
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

    def upper(self, style):
        # Petite block. Galbe has a 20" relaxed lower band, cup span
        # 7 1/2" incl. wire, 1/4" bridge at top and 2 1/4" at base.
        # Band and sling lengths are independent of the two cup moulds.
        bra = style.upper in ("mould","soft")
        mould = style.upper=="mould"
        cols=style.cols
        front=cols//4
        height=style.height
        rows=round(height*inch/pitch*cols/56)
        def level(i,j):
            side=abs((i+front)%(2*front)-front)/front
            if bra:
                # Narrow wing at centre back, rise to the cup on either side.
                if front<=i<=3*front:
                    return j/rows*(2+side)
                # V between the moulds
                return j/rows*np.interp(side,[0.,1/front,.5,1],[2.375,5.,6.,3.])
            return j/rows*(height-style.side_drop*side**2)
        grid=[]
        for j in range(-1,rows+1):
            ring=[]
            for i in range(cols):
                ring.append(self.node('bust',i/cols,level(i,j) if j>=0 else -.5,
                                      height,style.upper))
            grid.append(ring)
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
                    if j<0:return [col*style.band/cols,(row+1)*.5,0]
                    if bra:
                        if i in (0,cols-1):
                            return [(col-i)*(.25+(2.25-.25)*(1-row/rows))/2,
                                    level(col,row),0]
                        return [(col-2*front)*(style.band/2)/(2*front),level(col,row),0]
                    width=style.neckline+(style.width-style.neckline)*(1-row/rows)
                    return [col*width/cols,level(col,row),0]
                self.quad([lo[i],hi[i],hi[k],lo[k]],
                          [uv(i,j),uv(i,j+1),uv(i+1,j+1),uv(i+1,j)],
                          shell if cup and mould else fold if mould or j==-1 else plain)
        if not style.strap:return
        for side in (-1,1):
            span=range(0,2) if bra else range(-1,2)
            a=[grid[-1][side*(front//2)+i] for i in span]
            b=[grid[-1][2*front-side*(front//2)-i] for i in span]
            length=style.strap
            straps=[a]+[[self.node('strap',a[q],b[q],j/(length*2))
                        for q in range(len(a))] for j in range(1,length*2)]+[b]
            # Front hem traverses +i on this edge. Reverse for consistent winding.
            self.strip([r[::-1] for r in straps],length,fold if mould else plain)


def cut(style,top):
    recipe=catalogue[style]
    p=Cut(recipe.cloth[0 if top else 1])
    if top and recipe.skirt:p.evening(recipe)
    elif top:p.upper(recipe)
    else:
        p.briefs(recipe)
        if recipe.pleats:p.court(recipe)
    return p
