"""Independent cabinet sections and monitor hardware."""
from math import pi
import bpy
import Atelier
from Atelier import (box, cable, cut, d_sub, empty, finish, legend, loft,
                     mesh, power_plug, rounded, screw, tube)

# Cabinet profiles: (Y, width, lower Z, upper Z, corner radius), in millimetres.
# The shell subdivisions locate the mold breaks and tapered CRT-neck enclosure.
CRT = {
    'CRT14_Office_Classic': dict(
        dims=(355,363,406), screen=(264.16,198.12), center=216, lip=-199, crown=8.4,
        front=[(-200,345,72,359,15),(-196,353,67,362,14),(-188,355,64,363,14),
               (-161,355,62,363,13),(-148,352,63,361,12)],
        back=[(-147,351,63,361,12),(-133,354,64,362,13),(-65,349,66,359,13),
              (18,330,68,352,17),(96,299,77,336,22),(159,251,97,307,25),
              (188,221,112,285,20),(199,209,118,277,14),(203,197,123,270,10)],
        base=(247,239,12,-33,13), vent=(17,-64,6.3,147,277),
        rear=(1,196,154), band='knobs', input='HD15', tilt=(5,15,45)),
    'CRT15_Office_Standard': dict(
        dims=(368,394,413), screen=(279.4,209.55), center=233, lip=-199, crown=7.9,
        front=[(-205,349,82,385,17),(-201,361,77,391,14),(-191,368,73,394,13),
               (-154,368,72,394,12),(-141,365,73,392,11)],
        back=[(-140,364,74,392,11),(-123,365,75,393,12),(-60,361,76,390,15),
              (12,355,77,381,20),(72,330,83,364,27),(128,310,91,344,30),
              (172,275,96,316,24),(200,239,107,295,17),(206,224,113,287,12)],
        base=(256,251,7,-36,3), vent=(15,-72,6.1,153,301),
        rear=(1,199,149), band='buttons', input='CAPTIVE', tilt=(5,15,45)),
    'CRT17_Office_Executive': dict(
        dims=(417,452.5,502), screen=(316,237), center=283, lip=-247, crown=6.6,
        front=[(-248,399,84,446,15),(-243,414,79,451,11),(-234,417,77,452.5,10),
               (-192,416,76,452.5,10),(-180,413,77,450,9)],
        back=[(-179,412,77,450,9),(-163,415,78,451,12),(-74,413,80,448,16),
              (9,407,82,439,20),(81,394,87,423,22),(151,364,95,401,28),
              (213,328,109,367,24),(243,299,119,330,21),(251,283,126,317,15)],
        base=(285,260,10,-43,7), vent=(23,-97,7.4,214,344),
        rear=(1,243,161), band='door', input='HD15_BNC', tilt=(5,10,45)),
}


def section(row):
    y,w,b,t,r = row
    return (y/1000,w/1000,(t-b)/1000,r/1000,0,(b+t)/2000)


def glass(parent, sx, sz, z0, y0, crown, mat):
    xs, zs = 52, 40
    verts, faces = [], []
    for j in range(zs+1):
        v = 2*j/zs-1
        for i in range(xs+1):
            u = 2*i/xs-1
            # Rounded corners without pinching the raster or changing its central 4:3 axes.
            pull = .09 * (abs(u)*abs(v))**13
            x, z = u*(1-pull)*sx/2, v*(1-pull)*sz/2
            verts.append((x,y0-crown*(1-.54*u*u-.46*v*v),z))
    for j in range(zs):
        for i in range(xs):
            a = j*(xs+1)+i
            faces.append((a,a+1,a+xs+2,a+xs+1))
    obj = mesh('CRT_SCREEN',verts,faces,mat,parent,(0,0,z0),True,False)
    layer = obj.data.uv_layers.new(name='VGA_4x3')
    for loop in obj.data.loops:
        j,i=divmod(loop.vertex_index,xs+1)
        layer.data[loop.index].uv=(i/xs,j/zs)
    obj['role']='raster VGA indépendant'
    obj['ratio']='4:3'
    return obj


def vent_bank(housing, parent, profile, palette, spec):
    count,start,pitch,lower,upper = spec['vent']
    tools = []
    # The side fins follow the shell taper and are genuinely open. Top slots
    # run across the shoulders of the rear molding rather than covering the bezel.
    depth_y = [row[0] for row in profile]
    for index in range(count):
        y = start+index*pitch
        k = next(i for i,v in enumerate(depth_y) if v>y)
        a,b=profile[k-1],profile[k]
        t=(y-a[0])/(b[0]-a[0])
        _,w,base,top,_r=[(1-t)*u+t*v for u,v in zip(a,b)]
        slope=(b[1]-a[1])/(b[0]-a[0])/2
        for sign in (-1,1):
            x=sign*w*.000495
            # Most of each side away from the corners is a true sloped plane.
            lo=max(lower,base+37)+max(0,index-count*.64)*1.8
            hi=min(upper,top-34)-max(0,index-count*.64)*3.4
            tool=box('Découpe évent latéral',(x,y/1000,(lo+hi)/2000),
                     (.024,.0031,(hi-lo)/1000),.0013,None,parent,(0,0,-sign*slope))
            finish(tool,tool.modifiers[0])
            tools.append(tool)
        if 2 <= index < count-2:
            slot_width = .153 if spec['band'] != 'door' else .207
            top_slope=(b[3]-a[3])/(b[0]-a[0])
            tool=box('Découpe évent supérieur',(0,y/1000,top/1000),
                     (slot_width,.0032,.022),.0014,None,parent,(top_slope,0,0))
            finish(tool,tool.modifiers[0])
            tools.append(tool)
    # Preserve the molded surface normals across Boolean triangulation.
    molding = housing.copy()
    molding.data = housing.data.copy()
    Atelier.COLLECTION.objects.link(molding)
    cut(housing,tools)
    bpy.context.view_layer.update()
    normals = housing.modifiers.new('Normales du moulage avant perçage','DATA_TRANSFER')
    normals.object=molding
    normals.use_loop_data=True
    normals.data_types_loops={'CUSTOM_NORMAL'}
    normals.loop_mapping='POLYINTERP_NEAREST'
    finish(housing,normals)
    bpy.data.objects.remove(molding,do_unlink=True)
    shadow = [(y,w-24,b+12,t-13,max(5,r-3)) for y,w,b,t,r in profile[1:-1]]
    loft('Écran interne derrière les évents',[section(row) for row in shadow],
         palette['shield'],parent,'Y')


def control(parent,spec,p):
    front = spec['front'][0][0]/1000
    band = spec['band']
    z = .103 if band=='knobs' else .112 if band=='buttons' else .109
    button = p['buttons']
    bezel = p['front']
    if band == 'knobs':
        box('Rail des commandes',(0,front-.0002,z),(.304,.005,.040),.007,p['trim'],parent)
        px = .126
        for name,x,label in [('BRIGHTNESS',-.117,'BRIGHT'),('CONTRAST',-.084,'CONTRAST')]:
            dial=empty(name,parent,(x,front-.004,z))
            dial['action']='rotation locale Y'
            tube('Molette striée',dial,(0,-.0025,0),.0081,.007,button,(0,-1,0),segments=40)
            for i in range(20):
                tooth=empty('Moletage',dial,rotation=(0,i*pi/10,0))
                box('Denture',(0,-.0028,.00785),(.00105,.0059,.0013),.00026,bezel,tooth)
            box('Aiguille du curseur',(0,-.0062,.0043),(.00085,.00035,.0037),0,p['ink'],dial)
            legend('Repère '+name,label,.0048,p['ink'],parent,(x,front-.00285,z-.014),(pi/2,0,0))
        for i,(x,label) in enumerate(zip((-.044,-.015,.014,.043),('H SIZE','H POS','V SIZE','V POS'))):
            box('Bouton ajustement '+label,(x,front-.0038,z+.002),(.017,.0065,.007),.0017,button,parent)
            legend('Sérigraphie '+label,label,.0047,p['ink'],parent,(x,front-.0028,z-.012),(pi/2,0,0))
    else:
        px=.143 if band=='buttons' else .161
        width=.298 if band=='buttons' else .322
        box('Logement des commandes',(-.018,front-.0008,z), (width,.004,.036 if band=='buttons' else .042),
            .004,p['shadow'],parent)
        if band=='door':
            door=empty('CONTROL_DOOR',parent,(-.018,front-.0027,z-.016))
            door['action']='charnière locale X'
            box('Trappe des réglages',(0,-.0015,.0045),(width-.009,.004,.019),.003,p['front'],door)
            box('Encoche de trappe',(0,-.0036,.010),(.032,.0012,.0043),.001,p['trim'],door)
        for name,x,label in [('BRIGHTNESS',-.141,'BRIGHT'),('CONTRAST',-.108,'CONTRAST')]:
            pivot=empty(name,parent,(x,front-.0043,z+.008))
            pivot['action']='bascule locale X'
            box('Bascule',(0,-.0003,0),(.025,.0055,.012),.002,button,pivot)
            legend('Marquage '+name,'−   +',.006,p['ink'],pivot,(0,-.00312,0),(pi/2,0,0))
            legend('Repère '+name,label,.0045,p['light_ink'],parent,(x,front-.003,z-.002),(pi/2,0,0))
        for i,(x,label) in enumerate(zip((-.063,-.039,-.014,.011,.037,.063,.093),
                                        ('MEM','−','+','−','+','DEG','RGB'))):
            box('Touche CRT '+str(i),(x,front-.004,z+.008),(.014,.006,.010),.0016,button,parent)
            legend('Marquage CRT '+str(i),label,.006,p['ink'],parent,(x,front-.0071,z+.008),(pi/2,0,0))
    pivot=empty('POWER',parent,(px,front-.004,z+.001))
    pivot['action']='poussoir, course 1.5 mm dans +Y'
    box('Interrupteur secteur',(0,0,0),(.027,.011,.017),.003,p['buttons'],pivot)
    legend('Interrupteur marquage','I   O',.006,p['ink'],pivot,(0,-.0056,0),(pi/2,0,0))
    box('POWER_LED',(px-.018,front-.004,z+.009),(.0042,.0056,.0026),.0006,p['led'],parent)
    legend('Sérigraphie puissance','POWER',.0047,p['ink'],parent,(px,front-.0017,z-.012),(pi/2,0,0))


def rear_hardware(root, shell, spec, p):
    z=spec['rear'][2]/1000
    row=spec['back'][-1]
    yback=row[0]/1000
    # External rear panel rigidly attached to the housing; lead routes are in
    # the same local frame so the Blender cable workbench can pose them together.
    box('Plat arrière de connectique',(0,yback+.0002,z),(.165 if spec['band']=='door' else .149,.0036,.044),
        .005,p['trim'],shell)
    for x in (-.068,.068):
        for dz in (-.017,.017):
            screw('Vis de la platine',shell,(x,yback+.002,z+dz),(0,1,0),.0022,p['steel'],p['electrical'])
    for x in (-.071,.071):
        screw('Vis de service haute',shell,(x,yback+.0004,(row[3]-.022*1000)/1000),
              (0,1,0),.003,p['steel'],p['electrical'])
    stock=empty('AC_IN',shell,(.047,yback+.002,z+.003))
    power_plug('EMBASE_IEC_C14',stock,(0,0,0),0,'C14',p,True)
    ax,ay,az=.047,yback+.036,z+.003
    power_plug('FICHE_IEC_C13',shell,(ax,ay,az),pi,'C13',p)
    finish=(-.025,yback+.260,.010)
    cable('CABLE_SECTEUR',root,[(ax,ay,az),(ax,ay+.030,az),(.073,ay+.075,.077),
                                (.087,ay+.115,.015),(.057,ay+.156,.0056),
                                (.005,ay+.207,.0056),finish],.0034,p['jacket'])
    power_plug('FICHE_NEMA_5_15',root,finish,1.03,'NEMA_5_15',p)
    vx,vz=-.050,z+.004
    if spec['input']=='CAPTIVE':
        start=(vx,yback+.013,vz)
        port=empty('VGA_OUT',shell,(vx,yback+.002,vz))
        tube('Passe-fil VGA captif',port,(0,.006,0),.0072,.014,p['jacket'],(0,1,0),
             radius_end=.0044)
    else:
        start=(vx,yback+.041,vz)
        port=empty('VGA_IN',shell,(vx,yback+.002,vz))
        d_sub('EMBASE_VGA_HD15',port,(0,0,0),0,'HD15',p,True)
        d_sub('FICHE_VGA_COTE_CRT',shell,start,pi,'HD15',p)
    end=(-.275,yback+.192,.009)
    cable('CABLE_VGA',root,[start,(vx,start[1]+.034,vz),(-.080,start[1]+.079,.085),
                            (-.121,start[1]+.123,.015),(-.176,yback+.174,.0048),
                            (-.240,yback+.177,.005),end],.0033,p['jacket'])
    d_sub('FICHE_VGA_HD15',root,end,1.17,'HD15',p)
    if spec['input']=='HD15_BNC':
        for i in range(5):
            pivot=empty(('R','G','B','HS','VS')[i]+'_BNC',shell,(-.035+.017*i,yback+.003,z-.012))
            tube('Corps du BNC',pivot,(0,.005,0),.0057,.010,p['steel'],(0,1,0),bore=.0041)
            tube('Isolant BNC',pivot,(0,.004,0),.0038,.003,p['electrical'],(0,1,0))
            for x in (-.0051,.0051):
                tube('Ergot BNC',pivot,(x,.0068,0),.00115,.003,p['steel'],(1,0,0),segments=12)
    box('Étiquette technique',(0,yback+.0008,z+.045),(.081,.0017,.028),.002,p['paper'],shell)
    legend('Gravure étiquette','DATA DISPLAY   /   100–120 V',.005,p['ink'],shell,
           (0,yback+.0017,z+.050),(pi/2,0,pi))
    legend('Gravure série','TYPE  •  AC 50/60 Hz',.0048,p['ink'],shell,
           (0,yback+.0017,z+.040),(pi/2,0,pi))


def monitor(model, root, p):
    s=CRT[model]
    w,h,_,off,r=[value/1000 for value in s['base']]
    base=loft('Socle orientable',[(.004,w-.016,h-.018,r,0,off),(.007,w,h,r+.007,0,off),
         (.016,w,h,r+.010,0,off),(.027,w-.015,h-.012,r+.017,0,off),
         (.038,w-.062,h-.056,r+.025,0,off)],p['base'],root)
    for x in (-w*.35,w*.35):
        for y in (-h*.34,h*.34):
            box('Patin de socle',(x,y+off,.0026),(.022,.020,.0052),.0017,p['rubber'],root)
    tube('Bague de pivot du socle',root,(0,off,.038),w*.28,.012,p['trim'])
    height=s['front'][2][2]/1000
    tube('Coupelle inclinable',root,(0,off,(height+.042)/2),w*.268,height-.038,p['base'],
         radius_end=w*.219,segments=64)
    swivel=empty('CRT_SWIVEL',root,(0,off,.05))
    swivel['plage_deg']=(-s['tilt'][2],s['tilt'][2])
    parent=empty('CRT_TILT',swivel,(0,0,.013))
    parent['plage_deg']=(-s['tilt'][0],s['tilt'][1])
    # Model coordinates below keep the published dimensions and deck origin.
    body=empty('CRT_CHASSIS',parent,(0,-off,-.063))
    sx,sz=(x/1000 for x in s['screen'])
    z,lip=s['center']/1000,s['lip']/1000
    bezel=[section(row) for row in reversed(s['front'])]
    bezel += [(lip-.001,sx+.017,sz+.016,.016,0,z),(lip+.003,sx+.009,sz+.009,.013,0,z),
              (lip+.008,sx+.0015,sz+.0015,.011,0,z),(lip+.024,sx+.0015,sz+.0015,.011,0,z),
              (lip+.035,sx+.024,sz+.024,.014,0,z),(bezel[0][0],sx+.035,sz+.034,.014,0,z)]
    loft('Coque avant et retour de dalle',bezel,p['front'],body,'Y',False,True)
    loft('Joint de moulage',[
        section(s['front'][-1]),section(s['back'][0])],p['shadow'],body,'Y',False)
    opening=[]
    for y,w,hh,rad,_,zc in bezel[5:10]:
        opening.append((y+.0007,w-.0015,hh-.0015,max(.004,rad-.001),0,zc))
    loft('Jupe sombre du tube',opening,p['shadow'],body,'Y',False)
    # Use a double wall with actual recesses in the side and crown vents.
    profile=s['back']
    outer=[section(row) for row in profile]
    inner=[section((y if i==0 else y-3,w-6,b+3,t-3,max(4,r-2)))
           for i,(y,w,b,t,r) in enumerate(profile)]
    housing=loft('Coque arrière à double paroi',outer+inner[::-1],p['back'],body,'Y',False,True)
    # Close the rear sheet without creating overlapping caps in the openings.
    # Two end faces of the shell close the neck enclosure; front remains open.
    data=housing.data
    bm=bmesh_for_caps(data,len(outer),len(rounded(.1,.1,.01)))
    bm.to_mesh(data)
    bm.free()
    vent_bank(housing,body,profile,p,s)
    glass(body,sx+.0008,sz+.0006,z,lip+.009,s['crown']/1000,p['screen'])
    control(body,s,p)
    rear_hardware(root,body,s,p)
    return {
        'reference':{'CRT14_Office_Classic':'NEC MultiSync 3D JC-1404HMA',
                     'CRT15_Office_Standard':'NEC MultiSync 4FG JC-1531VMA',
                     'CRT17_Office_Executive':'NEC MultiSync 5FG JC-1741UMA'}[model],
        'cotes_cible_mm_LHP':s['dims'],'image_nominale_mm_LH':s['screen'],
        'mouvements':['CRT_SWIVEL','CRT_TILT','POWER','BRIGHTNESS','CONTRAST'],
        'surfaces':['CRT_SCREEN'],
        'repères':['CRT_SWIVEL','CRT_TILT','POWER','POWER_LED','BRIGHTNESS','CONTRAST','AC_IN',
                   'VGA_OUT' if s['input']=='CAPTIVE' else 'VGA_IN','FICHE_VGA_HD15','FICHE_NEMA_5_15'],
    }


def bmesh_for_caps(data,rings,count):
    import bmesh
    bm=bmesh.new()
    bm.from_mesh(data)
    bm.verts.ensure_lookup_table()
    bm.faces.ensure_lookup_table()
    # Replace the ring at the tip with two oppositely oriented caps.
    last_outer=(rings-1)*count
    for face in list(bm.faces):
        indices=[v.index for v in face.verts]
        if min(indices)>=last_outer and max(indices)<last_outer+2*count:
            bm.faces.remove(face)
    for start in (last_outer,last_outer+count):
        bm.faces.new(tuple(bm.verts[start+i] for i in range(count)))
    bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    return bm
