// Consume the exact compact payload from Mg2SelectCompact on the producer
// queue. Representative row numbers are private to this generation.
struct Entry {uint4 key;uint first,count;uint2 structural;uint4 node;float4 root,rotation,scale;};
struct Source {uint4 meshlet;float4 sphere,box,center;uint4 identity;};
struct Range {uint first,count,vertex,vertices,index,indices;float4 center;};
struct Page {float4 sphere;float error;uint root,count,triangles;uint opaque,firstId,firstCluster,pad;};
StructuredBuffer<uint> Output:register(t0);
StructuredBuffer<Entry> Registry:register(t1);
StructuredBuffer<Source> Sources:register(t2);
StructuredBuffer<uint> Local:register(t3);
StructuredBuffer<uint> Templates:register(t4);
StructuredBuffer<Page> Pages:register(t5);
StructuredBuffer<uint2> ClasVA:register(t6);
StructuredBuffer<uint2> BlasVA:register(t7);
RWStructuredBuffer<uint> Stat:register(u0);
RWStructuredBuffer<uint4> Routes:register(u1);
RWStructuredBuffer<Range> Ranges:register(u2);
RWStructuredBuffer<uint4> Meshlets:register(u3);
RWStructuredBuffer<float4> Bounds:register(u4);
RWStructuredBuffer<float4> Boxes:register(u5);
RWStructuredBuffer<uint> Indices:register(u6);
RWStructuredBuffer<uint> First:register(u7);
RWStructuredBuffer<uint4> Keys:register(u8);
RWStructuredBuffer<uint> Table:register(u9);
RWStructuredBuffer<uint> TriArgs:register(u10);
RWStructuredBuffer<uint4> BlasArgs:register(u11);
RWStructuredBuffer<uint2> Refs:register(u12);
RWStructuredBuffer<uint2> Addresses:register(u13);
RWStructuredBuffer<uint> Work:register(u14);
RWStructuredBuffer<uint> Dispatch:register(u15);
cbuffer Config:register(b0){
    uint rows,routeMask,clasMask,clusters;
    uint indices,stride,blasStride,cold;
    uint2 referenceBase;uint maxPrimitive,pad;
};
static const uint Invalid=0xffffffffu;
uint Route(uint i){return 10u+4u*i;}
uint Linear(uint3 id){return id.x+id.y*65535u*64u;}
uint Hash(uint3 key){
    uint h=key.x*0x9e3779b1u^key.y*0x85ebca6bu^key.z*0xc2b2ae35u;
    h^=h>>16u;h*=0x7feb352du;return h^(h>>15u);
}
void FailCut(){InterlockedOr(Stat[5],1u);}
struct Iterator {uint first,start,count,word,bits,at,mode;};
Iterator Begin(uint row){
    uint off=Output[Route(row)+3],p=Output[off],code=Output[off+1];
    Iterator it=(Iterator)0;
    it.first=Registry[row].first;it.start=off+2;it.count=code&0x7fffffff;it.mode=code>>31;
    if(p!=0){it.mode=2;it.first=Pages[p-1].firstCluster;it.count=Pages[p-1].count;}
    return it;
}
uint Next(inout Iterator it){
    if(it.mode==2)return it.at<it.count?it.first+it.at++:Invalid;
    if(it.mode==0){
        if(it.at>=it.count)return Invalid;
        return it.first+Output[it.start+it.at++];
    }
    while(it.bits==0){
        if(it.at>=it.count)return Invalid;
        it.word=it.at*32;it.bits=Output[it.start+it.at++];
    }
    uint k=it.first+it.word+firstbitlow(it.bits);it.bits&=it.bits-1;
    return k;
}
// Exact reuse against this idle bank. Comparing source offsets (unique in
// the immutable catalogue) in order also proves all primitive bases equal.
void Measure(uint i){
    if(i>=rows||Output[5]!=0)return;
    if(Output[Route(i)+2]!=i){Ranges[i].count=0;return;}
    uint n=0,tri=0,v=0;
    Range old=Ranges[i];
    bool changed=cold!=0;
    Iterator it=Begin(i);
    for(;;){
        uint id=Next(it);if(id==Invalid)break;
        Source c=Sources[id];
        if(!changed){
            if(n>=old.count)changed=true;
            else if(Meshlets[old.first+n].x!=c.meshlet.x)changed=true;
        }
        if(tri>maxPrimitive)FailCut();
        ++n;tri+=c.meshlet.w;v+=c.meshlet.z;
    }
    if(n==0||n>=262144u){FailCut();return;}
    if(changed||n!=old.count)InterlockedOr(Stat[4],1);
    Range r=(Range)0;r.count=n;r.indices=tri*3;r.vertices=v;
    InterlockedAdd(Stat[2],n,r.first);
    InterlockedAdd(Stat[3],r.indices,r.index);
    InterlockedAdd(Stat[6],v,r.vertex);
    if(r.first>clusters||n>clusters-r.first||r.index>indices||r.indices>indices-r.index)FailCut();
    Ranges[i]=r;
}
#ifdef OASIS_NODE
struct Grid {uint3 size:SV_DispatchGrid;};
[Shader("node")][NodeLaunch("broadcasting")][NodeIsProgramEntry]
[NodeMaxDispatchGrid(65535,256,1)][NumThreads(64,1,1)]
void PackNode(DispatchNodeInputRecord<Grid> input,uint3 id:SV_DispatchThreadID){Measure(Linear(id));}
#else
[numthreads(64,1,1)]
void Mg2PackMeasure(uint3 id:SV_DispatchThreadID){Measure(Linear(id));}
[numthreads(64,1,1)]
void Mg2PackClear(uint3 tid:SV_DispatchThreadID){
    uint i=Linear(tid);
    if(i<=routeMask)Routes[i+1]=uint4(0,0,Invalid,Invalid);
    if(i<=clasMask)Table[i]=Invalid;
    if(i==0){
        Routes[0]=uint4(routeMask,0,0,0);
        Stat[0]=Stat[1]=Stat[2]=Stat[3]=Stat[6]=0;
        Stat[4]=cold!=0||Stat[7]!=Output[1];Stat[5]=Output[5];
        Stat[7]=Output[1];Stat[8]=Output[0];
    }
}
[numthreads(1,1,1)]
void Mg2PackShape(){
    uint n=Stat[5]==0?(Stat[2]+63)/64:0;
    Dispatch[0]=min(n,65535u);Dispatch[1]=(n+65534)/65535;Dispatch[2]=1;
}
[numthreads(64,1,1)]
void Mg2PackEmit(uint3 tid:SV_DispatchThreadID){
    uint i=Linear(tid);
    if(i>=rows||Stat[5]!=0)return;
    uint rep=Output[Route(i)+2];
    uint3 key=Registry[i].key.xyz;uint slot=Hash(key)&routeMask;
    for(uint probe=1;probe<=routeMask+1;++probe){
        uint before;InterlockedCompareExchange(Routes[slot+1].z,Invalid,key.z,before);
        if(before==Invalid){
            Routes[slot+1].xy=key.xy;Routes[slot+1].w=rep|0x80000000u;
            InterlockedMax(Routes[0].y,probe);break;
        }
        slot=(slot+1)&routeMask;
    }
    if(i!=rep)return;
    Range r=Ranges[i];
    Iterator it=Begin(i);
    uint primitive=0;float3 box=0;
    for(uint j=0;j<r.count;++j){
        uint id=Next(it);Source c=Sources[id];
        if(!j){First[i]=c.identity.x;r.center=c.center;}
        box=max(box,c.box.xyz);
        uint k=r.first+j;Meshlets[k]=c.meshlet;Bounds[k]=c.sphere;
        Keys[k]=uint4(id,primitive,r.index+3*primitive,0);
        primitive+=c.meshlet.w;
    }
    Boxes[i]=float4(box,1);Ranges[i]=r;
    if(Stat[4]!=0){
        uint ordinal;InterlockedAdd(Stat[1],1,ordinal);
        uint64_t va=(uint64_t(referenceBase.y)<<32)+referenceBase.x+uint64_t(r.first)*8;
        BlasArgs[ordinal]=uint4(r.count,blasStride,uint(va),uint(va>>32));
        Work[ordinal]=i;
    }
}
[numthreads(64,1,1)]
void Mg2PackClusters(uint3 tid:SV_DispatchThreadID){
    uint k=Linear(tid);if(k>=Stat[2])return;
    uint3 item=Keys[k].xyz;
    uint4 c=Sources[item.x].meshlet;
    for(uint j=0;j<3*c.w;++j)Indices[item.z+j]=c.x+Local[c.y+j];
    if(!Stat[4])return;
    // Publish only the index of a fully written key. The compact slot is
    // consumed in a later dispatch, never by spinning on another wave.
    uint slot=Hash(uint3(item.xy,0))&clasMask;
    for(uint p=0;p<=clasMask;++p){
        uint prior;InterlockedCompareExchange(Table[slot],Invalid,k,prior);
        if(prior==Invalid){
            uint outSlot;InterlockedAdd(Stat[0],1,outSlot);
            for(uint w=0;w<stride;++w){
                uint value=Templates[item.x*stride+w];
                TriArgs[outSlot*stride+w]=w==3?(value|item.y):value;
            }
            Keys[k].w=outSlot;Work[rows+k]=k;return;
        }
        if(all(Keys[prior].xy==item.xy)){Work[rows+k]=prior;return;}
        slot=(slot+1)&clasMask;
    }
}
[numthreads(64,1,1)]
void Mg2PackGather(uint3 tid:SV_DispatchThreadID){
    uint i=Linear(tid);
    if(i<Stat[2]&&Stat[4]!=0)Refs[i]=ClasVA[Keys[Work[rows+i]].w];
}
[numthreads(64,1,1)]
void Mg2PackPublish(uint3 tid:SV_DispatchThreadID){
    uint i=Linear(tid);
    if(i<Stat[1])Addresses[Work[i]]=BlasVA[i];
}
#endif
