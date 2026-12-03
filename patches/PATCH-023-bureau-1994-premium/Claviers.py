"""US enhanced layouts, independent keycaps and AT/PS/2 Set 2 data."""
from math import cos, pi, sin
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from Atelier import box,cable,din,empty,legend,loft,screw,tube

PITCH=.01905
# Transmitted Set 2 make codes, before any keyboard-controller translation.
BASE={
    **dict(zip('ABCDEFGHIJKLMNOPQRSTUVWXYZ',
       '1C 32 21 23 24 2B 34 33 43 3B 42 4B 3A 31 44 4D 15 2D 1B 2C 3C 2A 1D 22 35 1A'.split())),
    **dict(zip('1234567890','16 1E 26 25 2E 36 3D 3E 46 45'.split())),
    **{'F'+str(i+1):code for i,code in enumerate('05 06 04 0C 03 0B 83 0A 01 09 78 07'.split())},
    'ESC':'76','GRAVE':'0E','MINUS':'4E','EQUAL':'55','BACKSPACE':'66',
    'TAB':'0D','LBRACKET':'54','RBRACKET':'5B','BACKSLASH':'5D',
    'CAPS_LOCK':'58','SEMICOLON':'4C','APOSTROPHE':'52','ENTER':'5A',
    'LSHIFT':'12','COMMA':'41','PERIOD':'49','SLASH':'4A','RSHIFT':'59',
    'LCTRL':'14','LALT':'11','SPACE':'29','RALT':'E0 11','RCTRL':'E0 14',
    'PRINT_SCREEN':'E0 12 E0 7C','SCROLL_LOCK':'7E','PAUSE':'E1 14 77 E1 F0 14 F0 77',
    'INSERT':'E0 70','HOME':'E0 6C','PAGE_UP':'E0 7D','DELETE':'E0 71',
    'END':'E0 69','PAGE_DOWN':'E0 7A','UP':'E0 75','LEFT':'E0 6B','DOWN':'E0 72','RIGHT':'E0 74',
    'NUM_LOCK':'77','KP_DIVIDE':'E0 4A','KP_MULTIPLY':'7C','KP_MINUS':'7B',
    'KP_7':'6C','KP_8':'75','KP_9':'7D','KP_PLUS':'79','KP_4':'6B','KP_5':'73','KP_6':'74',
    'KP_1':'69','KP_2':'72','KP_3':'7A','KP_ENTER':'E0 5A','KP_0':'70','KP_DECIMAL':'71'
}
ALPHA = [
    [('GRAVE','~|`',1),*[(k,s+'|'+k,1) for k,s in zip('1234567890','!@#$%^&*()')],
      ('MINUS','_|-',1),('EQUAL','+|=',1),('BACKSPACE','Backspace',2)],
    [('TAB','Tab',1.5),*[(k,k,1) for k in 'QWERTYUIOP'],('LBRACKET','{|[',1),
      ('RBRACKET','}|]',1),('BACKSLASH','¦|\\',1.5)],
    [('CAPS_LOCK','Caps|Lock',1.75),*[(k,k,1) for k in 'ASDFGHJKL'],
      ('SEMICOLON',':|;',1),('APOSTROPHE','"|\'',1),('ENTER','Enter',2.25)],
    [('LSHIFT','Shift',2.25),*[(k,k,1) for k in 'ZXCVBNM'],('COMMA','<|,',1),
      ('PERIOD','>|.',1),('SLASH','?|/',1),('RSHIFT','Shift',2.75)],
]
NAV = [('INSERT','Insert'),('HOME','Home'),('PAGE_UP','Page|Up'),('DELETE','Delete'),
       ('END','End'),('PAGE_DOWN','Page|Down')]
SYSTEM = [('PRINT_SCREEN','Print|SysRq'),('SCROLL_LOCK','Scroll|Lock'),('PAUSE','Pause|Break')]
PAD = [
    ('NUM_LOCK','Num|Lock',0,0,1,1),('KP_DIVIDE','/',1,0,1,1),('KP_MULTIPLY','*',2,0,1,1),
    ('KP_MINUS','−',3,0,1,1),('KP_7','7|Home',0,1,1,1),('KP_8','8|↑',1,1,1,1),
    ('KP_9','9|PgUp',2,1,1,1),('KP_PLUS','+',3,1,1,2),('KP_4','4|←',0,2,1,1),
    ('KP_5','5',1,2,1,1),('KP_6','6|→',2,2,1,1),('KP_1','1|End',0,3,1,1),
    ('KP_2','2|↓',1,3,1,1),('KP_3','3|PgDn',2,3,1,1),('KP_ENTER','Enter',3,3,1,2),
    ('KP_0','0|Ins',0,4,2,1),('KP_DECIMAL','.|Del',2,4,1,1),
]
KEYBOARDS={
    'Keyboard_101_Mech_DIN':(.492,.210,.056,'IBM Enhanced Keyboard 1390131',5),
    'Keyboard_101_Mech_PS2':(.489,.207,.055,'IBM Enhanced Keyboard 1391401',6),
    'Keyboard_Compact_PS2':(.405,.180,.045,'Cherry G80-1800 (101 touches)',6),
}


def layout(compact):
    # Positions use the left edge and the back (function-row) edge of the keys.
    result=[]
    for row,keys in enumerate(ALPHA):
        x=0
        for name,label,w in keys:
            if compact and name=='RSHIFT':
                w=1.75
            result.append((name,label,x,row+1.37,w,1,row+1))
            x+=w
    widths = [1.5,1.5,7,1.5,1.5] if compact else [1.25,1.25,7,1.25,1.25]
    names = [('LCTRL','Ctrl'),('LALT','Alt'),('SPACE',''),('RALT','Alt'),('RCTRL','Ctrl')]
    x=0
    for i,((name,label),w) in enumerate(zip(names,widths)):
        if not compact and i in (1,4):
            x+=.5
        result.append((name,label,x,5.37,w,1,5))
        x+=w
    result.append(('ESC','Esc',0,0,1,1,0))
    for i in range(12):
        x=1.75+i+(i//4)*.4 if not compact else 1.20+i+(i//4)*.20
        result.append(('F'+str(i+1),'F'+str(i+1),x,0,1,1,0))
    if compact:
        # The 1800 places the edit block in the st    if compact:
        # 1800: edit keys above the numpad, system column to their right.
        for i,(name,label) in enumerate(SYSTEM):
            result.append((name,label,18.71,i*1.02,1,1,min(i,2)))
        for i,(name,label) in enumerate(NAV):
            result.append((name,label,15.71+i%3,(i//3)*1.02,1,1,i//3))
        for name,label,x,y in [('UP','↑',14.71,4.77),('LEFT','←',13.71,6.06),
                               ('DOWN','↓',14.71,6.06),('RIGHT','→',15.71,6.06)]:
            result.append((name,label,x,y,1,1,5))
        for name,label,x,y,w,h in PAD:
            if name=='KP_MINUS':
                y=1
            elif name=='KP_PLUS':
                y,h=2,1
            elif name=='KP_0':
                x,w=1,1
            if y==4:
                depth_pos=6.06
            else:
                depth_pos=2.04+y
            result.append((name,label,15.71+x,depth_pos,w,h,3+min(y,2)))
    else:
        for i,(name,label) in enumerate(SYSTEM):
            result.append((name,label,15.47+i,0,1,1,0))
        for i,(name,label) in enumerate(NAV):
            result.append((name,label,15.47+i%3,1.37+i//3,1,1,i//3+1))
        for name,label,x,y in [('UP','↑',16.47,4.37),('LEFT','←',15.47,5.37),
                               ('DOWN','↓',16.47,5.37),('RIGHT','→',17.47,5.37)]:
            result.append((name,label,x,y,1,1,5))
        for name,label,x,y,w,h in PAD:
            result.append((name,label,18.95+x,1.37+y,w,h,y+1))
    return result


def codes(key):
    make=BASE[key]
    values=make.split()
    if key=='PRINT_SCREEN':
        release='E0 F0 7C E0 F0 12'
    elif key=='PAUSE':
        release=None
    else:
        release=' '.join(values[:-1]+['F0',values[-1]])
    return make,release


def keycap(parent,key,label,width,depth,z,rotation,x,y,compact,p,aged):
    pivot=empty('KEY_'+key,parent,(x,y,z),(rotation,0,0))
    height=.009 if compact else .0111
    stroke=.004 if compact else .0038
    pivot['course_m']=stroke
    make,release=codes(key)
    pivot['make_set2']=make
    if release:
        pivot['break_set2']=release
    taper=.0039 if compact else .0045
    wtop,dtop=width-taper,depth-taper
    is_alpha=(len(key)==1 and key.isalnum()) or key in ('GRAVE','MINUS','EQUAL','LBRACKET',
                   'RBRACKET','BACKSLASH','SEMICOLON','APOSTROPHE','COMMA','PERIOD','SLASH','SPACE')
    material=p['caps'] if is_alpha else p['mod']
    if aged and key in ('SPACE','E','A','N'):
        material=p['polish']
    elif aged and key in ('F3','KP_6','ESC'):
        material=p['spare']
    # Cylindrical top scoop represented by nested section rings.
    cap=loft('Capuchon '+key,[
        (.0000,width-.0009,depth-.001,.0018,0,0),(.0013,width,depth,.0016,0,0),
        (height-.0016,wtop+.0018,dtop+.0019,.0015,0,0),
        (height,wtop,dtop,.0016,0,0),
        (height-.00045,wtop*.75,dtop*.70,.0014,0,0),
        (height-.00074,wtop*.45,dtop*.30,.0011,0,0)],material,pivot,steps=5)
    rows=label.split('|') if label else []
    top=BVHTree.FromPolygons([v.co for v in cap.data.vertices],
                            [list(face.vertices) for face in cap.data.polygons])
    for i,line in enumerate(rows):
        labels=p['faded'] if aged and key in ('E','S','A','ENTER') else p['ink']
        size=.0065 if len(line)==1 else min(.0049,(wtop-.0022)/max(2.1,len(line)*.56))
        if len(rows)>1:
            size*=.89
        xloc=-wtop*.23 if len(line)==1 and len(rows)>1 else 0
        yloc=(.0023 if i==0 else -.0025) if len(rows)>1 else .0001
        text=legend('Légende '+key,line,size,labels,pivot,(xloc,yloc,0))
        text.data=text.data.copy()
        for vertex in text.data.vertices:
            position=Vector((xloc+vertex.co.x*size,yloc+vertex.co.y*size,height+.002))
            surface, _, _, _=top.ray_cast(position,Vector((0,0,-1)))
            vertex.co.z=((surface.z if surface is not None else height)+.000045)/size
    if key in ('F','J','KP_5'):
        box('Ergot tactile',(0,-dtop*.30,height-.00020),(.004,.001,.00055),
            .00023,material,pivot)
    return {
        'node':'KEY_'+key,'legend':label.replace('|',' / '),
        'make_set2':make,'break_set2':release,'presse_locale_m':[0,0,-stroke],
        'point_pose_m':[round(v,6) for v in (x,y,z)],
        'hitbox_locale_m':{'centre':[0,0,round(height*.49,6)],'dimensions':[round(width,6),round(depth,6),height]},
    }


def keyboard(model,root,p,aged):
    width,depth,height,ref,connector=KEYBOARDS[model]
    compact=connector==6 and 'Compact' in model
    din_at=connector==5
    bezel=p['front']
    lower=p['back']
    rim=.0037 if compact else .007
    seam=.0076 if compact else .011
    loft('Coque inférieure',[(.002,width-.014,depth-.013,rim,0,0),
         (.005,width-.003,depth-.005,rim,0,0),(seam,width,depth,rim*1.25,0,0)],
         lower,root)
    loft('Joint du boîtier',[(seam,width-.001,depth-.001,rim,0,0),
         (seam+.00065,width-.001,depth-.001,rim,0,0)],p['shadow'],root)
    # Guided planar deck. The center array is recessed into the upper shell.
    top=loft('Boîtier supérieur et tablette arrière',[(seam+.00065,width,depth,rim*1.23,0,0),
        (seam+.007,width,depth,rim*1.28,0,0),
        (seam+.010,width-.006,depth-.006,rim*1.27,0,0),
        (seam+.010,width-.024,depth-.034,rim*.85,0,0),
        (seam+.003,width-.027,depth-.037,rim*.83,0,0),
        (seam+.00065,width-.027,depth-.037,rim*.83,0,0)],bezel,root,caps=False,cyclic=True)
    slope = .103 if compact else .133
    for v in top.data.vertices:
        if v.co.z>seam+.001:
            v.co.z += (v.co.y+depth/2)*slope
    keyboard_layout=layout(compact)
    right=max(x+w for _,_,x,_,w,_,_ in keyboard_layout)
    x0=-right*PITCH/2
    y0=.065 if compact else .074
    box('Plaque de montage en retrait',(0,0,seam+.003+depth/2*slope),
        (width-.025,depth-.035,.003),.0011,p['trim'],root,(slope,0,0))
    caps=[]
    for name,label,x,y,wx,dy,row in keyboard_layout:
        px,py=x0+(x+wx/2)*PITCH,y0-(y+dy/2)*PITCH
        pitch=(.036,.080,.032,-.021,-.084,-.088)[row] if not compact else (.05,.10,.063,.015,-.04,-.04)[row]
        # Crowns follow the row sculpt rather than simply the slope of the deck.
        pz=seam+.010+(py+depth/2)*slope+.001
        pz += (.001 if row in (0,1,5) else 0)
        if compact:
            pz -= .0038
        caps.append(keycap(root,name,label,wx*PITCH-.0014,dy*PITCH-.00145,pz,pitch,px,py,
                           compact,p,aged))
    shelf_x=.173 if din_at else .169 if not compact else .185
    shelf_y=.091 if din_at else .089 if not compact else .078
    shelf_z=seam+.010+(shelf_y+depth/2)*slope
    if compact:
        shelf_x=.015
        shelf_y=.078
        shelf_z=seam+.010+(shelf_y+depth/2)*slope
    width_led=.078 if not compact else .062
    box('Fenêtre des voyants',(shelf_x,shelf_y,shelf_z+.001), (width_led,.014,.0038),
        .002,p['trim'],root,(slope,0,0))
    for i,label in enumerate(('NUM','CAPS','SCROLL')):
        x=shelf_x+(i-1)*(width_led*.295)
        box('LED_'+label,(x,shelf_y+.0024,shelf_z+.003),(.0035,.0023,.0014),
            .00039,p['led'] if i==0 else p['off_led'],root,(slope,0,0))
        legend('Sérigraphie '+label,label,.0038,p['ink'],root,(x,shelf_y-.003,shelf_z+.0029),(slope,0,0))
    for side in (-1,1):
        x=side*width*.407
        for y in (-depth*.352,depth*.352):
            box('Patin du boîtier',(x,y,.0019),(.029,.012,.0038),.002,p['rubber'],root)
            screw('Vis de coque',root,(x-side*.013,y+(.012 if y<0 else -.012),.0021),
                  (0,0,-1),.0029,p['steel'],p['electrical'])
        foot=empty('FOOT_LEFT' if side<0 else 'FOOT_RIGHT',root,(x,depth*.385,.0045))
        box('Béquille repliée',(0,-.012,.001),(.027,.028,.0045),.0012,p['trim'],foot)
    out_x=-width*.34 if din_at else -width*.37 if compact else -width*.25
    out_y=depth/2+.010
    out_z=.035 if din_at else .028 if not compact else .024
    strain=empty('KEYBOARD_CABLE_OUT',root,(out_x,depth/2-.001,out_z))
    box('Collerette SDL' if not compact else 'Sortie captive',(0,.002,0),
        (.019,.008,.012),.0014,p['shadow'],strain)
    tube('Passe-fil clavier',strain,(0,.007,0),.0041,.011,p['jacket'],(0,1,0),radius_end=.0032)
    points=[(out_x,out_y,out_z),(out_x,out_y+.021,out_z)]
    if not compact:
        # Part of the helical SDL cord is relaxed across the desktop.
        for i in range(1,53):
            theta=2*pi*i/7.42
            points.append((out_x+.0067*sin(theta),out_y+.026+i*.00155,.0129+.0065*cos(theta)))
    points += [(out_x+.007,out_y+.132,.0085),(out_x+.064,out_y+.174,.0047),
               (out_x+.122,out_y+.176,.0047),(out_x+.177,out_y+.163,.0088 if din_at else .0068)]
    cable('CABLE_CLAVIER',root,points,.00235,p['jacket'])
    din('FICHE_DIN_5' if din_at else 'FICHE_MINI_DIN_6',root,points[-1],-1.80,connector,p)
    return {
        'reference':ref,'cotes_cible_mm_LHP':[width*1000,height*1000,depth*1000],
        'pas_m':PITCH,'scancode':'AT / PS/2 Set 2 natif, séquences ordinaires sans modificateur',
        'touches':caps,'repères':['KEYBOARD_CABLE_OUT','FICHE_DIN_5' if din_at else 'FICHE_MINI_DIN_6',
                                 'FOOT_LEFT','FOOT_RIGHT','LED_NUM','LED_CAPS','LED_SCROLL'],
        'mouvements':[entry['node'] for entry in caps],
    }
