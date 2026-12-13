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
    uint2 referenceBase;uint maxPrimitive,variants;
    uint vertices,maxBlasClusters;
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
    if(i==0){
#ifdef OASIS_NODE
        Stat[9]=2;
#else
        Stat[9]=1;
#endif
    }
    if(Output[Route(i)+2]!=i)return;
    uint n=0,tri=0,v=0;
    Range old=(Range)0;
    bool changed=cold!=0;
    if(!changed)old=Ranges[i];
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
    // Existing raster dispatch ABI: 16 instances per 2^22 group batch.
    uint groups=n<=65535u?n:((n+32767u)/32768u)*32768u;
    if(n==0||groups>=(1u<<22)/16u){FailCut();return;}
    if(changed||n!=old.count)InterlockedOr(Stat[4],1);
    Range r=(Range)0;r.count=n;r.indices=tri*3;r.vertices=v;
    InterlockedAdd(Stat[2],n,r.first);
    InterlockedAdd(Stat[3],r.indices,r.index);
    InterlockedAdd(Stat[6],v,r.vertex);
    InterlockedMax(Stat[15],n);
    if(n>0xffffffffu-r.first||r.indices>0xffffffffu-r.index||v>0xffffffffu-r.vertex)
        InterlockedOr(Stat[5],2u);
    if(r.first>clusters||n>clusters-r.first||r.index>indices||r.indices>indices-r.index||
        r.vertex>vertices||v>vertices-r.vertex||n>maxBlasClusters)FailCut();
    // Only stage offsets here. No modification of the published data
    // before every representative has passed its capacity checks.
    uint b=rows+clusters+6*i;
    Work[b]=r.first;Work[b+1]=r.count;Work[b+2]=r.vertex;
    Work[b+3]=r.vertices;Work[b+4]=r.index;Work[b+5]=r.indices;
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
    if(i<=clasMask)Table[i]=Invalid;
    if(i==0){
        Stat[0]=Stat[1]=Stat[2]=Stat[3]=Stat[6]=0;
        Stat[4]=cold!=0||Stat[7]!=Output[1];Stat[5]=Output[5]|uint(Output[1]>variants);
        Stat[8]=Output[0];Stat[9]=0;
        Stat[10]=Output[2];Stat[11]=Output[7];Stat[12]=Output[3];Stat[13]=Output[8];
        Stat[14]=Output[1];Stat[15]=0;
    }
}
[numthreads(64,1,1)]
void Mg2PackShape(uint3 tid:SV_DispatchThreadID){
    uint i=Linear(tid);
    bool ok=Stat[5]==0;
    if(ok||cold!=0){
        if(i<=routeMask)Routes[i+1]=uint4(0,0,Invalid,Invalid);
        if(i<rows)Ranges[i].count=0;
        if(i==0){
            Routes[0]=uint4(routeMask,0,0,0);
            Stat[7]=ok?Output[1]:0;
        }
    }
    if(i!=0)return;
    uint n=ok?(Stat[2]+63)/64:0;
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
    uint b=rows+clusters+6*i;
    Range r=(Range)0;
    r.first=Work[b];r.count=Work[b+1];r.vertex=Work[b+2];
    r.vertices=Work[b+3];r.index=Work[b+4];r.indices=Work[b+5];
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
[numthreads(64,1,1)]
void Mg2PackProof(uint3 tid:SV_DispatchThreadID){
    // Extra diagnostic view in registry order. Never read by the producer.
    uint i=Linear(tid);
    if(i<rows&&Stat[5]==0)Addresses[rows+i]=Addresses[Output[Route(i)+2]];
}
#endif
