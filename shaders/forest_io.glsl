// std430 ABI matches ForestData.h and VkAccelerationStructureInstanceKHR.
const uint INVALID=0xffffffffu;
#ifndef FOREST_SET
#define FOREST_SET 0
#endif
struct Geometry {uvec4 a;uvec4 b;vec4 sphere;vec4 color;float alphaCutoff;uint alphaMask;uvec2 pad;};
struct Cluster {vec4 sphere;uint refinedGroup;uint firstVertex;uint vertexCount;uint firstIndex;uint indexCount;uint group;uvec2 pad;};
struct Vertex {vec4 a;vec4 b;};
struct Instance {vec4 transform;uvec4 data;};
layout(set=FOREST_SET,binding=0,std430) readonly buffer Geometries {Geometry geos[];};
layout(set=FOREST_SET,binding=2,std430) readonly buffer Clusters {Cluster clusters[];};
layout(set=FOREST_SET,binding=4,std430) readonly buffer Vertices {Vertex vertices[];};
layout(set=FOREST_SET,binding=5,std430) readonly buffer Indices {uint indices[];};
layout(set=FOREST_SET,binding=6,std430) readonly buffer Instances {Instance instances[];};
layout(set=FOREST_SET,binding=9,std140) uniform Frame {mat4 vp[2];vec4 eyes[2];uvec4 counts;vec4 params;uvec4 ptlas;vec4 ground;vec4 lamp;vec4 bikeLamp;vec4 bikeAxis;vec4 fogLayer;vec4 fogTint;vec4 atcLamp;vec4 atcAxis;vec4 shuttleLamps[2];vec4 shuttleAxes[2];vec4 shuttleOptics;} frame;
layout(set=FOREST_SET,binding=10) uniform sampler2DArray forestTexture;
layout(set=FOREST_SET,binding=11,std430) readonly buffer Residency {uvec4 residentGroups[];};
layout(set=FOREST_SET,binding=12,std430) readonly buffer GroupGeometry {uint groupGeometry[];};
vec3 rotateY(vec3 p,float c,float s){return vec3(c*p.x+s*p.z,p.y,-s*p.x+c*p.z);}
float groundY(Instance i,float coefficient){return coefficient*dot(i.transform.xy,i.transform.xy);}
vec3 worldPosition(Instance i,vec3 p){
    return rotateY(p*i.transform.z,cos(i.transform.w),sin(i.transform.w))+vec3(i.transform.x,groundY(i,frame.ground.x),i.transform.y);
}
vec4 worldSphere(Instance i,vec4 s){return vec4(worldPosition(i,s.xyz),s.w*i.transform.z);}
