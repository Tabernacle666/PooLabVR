"""Stock cuts in metres. No avatar input. Grain runs around the body.
An edge shared by two panels is a sewn seam, with independent rest metrics.
The placement hints (row fraction, circumferential fraction) are NOT rest data.
"""
from dataclasses import dataclass
import numpy as np

inch = .0254
pitch = inch/2                  # drafting grid, half-inch squares
# Swatch 1, Wang et al., 2011. SI tangents at zero strain.
density = .276
C11, C12, C22, C33 = 42.871021, -.234556, 65.166023, 83.175644
B = np.array([46.237591, 30.015930, 32.243889])*1e-6
# Equivalent rectangular section (B=Et^3/12, C=Et). Not collision padding.
thickness = np.sqrt(12*B[0]/C11)
# Construction, not material multipliers. Double-fold bindings, single jersey
# panels, moulded non-stretch shells. Dimensions are original pattern choices.
plain, fold, shell = 1, 2, 3
@dataclass(frozen=True)
class Recipe:
    name: str
    bottom: tuple   # waist, seat, rise, leg arch, band
    upper: str
    height: float
    band: float
    side_drop: float = 0.
    width: float = 0.
    neckline: float = 0.
    folded_neck: bool = False
    strap: float = 0.


catalogue = (
    Recipe("Contour",  (23,26,5,3,21),   "mould", 6,20,strap=11),
    Recipe("Bandeau",  (24,26,4,2,22),   "tube",  7,20,0,26,24,True),
    Recipe("Camisole", (22,26,6,2.5,20), "tank", 12,29,1.5,31,29,strap=10),
    Recipe("Sport",    (22,24,4,2,20),   "tube",  6,19,1.5,24,22),
)
styles = tuple(recipe.name for recipe in catalogue)


class Cut:
    def __init__(self):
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
        cols = round(seat*inch/pitch)
        rows = round(rise*inch/pitch)
        gusset = 4                 # two inches wide
        def leg(i):
            t = min(i%cols,cols-i%cols)/cols
            return arch*np.sin(2*np.pi*t)**2
        rings=[]
        for j in range(rows+1):
            rings.append([self.node('hip',i/cols,j/rows,leg(i),rise)
                          for i in range(cols)])
        rings.append([self.node('hip',i/cols,1.,0.,rise+.5) for i in range(cols)])
        for j in range(rows+1):
            for i in range(cols):
                k=(i+1)%cols
                def uv(col,row):
                    if j==rows:
                        return [col*band/cols,(row-j)*.5,0]
                    v=row/rows
                    # Join front and back at the two side seams.
                    mid=round((i+.5)/(cols/2))*cols/2
                    return [(col-mid)*(seat+(waist-seat)*v)/cols,
                            leg(col)*(1-v)+v*rise,0]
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

    def upper(self, style):
        # Petite block. Contour has a 20" relaxed lower band, cup span
        # 7 1/2" incl. wire, 1/4" bridge at top and 2 1/4" at base.
        # Band and sling lengths are independent of the two cup moulds.
        bra, tube = style.upper=="mould", style.upper=="tube"
        cols=56
        front=cols//4
        height=style.height
        rows=round(height*inch/pitch)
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
                        return [(col-2*front)*10/(2*front),level(col,row),0]
                    if tube:
                        width=style.neckline if j==rows-1 else style.width
                    else:
                        width=style.neckline+(style.width-style.neckline)*(1-row/rows)
                    return [col*width/cols,level(col,row),0]
                self.quad([lo[i],hi[i],hi[k],lo[k]],
                          [uv(i,j),uv(i,j+1),uv(i+1,j+1),uv(i+1,j)],
                          shell if cup else fold if bra or (tube and (j==-1 or (style.folded_neck and j==rows-1))) else plain)
        if tube:return
        for side in (-1,1):
            span=range(0,2) if bra else range(-1,2)
            a=[grid[-1][side*(front//2)+i] for i in span]
            b=[grid[-1][2*front-side*(front//2)-i] for i in span]
            length=style.strap
            straps=[a]+[[self.node('strap',a[q],b[q],j/(length*2))
                        for q in range(len(a))] for j in range(1,length*2)]+[b]
            # Front hem traverses +i on this edge. Reverse for consistent winding.
            self.strip([r[::-1] for r in straps],length,fold if bra else plain)


def cut(style,top):
    p=Cut()
    if top:p.upper(catalogue[style])
    else:p.briefs(catalogue[style])
    return p
