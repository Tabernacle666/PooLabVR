#version 450
layout(location=0) in vec3 world;
layout(location=1) in vec3 normal;
layout(location=2) in vec2 uv;
layout(location=3) flat in vec3 stone;
layout(location=4) in vec3 ray;
layout(location=0) out vec4 pixel;
layout(std430,binding=0) readonly buffer Display {vec4 row[20];uint pixels[];} board;
int ridge(int q){return abs((q&127)-64);}
int mineral(ivec3 p,int type){
    int x=p.x,y=p.y,z=p.z;
    int band=(y*3+x+2*z+ridge(x-z)+ridge(y+z)/2+
              abs(((x*3+y+z)&511)-256)/2+ridge(2*x+3*z)/3)&255;
    uint h=uint(x)*1597334677u ^ uint(y)*3812015801u ^ uint(z)*2798796415u;
    h=(h^(h>>16))*2246822519u;
    if(band<4||(h>>26)==0u)return 6;
    if(band<11||(h>>26)==1u)return 5;
    if(band>238)return 4;
    if(type==8)return 1+((band+ridge(x+y-z))&255)/86;
    return type-7;
}
void main(){
    vec3 n=normalize(normal),v=normalize(ray);
    float d=length(ray),t=board.row[4].z;
    vec3 opal=vec3(.042,.95,.84),sun=vec3(1.,.39,.063);
    const vec3 minerals[7]=vec3[7](vec3(0),vec3(.006,.015,.038),vec3(.01,.055,.072),
        vec3(.024,.019,.078),vec3(.23,.039,.41),vec3(.006,.42,.37),vec3(.91,.19,.012));
    int m=int(stone.x);
    bool natural=m>=8;
    float detail=natural?1.-smoothstep(.65,1.38,d):0.;
    int parent=natural?m-7:m;
    if(natural)m=detail>0.?mineral(ivec3(floor(world*1000.-n*.25)),m):parent;
    vec3 base=mix(minerals[parent],minerals[m],detail);
    vec2 e=min(uv,1.-uv);
    float edge=min(e.x,e.y);
    float pixelWidth=max(.0001,d*.001/stone.y);
    float rim=(1.-smoothstep(.001,.011+pixelWidth,edge))*(1.-smoothstep(.025,.13,pixelWidth));
    if(natural)rim=0.;
    float wave=dot(world,vec3(1.9,3.4,.76));
    float vein=abs(fract(.2*wave+.24*sin(3.*world.y+world.x)+.085*sin(7.*world.z+world.x*5.))-.5);
    float seam=1.-smoothstep(.0,.013+.002*d,vein);
    vec3 l=vec3(-1.3,3.8,-3.2)-world;
    float diffuse=max(0.,dot(normalize(l),n));
    float glow=1./(1.+.115*dot(l,l));
    float lamp=max(.12,dot(-v,n))/(1.+.096*d*d);
    float fres=1.-abs(dot(v,n));
    float sheen=pow(max(0.,dot(reflect(v,n),normalize(l))),18.);
    vec3 c=base*(.26+diffuse*.49+lamp*1.4+glow*1.8+(natural?.16:stone.z*.36));
    c+=opal*(.015+.105*glow)*fres*fres+sun*(.27*sheen+.013*glow);
    c+=base*rim*.41;
    float cuts=smoothstep(0.,.12,edge+pixelWidth*.7);
    c+=mix(opal,sun,natural?smoothstep(-.6,.6,sin(wave)):step(.6,stone.z))*seam*(.084+glow*.28);
    if(parent>=4){
        float light=.84+.16*sin(t*.83+wave);
        c+=base*light*(m==4?.21:.67)+base*(rim+seam)*1.57;
        c+=vec3(.45,.68,.82)*sheen+vec3(.66,.78,.93)*seam*.41;
        c+=mix(opal,sun,step(5.5,float(parent)))*.24*pow(fres,2.);
    }
    if(!natural){
        c*=mix(.56+.44*cuts,1.,1.-smoothstep(.025,.085,stone.y));
        c*=.7+.4*max(dot(normalize(vec3(-.8,1.,.4)),n),0.);
    }
    else{
        float stratum=sin(18.*wave+.8*sin(9.*world.x+5.*world.z));
        c*=.88+.14*stratum;
        // Inset grain floors receive less light than the lip.
        vec3 grain=mod(floor(world*1000.-n*.25),32.);
        float depth=dot(abs(n),min(grain,31.-grain));
        if(depth==1.)c*=1.-.55*detail;
        c+=base*(.42*detail+.12)*max(0.,stratum);
    }
    c=mix(c,vec3(.008,.018,.056),smoothstep(5.,23.,d)*.83);
    if(board.row[5].w>0.){
        vec3 local=abs(world-board.row[5].xyz)-board.row[5].w*.5;
        float nearEdge=max(max(min(local.x,local.y),min(local.z,local.y)),min(local.x,local.z));
        float radius=max(.0005,.0016*d);
        float delta=length(world-board.row[6].xyz);
        float halo=1.-smoothstep(radius*2.,radius*3.2,delta);
        float outline=1.-smoothstep(radius,radius*2.,abs(nearEdge));
        if(max(local.x,max(local.y,local.z))>radius*2.)outline=0.;
        c+=mix(sun,opal,board.row[6].w)*(outline+halo)*2.4;
    }
    pixel=vec4(c/(.86+c*.84),1.);
}
