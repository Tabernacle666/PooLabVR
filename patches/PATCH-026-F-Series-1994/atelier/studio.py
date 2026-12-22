from core import *
def setup():
    col('99 • Studio')
    w=bpy.data.worlds.new('Day');S.world=w;w.use_nodes=True
    bg=w.node_tree.nodes.get('Background');bg.inputs[0].default_value=(.6,.69,.83,1);bg.inputs[1].default_value=.69
    mat('ground','858992',0,.78)
    floor=box('Cyc',(0,0,-52),(12000000,12000000,100),'ground',None)
    for x,y,z,power,dim,clr in [(-4,4,7,1200,5,(1,.93,.84)),(3,1,6,930,4,(.94,.96,1)),(-1,-8,7,1250,4,(1,.95,.84)),(2,-3,4,700,3,(.85,.91,1))]:
        l=bpy.data.lights.new('Strip','AREA');l.energy=power;l.shape='DISK';l.size=dim;l.color=clr
        o=place('Softbox',l,(1000*x,1000*y,1000*z),None,(V((0,-1.2,1))-V((x,y,z))).to_track_quat('-Z','Y'))
    def camera(n,p,target,lens,ortho=0):
        ca=bpy.data.cameras.new(n);ca.lens=lens;ca.clip_start=.008;ca.clip_end=150.
        if ortho:ca.type='ORTHO';ca.ortho_scale=ortho
        return place(n,ca,V(p)*1000,None,(V(target)-V(p)).to_track_quat('-Z','Y'))
    length=(-rear+838)/1000;mid=.838-length/2
    S.camera=camera('Avant',(-length*.81,mid+length*1.13,3.57),(0,mid+.43,1.09),44)
    camera('Arriere',(length*.77,mid-length*1.18,4.15),(0,mid-.45,1.06),47)
    camera('Profil',(-16,mid,1.2),(0,mid,1.2),50,11.6)
    camera('Cabine',(-4.35,5.64,2.55),(0,-.53,1.19),52)
    camera('Poste',(-.50,-1.413,1.955),(-.341,-.64,1.475),18)
    camera('Compteurs',(-.50,-1.365,1.936),(-.49,-.769,1.47),32)
    camera('Porte',(-3.12,-2.14,1.86),(-.65,-.93,1.46),29)
    camera('Ouvert',(-4.91,3.44,2.35),(0,-.31,1.26),46)
    camera('AvantRoue',(-2.95,.33,.72),(-1.08,0,.53),54)
    camera('Flanc',(-2.97,0,.51),(-1.02,0,.51),34)
    camera('ArriereRoue',(.93,0,.52),(-1.06,0,.52),34)
    camera('ProfilRoue',(-1.03,1.85,.52),(-1.03,0,.52),30)
    camera('Chaine',(-2.67,-.21,1.3),(-.594,.295,1.241),48)
    camera('TrainAvant',(-2.25,2.7,-1.53),(0,0,.68),43)
    camera('Coupe',(-.89,axles[0]*.001-2.1,.52),(-.89,axles[0]*.001,.52),34,2.02).data.clip_start=2.1
    camera('Pneu',(-1.64,.91,1.01),(-1.06,.36,.794),63)
    camera('Jumelees',(-2.87,axles[0]*.001-1.51,1.44),(-.854,axles[0]*.001,.56),52)
    camera('Eclate',(-3.58,axles[0]*.001-4.48,1.67),(-1.55,axles[0]*.001,.5),54)
    camera('Dessus',(0,mid,17),(0,mid,0),50,(length+1)*1.65)
    camera('Ponts',(-2.74,-WB*.001-3.1,-1.31),(0,-WB*.001,.65),46)
    camera('Dessous',(0,mid,-15),(0,mid,0),50,(length+1)*1.65)
