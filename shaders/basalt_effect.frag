#version 450
layout(location=0) in vec2 shape;
layout(location=1) flat in vec3 brush;
layout(location=0) out vec4 outColor;

void main(){
    if(brush.z==0.0){
        vec2 delta=vec2(shape.x-clamp(shape.x,0.0,brush.x),shape.y);
        float radius=length(delta);
        float edge=1.0-smoothstep(0.64,1.0,radius);
        float heat=brush.y;
        vec3 ember=mix(vec3(1.0,0.12,0.018),vec3(1.0,0.58,0.15),1.0-smoothstep(0.0,0.75,radius));
        outColor=vec4(mix(vec3(0.075,0.032,0.022),ember,heat),edge*mix(0.66,0.99,heat));
    }else if(brush.z==1.0){
        float cloud=1.0-smoothstep(0.08,1.0,dot(shape,shape));
        outColor=vec4(0.59,0.57,0.54,cloud*cloud*brush.y);
    }else{
        outColor=vec4(1.0,0.23,0.035,0.32*(1.0-smoothstep(0.18,1.0,abs(shape.y))));
    }
}
