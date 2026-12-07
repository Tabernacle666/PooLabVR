// HLSL port of Vulkan forest_clas_allocate.comp at 7e27b9e3.
// GPU best-fit from actual NVAPI result sizes; never move a live CLAS.
StructuredBuffer<uint> sizes:register(t0);
StructuredBuffer<uint4> work:register(t1);
RWStructuredBuffer<uint64_t> addresses:register(u0);
RWStructuredBuffer<uint> arena:register(u1); // used,failure,highWater,reserved; then uint2 ranges
RWStructuredBuffer<uint2> gaps:register(u2);
cbuffer AllocParams:register(b0){uint offset,count,unitBytes,capacity,groups,mode,baseLow,baseHigh;};
uint Units(uint bytes){return bytes/unitBytes+uint(bytes%unitBytes!=0);}
uint2 Range(uint i){return uint2(arena[4+2*i],arena[5+2*i]);}
void SetRange(uint i,uint2 value){arena[4+2*i]=value.x;arena[5+2*i]=value.y;}
void ReleaseGroup(uint id){
    uint2 prior=Range(id);
    if(!prior.y){InterlockedOr(arena[1],1);return;}
    SetRange(id,0);InterlockedAdd(arena[0],0u-prior.y);
}
void FindGap(uint id){
    uint start=0;
    if(id!=0){
        uint2 r=Range(id-1);
        if(!r.y){gaps[id]=uint2(capacity,capacity);return;}
        start=r.x+r.y;InterlockedMax(arena[2],start);
    }
    uint end=capacity;
    for(uint i=0;i<groups;++i){uint2 r=Range(i);if(r.y&&r.x>=start)end=min(end,r.x);}
    gaps[id]=uint2(start,end);
}
void AllocateGroup(uint4 item){
    uint id=item.x,first=item.y,n=item.z;
    if(Range(id).y){InterlockedOr(arena[1],2);return;}
    uint needed=0;
    for(uint j=0;j<n;++j){
        uint u=Units(sizes[first+j]);
        if(u==0||u>capacity-needed){InterlockedOr(arena[1],4);return;}
        needed+=u;
    }
    if(!needed){InterlockedOr(arena[1],4);return;}
    for(uint attempt=0;attempt<=count;++attempt){
        uint best=0xffffffffu,bestStart=0,bestSize=0xffffffffu;
        for(uint i=0;i<=groups;++i){
            uint begin;InterlockedAdd(gaps[i].x,0,begin);
            uint end=gaps[i].y,available=end>=begin?end-begin:0;
            if(available>=needed&&(best==0xffffffffu||available<bestSize)){best=i;bestStart=begin;bestSize=available;}
        }
        if(best==0xffffffffu)break;
        uint prior;InterlockedCompareExchange(gaps[best].x,bestStart,bestStart+needed,prior);
        if(prior!=bestStart)continue;
        SetRange(id,uint2(bestStart,needed));
        InterlockedAdd(arena[0],needed);InterlockedMax(arena[2],bestStart+needed);
        uint64_t address=uint64_t(baseLow)|(uint64_t(baseHigh)<<32);
        for(uint j=0;j<n;++j){
            addresses[first+j]=address+uint64_t(bestStart)*uint64_t(unitBytes);
            bestStart+=Units(sizes[first+j]);
        }
        return;
    }
    InterlockedOr(arena[1],8);
}
[numthreads(128,1,1)]
void ForestClasAllocate(uint3 tid:SV_DispatchThreadID){
    uint id=tid.x;if(id>=count)return;
    if(mode==0)ReleaseGroup(work[offset+id].x);
    else if(mode==1)FindGap(id);
    else if(mode==2)AllocateGroup(work[offset+id]);
    else if(mode==3&&id==0)arena[2]=0;
}
