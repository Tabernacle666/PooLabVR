#version 450
layout(location=0) in vec2 uv;
layout(location=1) flat in int guide;
layout(location=0) out vec4 pixel;
layout(std430,binding=0) readonly buffer Display { vec4 row[20]; uint pixels[]; } board;
void main(){
    vec2 size=board.row[18].xy;
    if(guide==1){
        vec2 edge=min(uv,size-uv);
        if(min(edge.x,edge.y)>3. || max(edge.x,edge.y)>54.) discard;
        pixel=vec4(.25,.97,.93,.9);
        return;
    }
    vec2 shift=abs(uv-vec2(board.row[13].w,board.row[14].w));
    if(max(shift.x,shift.y)<8.5 && min(shift.x,shift.y)<1.5){
        pixel=vec4(1.,.52,.065,1.);
        return;
    }
    uvec2 p=uvec2(clamp(uv,vec2(0.),size-1.));
    uint c=board.pixels[p.y*uint(size.x)+p.x];
    uint a=c>>24;
    if(a==0u) discard;
    vec3 rgb=vec3((c>>16)&255u,(c>>8)&255u,c&255u)/255.;
    pixel=vec4(pow(rgb,vec3(2.1)),a==255u?1.:min(1.,float(a)*board.row[17].w/200.));
}
