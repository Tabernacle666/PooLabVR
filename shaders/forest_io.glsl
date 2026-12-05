// std430 ABI matches src/forest/ForestData.h.
const uint INVALID=0xffffffffu;
struct Geometry {uvec4 a;uvec4 b;vec4 sphere;vec4 color;float alphaCutoff;uint alphaMask;uvec2 pad;};
struct Group {vec4 sphere;float error;uint firstCluster;uint clusterCount;uint depth;};
struct Cluster {vec4 sphere;uint refinedGroup;uint firstVertex;uint vertexCount;uint firstIndex;uint indexCount;uint group;uvec2 pad;};
struct Node {vec4 sphere;float error;uint group;uint firstChild;uint escape;};
struct Vertex {vec4 a;vec4 b;};
struct Instance {vec4 transform;uvec4 data;};
layout(set=0,binding=0,std430) readonly buffer Geometries {Geometry geos[];};
layout(set=0,binding=1,std430) readonly buffer Groups {Group groups[];};
layout(set=0,binding=2,std430) readonly buffer Clusters {Cluster clusters[];};
layout(set=0,binding=3,std430) readonly buffer Nodes {Node nodes[];};
layout(set=0,binding=4,std430) readonly buffer Vertices {Vertex vertices[];};
layout(set=0,binding=5,std430) readonly buffer Indices {uint indices[];};
layout(set=0,binding=6,std430) readonly buffer Instances {Instance instances[];};
#ifdef FOREST_WRITABLE
layout(set=0,binding=7,std430) buffer Selected {uvec4 selected[];};
layout(set=0,binding=8,std430) buffer Status {uint count;uint overflow;uint dispatchX;uint dispatchY;uint dispatchZ;uint reserved;} status;
#else
layout(set=0,binding=7,std430) readonly buffer Selected {uvec4 selected[];};
layout(set=0,binding=8,std430) readonly buffer Status {uint count;uint overflow;uint dispatchX;uint dispatchY;uint dispatchZ;uint reserved;} status;
#endif
layout(set=0,binding=9,std140) uniform Frame {mat4 vp[2];vec4 eyes[2];uvec4 counts;vec4 params;} frame;
layout(set=0,binding=10) uniform sampler2DArray forestTexture;
layout(set=0,binding=11,std430) readonly buffer Residency {uvec4 residentGroups[];};
#ifdef FOREST_WRITABLE
layout(set=0,binding=12,std430) coherent buffer Requests {uint groupRequests[];};
layout(set=0,binding=13,std430) readonly buffer BlasCache {uvec4 blasCache[];};
layout(set=0,binding=14,std430) writeonly buffer BlasAssignments {uint instanceBlas[];};
layout(set=0,binding=15,std430) buffer BlasDemand {uint speciesDemand[];};
#endif
bool resident(uint group){return residentGroups[group].x!=INVALID;}
vec3 rotateY(vec3 p,float c,float s){return vec3(c*p.x+s*p.z,p.y,-s*p.x+c*p.z);}
vec3 worldPosition(Instance i,vec3 p){
    return rotateY(p*i.transform.z,cos(i.transform.w),sin(i.transform.w))+vec3(i.transform.x,0.0,i.transform.y);
}
vec4 worldSphere(Instance i,vec4 s){return vec4(worldPosition(i,s.xyz),s.w*i.transform.z);}
