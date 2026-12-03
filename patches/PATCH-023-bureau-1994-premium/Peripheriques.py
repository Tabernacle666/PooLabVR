"""Mechanical mice and replaceable textile/laminate mousepad surfaces."""
from math import pi
import bpy
import numpy as np
from Atelier import box,cable,cut,d_sub,din,empty,legend,loft,mesh,ring_faces,rounded,screw,tube

# Left/right widths and the height of the palm shell vary along the mouse.
# Dimensions are measured at the body with the buttons at rest.
MICE={
    'Mouse_2Button_MSLike_Serie': dict(
        reference='Microsoft Mouse, 3e génération / Serial–PS/2',
        size=(65,110,32), radius=20, ball=11, port_x=1, buttons=(30,24), heel=-6,
        profiles=[(-54,19,19,12,0),(-49,26,27,21,0),(-35,31,31,29,0),
                  (-17,32.5,32.5,32,0),(2,31.7,32.5,31,0),(13,31,31,27,0),
                  (29,29.5,28.5,21,0),(50,26,26,14,0),(55,20,20,10,0)]),
    'Mouse_2Button_Angular_Serie': dict(
        reference='Logitech Series 2, deux boutons série',
        size=(61,104,28), radius=6, ball=-2, port_x=-5, buttons=(26,25), heel=5,
        profiles=[(-52,25,25,13,0),(-48,30.5,30.5,23,0),(-22,30.5,30.5,28,0),
                  (5,30,30,27,0),(25,28,28,22,0),(46,27,27,16,0),(52,22,22,12,0)]),
    'Mouse_3Button_PS2': dict(
        reference='Logitech MouseMan, deuxième génération, 1994',
        size=(71,121,38),radius=20, ball=4, port_x=11, buttons=(21,15,19),heel=-4,
        profiles=[(-60,22,19,14,-5),(-55,30,25,23,-5),(-38,34,30,34,-4),
                  (-19,35,36,38,-4),(0,31,34,35,-3),(17,26,32,30,-1),
                  (35,21,30,24,3),(53,15,24,17,8),(61,11,16,12,10)]),
}


def body_mesh(name,s,root,mat,top=True):
    profiles=s['profiles']
    verts=[]
    for index,(y,left,right,high,center) in enumerate(profiles):
        if top:
            # Under the button deck the shell remains low, with a lip outside
            # the button bank. The separate keys supply the front slope.
            if y>s['heel']+13:
                high=min(high,8.5+max(0,profile_height(s,y)-18)*.12)
            points=[(-left*.86,6.7),(-left,10.3),(-left*.965,high*.75+2),
                    (-left*.82,high*.94),(-left*.44,high*.993),(0,high),
                    (right*.46,high*.995),(right*.83,high*.93),(right*.965,high*.74+2),
                    (right,10.3),(right*.86,6.7)]
        else:
            points=[(-left*.77,2.5),(-left*.87,3.7),(-left*.89,6.4),
                    (-left*.85,7.0),(right*.85,7.0),(right*.89,6.4),
                    (right*.87,3.7),(right*.77,2.5)]
        verts.extend(((x+center)/1000,y/1000,z/1000) for x,z in points)
    n=len(points)
    return mesh(name,verts,ring_faces(n,len(profiles)),mat,root,smooth=True)


def profile_height(s,y):
    a,b=s['profiles'][-2:]
    for a,b in zip(s['profiles'],s['profiles'][1:]):
        if a[0]<=y<=b[0]:
            break
    return a[3]+(b[3]-a[3])*max(0,min(1,(y-a[0])/(b[0]-a[0])))


def mouse_buttons(root,s,p,model):
    widths=s['buttons']
    teardrop=len(widths)==3
    angular=model=='Mouse_2Button_Angular_Serie'
    right=s['size'][1]/2
    y0=(s['heel']+10)/1000
    y1=(right-3)/1000
    sumwidth=sum(widths)+1.35*(len(widths)-1)
    xleft=((7 if teardrop else 0)-sumwidth/2)/1000
    names=('LEFT','MIDDLE','RIGHT') if teardrop else ('LEFT','RIGHT')
    for i,(name,w) in enumerate(zip(names,widths)):
        w=w/1000
        x=xleft+w/2
        xleft+=w+.00135
        hinge_z=(profile_height(s,y0*1000)-2.6)/1000
        pivot=empty('CLICK_'+name,root,(x,y0,hinge_z))
        pivot['axe_local']='X'
        pivot['clic_degres']=2.3
        lengths=(0,.005,.016,(y1-y0)-.007,y1-y0)
        cross=[]
        for j,l in enumerate(lengths):
            # keys follow the widening palm and converge near the cable exit
            z_top=(profile_height(s,(y0+l)*1000)-1.2)/1000-hinge_z
            shift=(.0037 if teardrop else -.0011 if angular else 0)*(l/(y1-y0))
            tapered=w*(1-(.21 if teardrop else .07)*l/(y1-y0))
            if j==0 or j==4:
                tapered-=.002
            cross.append((l,tapered,.0069,.0018 if angular else .0026,shift,z_top-.0027))
        loft('Palette '+name,cross,p['buttons'],pivot,'Y')
        marker=empty('CLICK_POINT_'+name,pivot,(.001,(y1-y0)*.70,-.005))
        marker['course_bouton_m']=.0013


def mouse(model,root,p):
    s=MICE[model]
    body_mesh('Coque supérieure asymétrique' if len(s['buttons'])==3 else 'Coque supérieure',s,root,p['front'])
    tray=body_mesh('Semelle évidée',s,root,p['back'],False)
    ball_y=s['ball']/1000
    cut(tray,[tube('Découpe bille',root,(0,ball_y,.004),.0112,.014,None,segments=48)])
    tube('Anneau de déverrouillage',root,(0,ball_y,.0023),.0142,.0033,p['trim'],bore=.0106,segments=56)
    bpy.ops.mesh.primitive_uv_sphere_add(segments=48,ring_count=24,radius=.0100)
    from Atelier import place
    ball=place(bpy.context.object,root,(0,ball_y,.01023))
    ball.name='TRACKBALL'
    ball.data.materials.append(p['rubber_ball'])
    for face in ball.data.polygons:
        face.use_smooth=True
    for x in (-.008,.008):
        box('Encoche de rotation',(x,ball_y+.0095,.00065),(.0027,.0018,.00038),.0001,p['shadow'],root)
    for x,y in ((-.019,-.037),(.019,-.037),(-.018,.034),(.018,.034)):
        if model=='Mouse_3Button_PS2' and y>0:
            x+=.005
        box('Patin PTFE',(x,y,.0014),(.010,.008,.0028),.0018,p['skate'],root)
    for y in (-.028,.031):
        screw('Vis semelle',root,(0,y,.0024),(0,0,-1),.0019,p['steel'],p['electrical'])
    box('Cartouche de semelle',(0,-.020,.00235),(.026,.012,.00042),.0006,p['paper'],root)
    legend('Légende de semelle','P / 90',.0039,p['ink'],root,(0,-.020,.00210),(pi,0,0))
    mouse_buttons(root,s,p,model)
    grab=empty('MOUSE_GRIP',root,(.0005,-.015,.028 if len(s['buttons'])==3 else .024))
    grab['pose']='haut +Z, avant de la silhouette -Y'
    length=s['size'][1]/2/1000
    coord=(s['port_x']/1000,length+.005,.010)
    strain=empty('MOUSE_CABLE_OUT',root,(coord[0],length-.0025,coord[2]))
    tube('Passe-fil souris',strain,(0,.005,0),.0036,.012,p['jacket'],(0,1,0),radius_end=.0020)
    for i in range(4):
        tube('Rainure du passe-fil',strain,(0,.003+i*.002,0),.0034-i*.00029,
             .0006,p['jacket'],(0,1,0))
    end=(.155,length+.177,.0073 if len(s['buttons'])==3 else .0084)
    route=[coord,(coord[0],length+.027,.008),(-.016,length+.072,.0037),
           (-.023,length+.115,.003),(.013,length+.166,.003),
           (.079,length+.189,.003),(.130,length+.182,.0033),end]
    cable('CABLE_SOURIS',root,route,.00157,p['jacket'])
    if len(s['buttons'])==3:
        plug='FICHE_MINI_DIN_6'
        din(plug,root,end,-1.75,6,p)
    else:
        plug='FICHE_DB9'
        d_sub(plug,root,end,-1.75,'DE9',p)
        # A serial mouse plugs into a PC male COM port: recessed socket contacts.
        o=next(o for o in root.children if o.name.split('.')[0]==plug)
        o['specification']='DE-9 femelle (DB9 dans le catalogue)'
        for child in list(o.children):
            if child.name.startswith('Broche'):
                location=child.location.copy()
                bpy.data.objects.remove(child,do_unlink=True)
                xx,yy,zz=location
                tube('Alvéole femelle',o,(xx,yy+.0015,zz),.00062,.0011,p['pins'],
                     (0,1,0),bore=.00036,segments=12)
                tube('Fond de contact',o,(xx,yy+.0011,zz),.00035,.00035,p['electrical'],
                     (0,1,0),segments=12)
    names=['CLICK_LEFT','CLICK_RIGHT']
    if len(s['buttons'])==3:
        names.insert(1,'CLICK_MIDDLE')
    return {'reference':s['reference'],'cotes_cible_mm_LHP':[s['size'][i] for i in (0,2,1)],
            'repères':['MOUSE_GRIP','MOUSE_CABLE_OUT','TRACKBALL',plug]+names+['CLICK_POINT_'+k[6:] for k in names],
            'mouvements':names}


MARK={
 'S':['111','100','111','001','111'],'Y':['101','101','010','010','010'],
 'L':['100','100','100','100','111'],'V':['101','101','101','101','010'],
 'E':['111','100','110','100','111'],
}


def pad_texture(model,variant):
    n=512
    rng=np.random.default_rng(47017)
    y,x=np.indices((n,n),dtype=np.float32)
    x/=n-1
    y/=n-1
    soft=model=='Mousepad_Rect_Soft'
    if soft:
        signal=(np.cos(x*240*pi)*np.cos(y*206*pi))*.042
    else:
        signal=(np.cos(x*442*pi)*np.cos(y*442*pi))*.018
    signal+=rng.normal(0,.012,(n,n))
    edge=np.clip(.023-np.minimum.reduce([x,y,1-x,1-y]),0,.023)/.023
    wear=np.exp(-(((x-.56)/.28)**2+((y-.56)/.32)**2))*((np.sin(x*94+y*11)*.013)+.043)
    palette={'Gris':(.33,.36,.39),'Bleu':(.18,.34,.46),'Sylve':(.16,.34,.29)}
    pixels=np.ones((n,n,4),np.float32)
    for j,base in enumerate(palette[variant]):
        pixels[:,:,j]=np.clip(base*(1+signal+edge*.15+wear),0,1)
    if variant=='Sylve':
        panel=(x>.046)&(x<.355)&(y>.045)&(y<.116)
        pixels[panel,:3]*=.71
        thin=(x>.046)&(x<.355)&(y>.119)&(y<.122)
        pixels[thin,:3]=(.68,.57,.27)
        for num,letter in enumerate('SYLVE'):
            for i,row in enumerate(MARK[letter]):
                for j,unit in enumerate(row):
                    if unit=='1':
                        u,v=34+num*17+j*4,34+(4-i)*4
                        pixels[v:v+4,u:u+4,:3]=(.66,.72,.56)
        # Draw the fictional departmental mark with three original tapered strokes.
        for k in range(3):
            stroke=(x>.252+.021*k)&(x<.274+.021*k)&(abs(y-(x-.25-.021*k)*1.3-.077)<.006)
            pixels[stroke,:3]=(.78,.65,.32)
    # Blender's packed image is stored in sRGB; these samples are encoded values.
    image=bpy.data.images.new('Texture_'+model+'_'+variant,width=n,height=n,alpha=False)
    image.pixels.foreach_set(pixels.ravel())
    image.update()
    image.pack()
    return image


def mousepad(model,root,p,variant):
    soft=model=='Mousepad_Rect_Soft'
    w,d,r,h=(.232,.188,.016,.0062) if soft else (.202,.202,.007,.00265)
    loft('Dos antidérapant',[(0,w-.0013,d-.0013,r,0,0),(.00055,w,d,r,0,0),
         (.00118 if soft else .00058,w,d,r,0,0)],p['rubber'],root)
    side_top=h-.00048 if soft else h-.00020
    loft('Tranche mousse' if soft else 'Âme de stratifié',[
         (.00118 if soft else .00058,w,d,r,0,0),
         (side_top-.0004,w,d,r,0,0),
         (side_top,w-.0004,d-.0004,r,0,0)],p['edge'],root)
    obj=loft('MOUSEPAD_SURFACE',[
         (side_top,w-.00042,d-.00042,r,0,0),
         (h-.00019,w-.00030,d-.00030,r,0,0) if soft else (h-.00008,w-.00030,d-.00030,r,0,0),
         (h,w-.00135,d-.00135,r-.00045,0,0)],p['surface'],root)
    obj['role']='surface UV plane éditable'
    layer=obj.data.uv_layers.new(name='MOUSEPAD_PLANE')
    for loop in obj.data.loops:
        x,y,_=obj.data.vertices[loop.vertex_index].co
        layer.data[loop.index].uv=(x/(w-.00030)+.5,y/(d-.00030)+.5)
    mat=obj.data.materials[0]
    tex=mat.node_tree.nodes.new('ShaderNodeTexImage')
    tex.label='Remplacer ou retoucher cette image'
    tex.location=(-350,150)
    tex.image=pad_texture(model,variant)
    tex.extension='EXTEND'
    mat.node_tree.links.new(tex.outputs['Color'],mat.node_tree.nodes.get('Principled BSDF').inputs['Base Color'])
    return {'reference':'Mouse House MPD102 / textile' if soft else 'Fellowes Fastrac / construction stratifiée 1992',
            'cotes_cible_mm_LHP':[w*1000,h*1000,d*1000],'surfaces':['MOUSEPAD_SURFACE'],
            'mouvements':[],'repères':[]}
