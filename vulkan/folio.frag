#version 450
layout(location=0) in vec3 local;
layout(location=1) in vec3 norm;
layout(location=2) in vec3 eye;
layout(location=3) flat in vec4 paint;
layout(location=4) flat in float seed;
layout(location=0) out vec4 pixel;
layout(std430,binding=0) readonly buffer Display { vec4 row[20]; uint pixels[]; } board;
layout(binding=1) uniform sampler2D atlas;
const vec3 gold=vec3(1.,.62,.19);
void main(){
    vec2 p=local.xy;
    float t=board.row[0].y;
    vec3 col;
    if(paint.a==9.){
        vec2 uv=vec2(abs(p.x),p.y*.5+.5);
        float binding=smoothstep(0.,.13,uv.x);
        vec2 st=(uv+vec2(floor(4.*seed),floor(4.*fract(seed*8.))))*.25;
        col=textureLod(atlas,st,0.).rgb;
        vec3 ink=vec3(0.);
        int n=clamp(int(board.row[0].z),1,88);
        for(int k=1;k<n;k++){
            vec2 shift=vec2(.75487,.56984)*float(k);
            vec2 page=st*(2.2+.02*float(k))+shift+.017*sin(t+float(k)+st.yx*20.);
            ink+=textureLod(atlas,page,0.).rgb;
        }
        col=(col*1.45+ink*(1.7/float(n)))*(.4+.6*binding);
        col+=gold*(exp(-90.*uv.x)+.68*step(.974,max(uv.x,abs(p.y))));
    }else{
        float r=length(p);
        if(r>1.)discard;
        vec2 q=clamp(.5+.5*p+normalize(eye).xy*.047,.003,.997);
        col=textureLod(atlas,(q+vec2(mod(seed,8.),floor(seed/8.)))/8.,0.).rgb;
        if(r>.9)col=gold*(.52+.34*sin(168.*r)+.23*cos(28.*atan(p.x,p.y)));
        col+=gold*.48*exp(-56.*abs(r-.89));
    }
    pixel=vec4(col*board.row[3].x,1.);
}
