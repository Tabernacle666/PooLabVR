#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "view.glsl"
layout(location=0) in vec3 pos;
layout(location=1) in vec3 normal;
layout(location=2) in vec4 albedo;
layout(location=0) out vec3 local;
layout(location=1) out vec3 norm;
layout(location=2) out vec3 eye;
layout(location=3) flat out vec4 paint;
layout(location=4) flat out float seed;
mat2 rotate(float a){return mat2(cos(a),sin(a),-sin(a),cos(a));}
void main(){
    int room=int(board.row[0].x), role=int(albedo.w);
    float t=board.row[0].y;
    int id=gl_InstanceIndex;
    bool play=board.row[0].w>0.;
    local=pos;
    norm=normal;
    paint=albedo;
    seed=fract(float(id)*.618034);
    vec3 p=pos;
    Eye e=cam.eyes[gl_ViewIndex];
    if(role==0){
        gl_Position=vec4(pos.xy,.000001,1.);
        eye=e.forward.xyz + (pos.x-e.x.w)*e.x.xyz/dot(e.x.xyz,e.x.xyz)
                          + (pos.y-e.y.w)*e.y.xyz/dot(e.y.xyz,e.y.xyz);
        return;
    }
    if(role==6 || role==7){
        vec2 target=board.row[1].xy;
        float radius=board.row[1].z;
        if(role==7){
            target=board.row[2].xy;
            radius=.037;
            if(room==3){target=vec2(0);radius=.25+.25*abs(sin(t*3.141593));}
        }
        p=vec3(target+pos.xy*radius,-2.6);
        if(role==6 && room==2)p.xy-=pos.xy*board.row[2].w*.31;
        paint.rgb=board.row[1].w>0.?vec3(.22,1.,.74):role==7?vec3(1.):vec3(1.,.42,.11);
    }
    if(role==8){
        float life=clamp(board.row[4].z/.55,0.,1.);
        float a=float(id)*2.399963;
        float size=(1.-life)*(.018+.04*seed);
        float r=.11+(.26+.74*seed)*(1.-(1.-life)*(1.-life));
        vec2 center=board.row[4].xy+vec2(cos(a),sin(a))*r;
        center.y-=.47*life*life;
        p=vec3(center+rotate(a+life*6.)*pos.xy*size,-2.6+.36*sin(a*11.)*life);
        paint.rgb=mix(vec3(.13,.88,.97),vec3(1.,.55,.08),step(.4,seed));
    }
    if(role==1 || role==5){
        bool hero=id==0;
        vec3 anchor=vec3(0.,0.,-2.6);
        float scale=room==2?.99:room==4?1.32:1.05;
        float a=float(id)*2.399963,angle=t*.46+.5;
        if(!hero){
            float tier=sqrt(float(id));
            float r=.92+fract(tier*.066)*3.45;
            float z=4.1+mod(tier,24.)*.76;
            vec2 spread=vec2(cos(a+t*.088),sin(a+t*.088));
            anchor=vec3(spread*(.14+r*.23)*z,-z);
            scale=z*min(.13,1.65/max(1.,tier));
            angle+=a;
            if(room==1){
                anchor.y+=.24*sin(t*1.83+a);
                scale*=.7;
            }
            if(room==2){
                scale=z*(.24+.21*seed);
                anchor.x+=.34*sin(t+a);
                anchor.y+=.32*cos(t*.68+a);
            }
            if(room==3){
                float row=floor(float(id-1)/24.);
                float theta=(mod(float(id-1),24.)-11.5)*.101;
                float d=4.4+row*.28;
                scale=d*.092;
                anchor=vec3(d*sin(theta),d*(-.35+.104*mod(row,10.))+.2*sin(a+t*3.),-d*cos(theta));
                angle=-theta;
            }
        }
        if(room==0){
            p.yz=rotate(.28)*p.yz;norm.yz=rotate(.28)*norm.yz;
            angle=hero?.65*sin(t*.58):angle;
        }
        if(room==1){
            float flap=sign(p.x)*(.9*sin(4.*t+a)-.55);
            p.xz=rotate(flap)*p.xz;norm.xz=rotate(flap)*norm.xz;
            angle=.34*sin(t+a);
        }
        if(room==2) p.x+=max(-p.y,0.)*.18*sin(5.*p.y+t*2.+a);
        if(room==3 && hero) angle=.22*sin(t);
        if(room!=4){p.xz=rotate(angle)*p.xz;norm.xz=rotate(angle)*norm.xz;}
        if(hero && play){
            anchor.xy=board.row[1].xy;
            scale=(room==4?.34:room==3?.58:.43)*(1.+.2*board.row[2].z);
        }else if(hero && room!=4)anchor.y+=.042*sin(1.3*t);
        p=p*scale+anchor;
    }
    gl_Position=projectPoint(p);
    eye=e.origin.xyz-p;
}
