// RTXMG-style spatial group traversal, exact DAG cut and GPU cut sharing.
// All source-order masks are immutable before the hash/compact pass.
struct Page {
    float3 center; float radius;
    float error; uint isRoot,clusterCount,triangles;
    uint opaque,firstId,firstCluster,pad1;
};
struct Cluster { uint page,refined,triangles,localIndex; };
struct LodNode {
    float3 center; float radius;
    float error; uint force,page,escape;
};
struct Eye { float4 positionFocal,motionNear; };
struct Instance {
    uint first,count,structuralFirst,structuralCount;
    uint outputOffset,eyeCount,visible,previousCluster;
    uint nodeRoot,nodeEnd;
    float demandScale,errorPixels;
    Eye eyes[4];
};
StructuredBuffer<Page> Pages : register(t0);
StructuredBuffer<Cluster> Clusters : register(t1);
StructuredBuffer<Instance> Instances : register(t2);
StructuredBuffer<uint> Structural : register(t3);
StructuredBuffer<LodNode> Nodes : register(t4);
struct RegistryEntry {
    uint4 key;
    uint first,count,structuralFirst,structuralCount;
    uint nodeRoot,nodeEnd;
    uint2 padding;
    float4 rootRadius,rotation,scale;
};
struct CameraEye { float4 planes[6]; float4 positionFocal,motionNear; };
StructuredBuffer<RegistryEntry> Registry : register(t5);
StructuredBuffer<uint4> PriorRoutes : register(t6);
StructuredBuffer<uint> PriorFirst : register(t7);
StructuredBuffer<CameraEye> Cameras : register(t8);
struct TerritoryNode {
    float4 lo,hi;
    float4 error[2];
    uint parent,first,count,source;
};
struct TerritoryTree {float4 positionScale,rotation;uint2 identity;};
StructuredBuffer<TerritoryNode> Territory : register(t9);
StructuredBuffer<RegistryEntry> TerritorySources : register(t10);
StructuredBuffer<TerritoryTree> TerritoryTrees : register(t11);
StructuredBuffer<uint> TerritoryRoots : register(t12);
struct ActiveRoute {uint source,tree;float pixels;};
RWStructuredBuffer<uint> Scratch : register(u0);
RWStructuredBuffer<uint> HashTable : register(u1);
RWStructuredBuffer<uint> Output : register(u2);
RWStructuredBuffer<Instance> Prepared : register(u3);
RWStructuredBuffer<ActiveRoute> ActiveRoutes : register(u4);
RWStructuredBuffer<uint> DispatchArgs : register(u5);
cbuffer Settings : register(b0) {
    float ErrorPixels; uint OrdinaryCount,DispatchWidth,RouteCapacity,OutputWords;
    uint ScratchWords,PriorVariants,EyeCount;
    uint FamilyCount,RootCount,LevelMask,TerminalLevel;
    uint TerritoryExcluded;
};
static const uint Invalid=0xffffffffu;
static const uint TerritorySourceBit=0x80000000u;
static const uint HeaderWords=10u,RouteWords=4u,MaxDispatchWidth=65535u;
static const uint OutputUsed=0u,OutputRoutes=4u,OutputFailure=5u,OutputHashMask=6u;
static const uint VisitedHigh=7u,PrunedHigh=8u,Excluded=9u;
groupshared uint TriangleSums[64],ClusterSums[64];
groupshared uint Cursor,ActivePage,ParentLevel;
uint WordCount(uint count){return count/32u+uint(count%32u!=0);}
uint GroupCount64(uint count){return (count+63u)/64u;}
uint GroupIndex(uint3 group,uint count){return group.x+group.y*min(count,MaxDispatchWidth);}
// Soft culling: secondary rays retain a complete cut, but its error may
// grow outside the stereo frustum and the anticipatory guard band.
static const float IndirectErrorScale=2.0;
static const float AnticipationGuard=0.25; // normalized side-plane separation
static const float IndirectTransition=0.5;
float DemandError(Instance inst){return inst.errorPixels*inst.demandScale;}
float CameraDemand(CameraEye eye,float3 center,float3 extent,float radius,out bool visible){
    visible=true;
    float outside=0.0;
    for(uint j=0;j<6u;++j){
        const float3 n=eye.planes[j].xyz;
        const float nLength=length(n);
        const float support=dot(abs(n),extent)+radius*nLength;
        const float margin=dot(eye.planes[j],float4(center,1.0))+support;
        if(margin<0.0)visible=false;
        // Only lateral planes relax the budget. Sweep over the predicted translation.
        if(j<4u){
            const float sweptMargin=margin+max(0.0,-dot(n,eye.motionNear.xyz));
            outside=max(outside,max(0.0,-sweptMargin)/max(nLength,1.e-20));
        }
    }
    const float range=max(length(center-eye.positionFocal.xyz),eye.motionNear.w);
    const float t=saturate((outside/max(range,1.e-20)-AnticipationGuard)/IndirectTransition);
    return visible?1.0:lerp(1.0,IndirectErrorScale,t);
}
uint ChooseTerritory(TerritoryNode node,uint first,uint stop,out float remaining){
    float pixelScale=0.0,demandScale=IndirectErrorScale;
    const float3 center=(node.lo.xyz+node.hi.xyz)*0.5;
    const float3 extent=(node.hi.xyz-node.lo.xyz)*0.5;
    for(uint eye=0;eye<EyeCount;++eye){
        const CameraEye v=Cameras[eye];
        const float3 begin=v.positionFocal.xyz,end=begin+v.motionNear.xyz;
        const float3 separation=max(max(node.lo.xyz-max(begin,end),min(begin,end)-node.hi.xyz),0.0);
        // The swept AABB contains the eye path during the publication interval.
        const float depth=max(length(separation),v.motionNear.w);
        pixelScale=max(pixelScale,v.positionFocal.w/depth);
        bool visible;
        demandScale=min(demandScale,CameraDemand(v,center,extent,0.0,visible));
    }
    const float budget=ErrorPixels*demandScale;
    remaining=0.0;
    for(uint level=first;level<stop;++level){
        if((LevelMask&(1u<<level))==0u)continue;
        const float projected=level==TerminalLevel?0.0:node.error[level/4u][level%4u]*pixelScale;
        if(projected<=budget){
            remaining=budget-projected;
            return level;
        }
    }
    return Invalid;
}
void InvalidSelection(){InterlockedOr(Output[OutputFailure],1u);}
uint ReserveRoutes(uint count){
    uint first;
    InterlockedAdd(Output[OutputRoutes],count,first);
    if(first>RouteCapacity||count>RouteCapacity-first){InvalidSelection();return Invalid;}
    return first;
}
void StoreRoute(uint index,uint source,uint tree,float pixels){
    const ActiveRoute route={source,tree,pixels};
    ActiveRoutes[index-OrdinaryCount]=route;
}
[numthreads(64,1,1)]
void Mg2SelectTerritory(uint3 group:SV_GroupID,uint lane:SV_GroupIndex){
    const uint root=group.x+group.y*DispatchWidth;
    if(TerritoryExcluded!=0u||root>=RootCount)return;
    const uint index=TerritoryRoots[root];
    const TerritoryNode node=Territory[index];
    if(lane==0u){
        float pixels;
        ParentLevel=ChooseTerritory(node,0u,2u,pixels);
        Output[HeaderWords+index]=ParentLevel;
        if(ParentLevel!=Invalid){
            const uint first=ReserveRoutes(1u);
            if(first!=Invalid)StoreRoute(first,node.source+ParentLevel,Invalid,pixels);
        }
    }
    GroupMemoryBarrierWithGroupSync();
    for(uint local=lane;local<node.count;local+=64u){
        const uint childIndex=node.first+local;
        float pixels=0.0;
        const TerritoryNode child=Territory[childIndex];
        const uint level=ParentLevel==Invalid?ChooseTerritory(child,2u,8u,pixels):Invalid;
        Output[HeaderWords+childIndex]=level;
        if(ParentLevel!=Invalid)continue;
        if(level==Invalid){InvalidSelection();continue;}
        const uint source=level*2u;
        const bool bark=TerritorySources[source].count!=0u;
        const bool leaves=TerritorySources[source+1u].count!=0u;
        const uint first=ReserveRoutes(child.count*(uint(bark)+uint(leaves)));
        if(first==Invalid)continue;
        uint cursor=first;
        for(uint tree=child.first;tree<child.first+child.count;++tree){
            if(bark)StoreRoute(cursor++,source,tree,pixels);
            if(leaves)StoreRoute(cursor++,source+1u,tree,pixels);
        }
    }
}
// A21: every LOD consumer uses the same swept-eye distance over the
// existing publication prediction interval. A stationary eye reduces to
// the original point metric. The closest point may be inside the segment,
// not just at the predicted endpoint (e.g. when passing a tree).
float EyePathDistance(float3 center,Eye v){
    float3 delta=center-v.positionFocal.xyz;
    float3 motion=v.motionNear.xyz;
    float motion2=dot(motion,motion);
    float t=motion2>0.0?saturate(dot(delta,motion)/motion2):0.0;
    return length(delta-motion*t);
}
bool Refine(Page p,Instance inst){
    if(p.isRoot!=0)return true;
    for(uint eye=0;eye<inst.eyeCount;++eye){
        Eye v=inst.eyes[eye];
        float depth=max(v.motionNear.w,EyePathDistance(p.center,v)-p.radius);
        if(p.error>DemandError(inst)*depth/v.positionFocal.w)return true;
    }
    return false;
}
bool VisitNode(LodNode node,Instance inst){
    if(node.force!=0)return true;
    for(uint eye=0;eye<inst.eyeCount;++eye){
        Eye v=inst.eyes[eye];
        // The same swept metric as Refine is required for conservative
        // subtree pruning. Include the displacement magnitude in the
        // roundoff margin: delta-motion*t can cancel for a passing eye.
        float distance=EyePathDistance(node.center,v);
        float3 travel=abs(v.motionNear.xyz);
        float margin=1.e-5*(distance+node.radius+1.0+travel.x+travel.y+travel.z);
        float depth=max(v.motionNear.w,distance-node.radius-margin);
        if(node.error>=0.99999*DemandError(inst)*depth/v.positionFocal.w)return true;
    }
    return false;
}
float StructuralError(Page p,Instance inst){
    float error=0;
    for(uint eye=0;eye<inst.eyeCount;++eye){
        Eye v=inst.eyes[eye];
        float depth=max(v.motionNear.w,EyePathDistance(p.center,v)-p.radius);
        error=max(error,p.error*v.positionFocal.w/depth);
    }
    return error;
}
[numthreads(1,1,1)]
void Mg2SelectClear(){
    Output[1]=0;Output[2]=0;Output[3]=0;
    Output[VisitedHigh]=0;Output[PrunedHigh]=0;
    Output[OutputRoutes]=OrdinaryCount;
    Output[OutputFailure]=0;
    Output[Excluded]=TerritoryExcluded;
    Scratch[ScratchWords]=0;
}
void WriteDispatch(uint offset,uint groups){
    const uint width=min(groups,MaxDispatchWidth);
    DispatchArgs[offset]=width;
    DispatchArgs[offset+1u]=width==0u?0u:(groups+width-1u)/width;
    DispatchArgs[offset+2u]=1u;
}
[numthreads(1,1,1)]
void Mg2SelectDispatch(){
    const uint count=Output[OutputFailure]==0u?Output[OutputRoutes]:0u;
    Output[OutputUsed]=HeaderWords+FamilyCount+RouteWords*count;
    Output[OutputHashMask]=count==0u?0u:(1u<<(firstbithigh(count*2u-1u)+1u))-1u;
    WriteDispatch(0u,GroupCount64(count));
    WriteDispatch(3u,count);
}
uint PreviousCluster(uint4 key){
    if(PriorVariants==0)return Invalid;
    uint4 header=PriorRoutes[0];
    uint h=key.x*0x9e3779b1u^key.y*0x85ebca6bu^key.z*0xc2b2ae35u;
    h^=h>>16u;h*=0x7feb352du;h^=h>>15u;
    uint index=h&header.x;
    for(uint probe=0;probe<header.y;++probe){
        uint4 route=PriorRoutes[index+1u];
        if(route.z==Invalid)return Invalid;
        if(all(route.xyz==key.xyz)){
            uint variant=route.w&0x7fffffffu;
            return variant<PriorVariants?PriorFirst[variant]:Invalid;
        }
        index=(index+1u)&header.x;
    }
    return Invalid;
}
float3 RotateToLocal(float3 v,float4 rotation){
    float3 q=-rotation.xyz;
    return (rotation.w*rotation.w-dot(q,q))*v+2.0*q*dot(q,v)+2.0*rotation.w*cross(q,v);
}
[numthreads(64,1,1)]
void Mg2PrepareMain(uint3 group:SV_GroupID,uint lane:SV_GroupIndex){
    const uint count=Output[OutputRoutes];
    const uint index=GroupIndex(group,GroupCount64(count))*64u+lane;
    if(index>=count)return;
    const uint hashMask=Output[OutputHashMask];
    for(uint slot=index;slot<=hashMask;slot+=count)HashTable[slot]=0;
    const bool territorial=index>=OrdinaryCount;
    RegistryEntry r;
    float pixels=ErrorPixels;
    if(territorial){
        const ActiveRoute route=ActiveRoutes[index-OrdinaryCount];
        r=TerritorySources[route.source];
        pixels=route.pixels;
        if(route.tree!=Invalid){
            const TerritoryTree tree=TerritoryTrees[route.tree];
            r.key.xy=tree.identity+uint2(r.key.w,0u);
            r.key.y+=uint(r.key.x<tree.identity.x);
            r.rootRadius=float4(tree.positionScale.xyz,r.rootRadius.w*tree.positionScale.w);
            r.rotation=tree.rotation;
            r.scale.xyz=tree.positionScale.www;
        }
    }else r=Registry[index];
    Instance inst=(Instance)0;
    inst.first=r.first;inst.count=r.count;
    inst.structuralFirst=r.structuralFirst;inst.structuralCount=r.structuralCount;
    inst.nodeRoot=r.nodeRoot;inst.nodeEnd=r.nodeEnd;inst.eyeCount=EyeCount;
    uint words=3u+WordCount(r.count);
    uint waveWords=WaveActiveSum(words);
    uint prefix=WavePrefixSum(words);
    uint offset=0;
    if(WaveIsFirstLane())InterlockedAdd(Scratch[ScratchWords],waveWords,offset);
    inst.outputOffset=WaveReadLaneFirst(offset)+prefix;
    if(inst.outputOffset>ScratchWords||words>ScratchWords-inst.outputOffset||r.count==0u){
        InvalidSelection();return;
    }
    float3 scale=r.scale.xyz;
    float3 absScale=abs(scale);
    float lo=min(absScale.x,min(absScale.y,absScale.z));
    float hi=max(absScale.x,max(absScale.y,absScale.z));
    float demandScale=IndirectErrorScale;
    for(uint eye=0;eye<EyeCount;++eye){
        CameraEye c=Cameras[eye];
        bool visible;
        const float eyeScale=CameraDemand(c,r.rootRadius.xyz,0.0,r.rootRadius.w,visible);
        inst.visible|=uint(visible);
        demandScale=min(demandScale,eyeScale); // union of both eyes
        inst.eyes[eye].positionFocal=float4(RotateToLocal(c.positionFocal.xyz-r.rootRadius.xyz,r.rotation)/scale,c.positionFocal.w*hi/lo);
        inst.eyes[eye].motionNear=float4(RotateToLocal(c.motionNear.xyz,r.rotation)/scale,c.motionNear.w/lo);
    }
    inst.demandScale=territorial?1.0:demandScale;
    inst.errorPixels=pixels;
    // Keep the existing structural foliage policy; off-screen rays use
    // the ordinary DAG rather than newly opting into optical aggregation.
    inst.previousCluster=inst.visible!=0&&inst.structuralCount!=0?PreviousCluster(r.key):Invalid;
    Prepared[index]=inst;
}
[WaveSize(32)]
[numthreads(64,1,1)]
void Mg2SelectMain(uint3 group:SV_GroupID,uint lane:SV_GroupIndex){
    const uint count=Output[OutputRoutes];
    const uint index=GroupIndex(group,count);
    if(index>=count||Output[OutputFailure]!=0u)return;
    Instance inst=Instances[index];
    uint words=WordCount(inst.count);
    for(uint word=lane;word<words;word+=64u)Scratch[inst.outputOffset+3u+word]=0;
    if(lane==0)Cursor=inst.nodeRoot;
    DeviceMemoryBarrierWithGroupSync();
    GroupMemoryBarrierWithGroupSync();
    uint triangles=0,selected=0,visited=0,pruned=0;
    for(;;){
        if(lane==0){
            ActivePage=Invalid;
            while(Cursor<inst.nodeEnd){
                LodNode node=Nodes[Cursor];++visited;
                if(node.page!=Invalid){
                    Cursor=node.escape;
                    if(Refine(Pages[node.page],inst)){ActivePage=node.page;break;}
                }else if(VisitNode(node,inst)){
                    ++Cursor;
                }else{
                    Cursor=node.escape;++pruned;
                }
            }
        }
        GroupMemoryBarrierWithGroupSync();
        uint pageIndex=ActivePage;
        if(pageIndex==Invalid)break;
        Page page=Pages[pageIndex];
        // Groups are visited in spatial order. Membership is always emitted
        // in the original source order; a group is visited at most once.
        for(uint base=0;base<page.clusterCount;base+=64u){
            uint localIndex=base+lane;
            bool hit=false;
            if(localIndex<page.clusterCount){
                Cluster c=Clusters[page.firstCluster+localIndex];
                hit=true;
                if(c.refined!=Invalid)hit=!Refine(Pages[c.refined],inst);
                if(hit){triangles+=c.triangles;++selected;}
            }
            uint mask=WaveActiveBallot(hit).x;
            if(WaveIsFirstLane()&&mask!=0){
                uint sourceIndex=page.firstCluster-inst.first+localIndex;
                uint word=sourceIndex/32u,shift=sourceIndex%32u;
                uint ignored;
                InterlockedOr(Scratch[inst.outputOffset+3u+word],mask<<shift,ignored);
                if(shift!=0&&(mask>>(32u-shift))!=0)
                    InterlockedOr(Scratch[inst.outputOffset+4u+word],mask>>(32u-shift),ignored);
            }
        }
        GroupMemoryBarrierWithGroupSync();
    }
    TriangleSums[lane]=triangles;ClusterSums[lane]=selected;
    GroupMemoryBarrierWithGroupSync();
    for(uint stride=32u;stride>0;stride>>=1u){
        if(lane<stride){
            TriangleSums[lane]+=TriangleSums[lane+stride];
            ClusterSums[lane]+=ClusterSums[lane+stride];
        }
        GroupMemoryBarrierWithGroupSync();
    }
    if(lane==0){
        uint best=0;
        triangles=TriangleSums[0];selected=ClusterSums[0];
        if(inst.visible!=0){
            for(uint i=0;i<inst.structuralCount;++i){
                uint pIndex=Structural[inst.structuralFirst+i];
                Page p=Pages[pIndex];
                if(p.triangles>=triangles||p.clusterCount>selected)continue;
                bool retained=p.firstId==inst.previousCluster;
                float budget=inst.errorPixels*(p.opaque!=0?1.0:0.5)*(retained?1.0:0.8);
                if(StructuralError(p,inst)<=budget){
                    best=pIndex+1u;triangles=p.triangles;selected=p.clusterCount;
                }
            }
        }
        Scratch[inst.outputOffset]=best;
        Scratch[inst.outputOffset+1u]=visited;Scratch[inst.outputOffset+2u]=pruned;
    }
}
uint Mix(uint h,uint value){
    h=(h^value)*0x01000193u;
    return h^(h>>13u);
}
bool SameCut(Instance a,Instance b,uint structural,uint words){
    if(a.first!=b.first||a.count!=b.count||Scratch[b.outputOffset]!=structural)return false;
    if(structural!=0)return true;
    for(uint w=0;w<words;++w)
        if(Scratch[a.outputOffset+3u+w]!=Scratch[b.outputOffset+3u+w])return false;
    return true;
}
void AddStat(uint low,uint high,uint value){
    uint previous;
    InterlockedAdd(Output[low],value,previous);
    if(value>0xffffffffu-previous)InterlockedAdd(Output[high],1u);
}
[WaveSize(32)]
[numthreads(64,1,1)]
void Mg2SelectCompact(uint3 group:SV_GroupID,uint lane:SV_GroupIndex){
    const uint count=Output[OutputRoutes];
    const uint index=GroupIndex(group,GroupCount64(count))*64u+lane;
    if(Output[OutputFailure]!=0u)return;
    const bool valid=index<count;
    uint visited=0,pruned=0;
    if(valid){
        uint off=Instances[index].outputOffset;
        visited=Scratch[off+1u];pruned=Scratch[off+2u];
    }
    visited=WaveActiveSum(visited);pruned=WaveActiveSum(pruned);
    if(WaveIsFirstLane()){
        AddStat(2u,VisitedHigh,visited);
        AddStat(3u,PrunedHigh,pruned);
    }
    if(!valid)return;
    const uint routeOffset=HeaderWords+FamilyCount+RouteWords*index;
    if(index<OrdinaryCount){
        Output[routeOffset]=index;
        Output[routeOffset+1u]=Invalid;
    }else{
        const ActiveRoute route=ActiveRoutes[index-OrdinaryCount];
        Output[routeOffset]=route.source|TerritorySourceBit;
        Output[routeOffset+1u]=route.tree;
    }
    Instance inst=Instances[index];
    uint structural=Scratch[inst.outputOffset],words=WordCount(inst.count);
    uint h=Mix(Mix(Mix(0x811c9dc5u,inst.first),inst.count),structural);
    uint selected=0;
    if(structural==0){
        for(uint w=0;w<words;++w){
            uint bits=Scratch[inst.outputOffset+3u+w];
            h=Mix(h,bits);selected+=countbits(bits);
        }
    }
    const uint hashMask=Output[OutputHashMask];
    uint slot=h&hashMask;
    // No producer lock or spin on an unfinished payload: every candidate
    // mask is complete from the previous dispatch. Equality is exact, not
    // inferred from a hash; collisions probe other slots.
    for(uint probe=0u;probe<=hashMask;++probe){
        uint old;
        InterlockedCompareExchange(HashTable[slot],0u,index+1u,old);
        if(old==0){
            Output[routeOffset+2u]=index;
            uint payload=structural!=0?0u:min(words,selected);
            uint offset;
            InterlockedAdd(Output[OutputUsed],2u+payload,offset);
            if(offset>OutputWords||2u+payload>OutputWords-offset){InvalidSelection();return;}
            InterlockedAdd(Output[1],1u);
            Output[routeOffset+3u]=offset;Output[offset]=structural;
            if(structural!=0){Output[offset+1u]=0;return;}
            if(selected<=words){
                Output[offset+1u]=selected;uint cursor=offset+2u;
                for(uint w=0;w<words;++w){
                    uint bits=Scratch[inst.outputOffset+3u+w];
                    while(bits!=0){
                        Output[cursor++]=w*32u+uint(firstbitlow(bits));bits&=bits-1u;
                    }
                }
            }else{
                Output[offset+1u]=0x80000000u|words;
                for(uint w=0;w<words;++w)Output[offset+2u+w]=Scratch[inst.outputOffset+3u+w];
            }
            return;
        }
        uint rep=old-1u;
        if(SameCut(inst,Instances[rep],structural,words)){
            Output[routeOffset+2u]=rep;return;
        }
        slot=(slot+1u)&hashMask;
    }
    InvalidSelection();
}
