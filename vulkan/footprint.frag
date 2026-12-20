#version 450
layout(location=0) in vec2 uv;
layout(location=1) flat in float sheet;
layout(location=2) in float crystal;
layout(location=0) out vec4 pixel;
layout(std430,binding=0) readonly buffer Display {vec4 row[20]; uint pixels[];} board;
const vec3 gold=vec3(1.,.54,.14);
float glint(float x,float k){return exp(-abs(x)*k);}
void main(){
    int room=int(board.row[0].x);
    int passes=clamp(int(board.row[5].z),1,320);
    float t=board.row[0].y;
    vec2 p=uv;
    float r=length(p),a=atan(p.y,p.x);
    float edge=max(abs(p.x),abs(p.y));
    float alpha=1.;
    vec3 col;
    if(room==10){
        // Ice rose. No material loop, texture, discard or extra draw per cell.
        float b=abs(fract((a+.047*t)*1.90986+.5)-.5);
        vec2 v=r*vec2(cos(.524*b),sin(.524*b));
        float cut=abs(v.x-.53)+v.y*2.1;
        float facets=floor(8.*cut)*.125;
        col=mix(vec3(.013,.026,.13),vec3(.082,.75,1.),.5+.5*cos(23.*facets+1.1*t));
        col*=.32+.65*abs(cos(10.*b+9.*r))+.24*sin(14.*r+t)+.23*crystal;
        col+=gold*(glint(cut-.38,130.)+glint(r-.93,180.)+glint(b,150.)*.32);
        col+=vec3(.46,.9,1.)*(glint(v.y-.04,150.)+glint(r-.18,110.)+2.*exp(-r*9.));
        col*=1.-.91*smoothstep(.92,1.,r);
    }else if(room==11 || room==12){
        // A dependent recurrence. Every pass contributes to the final colour.
        vec2 z=p;
        float relief=0.;
        for(int i=0;i<passes;++i){
            float k=float(i);
            z=.65*sin(2.4*z.yx+.32*t+.13*k)+.71*p;
            relief+=sin(7.*z.x-4.*z.y+.23*k)/(.94+.12*k);
        }
        if(room==11){
            float foam=relief+.85*sin(14.*r-.75*t);
            col=mix(vec3(.002,.025,.062),vec3(.012,.71,.50),.52+.45*sin(foam));
            col+=vec3(.56,.90,.83)*glint(foam-.36,3.3);
            col+=gold*(glint(foam+1.74,8.)+.65*glint(r-.71,150.));
        }else{
            float h=sqrt(max(0.,1.-r*r));
            float band=relief*.68+6.*h+.8*sin(5.*a+6.*r+t*.4);
            vec3 pearl=.46+.33*cos(band+vec3(.4,2.6,4.3));
            vec2 shine=p-vec2(.31,-.36);
            pearl=pearl*(.26+.84*h)+1.5*exp(-dot(shine,shine)*26.)+gold*glint(r-.94,62.);
            col=mix(vec3(.038,.006,.048),pearl,1.-smoothstep(.94,.965,r));
            col+=gold*(glint(r-.98,165.)+.44*glint(r-.99-.06*cos(24.*a),160.));
        }
    }else{
        // Same shader and screen area for every silk sheet. Blend back to front.
        float phase=.39*sheet+.24*t;
        vec2 q=p;
        float silk=0.;
        for(int i=0;i<passes;++i){
            q=p+.14*sin(3.*q.yx+phase+.2*float(i));
            silk+=sin(q.x*3.+phase+q.y*2.);
        }
        float hem=.60+.17*cos(6.*a+phase)+.08*silk;
        float lace=glint(r-hem,100.);
        float pleat=.5+.5*cos(3.*silk+4.*r+phase);
        col=mix(vec3(.12,.014,.58),vec3(1.,.11,.28),pleat)*(.36+.42*pleat);
        col+=gold*lace+vec3(.16,.72,.94)*glint(r-hem+.054,44.);
        alpha=.055+.14*pleat+.46*lace;
    }
    col+=gold*(glint(edge-.985,220.)+.55*glint(edge-.952,230.));
    pixel=vec4(col*board.row[3].x,alpha);
}
