#include "common.hlsli"

// Each wave consumes one ordered candidate stream for a pair of XR views,
// or the single light projection shared by all receivers. No density samples.
[WaveSize(32)]
[numthreads(32,1,1)]
void SmokeVisibilityMain(uint3 group:SV_GroupID){
    StructuredBuffer<uint> pages=ResourceDescriptorHeap[smokeInfo.y];
    RWStructuredBuffer<uint> masks=ResourceDescriptorHeap[smokeInfo.w];
    uint lane=WaveGetLaneIndex();
    uint job=group.x+group.y*65535u;
    if(job>=smokeJobs.y)return;
    uint key=pages[smokeJobs.x+job*2u],i=pages[smokeJobs.x+job*2u+1u];
    uint family=key/(128u*128u+16u*16u),t=key%(128u*128u+16u*16u);
    uint page=3u*key,count=pages[page+1u];
    uint views=smokeLayout.y,bins=smokeLayout.z;
    uint start=min(family*2u,views),eyes=start+1u<views?2u:1u;
    uint dest=pages[page+2u]+(i/32u)*eyes*2u*bins;
    bool wide=t>=128u*128u;
    uint side=wide?16u:128u,tile=wide?t-128u*128u:t;
    uint2 origin=uint2(tile%side,tile/side)*bins;
    uint id=pages[pages[page]+min(i+lane,count-1u)];
    [loop]for(uint e=0u;e<eyes;++e){
        uint p=smokeLayout.w+2u*((start+e)*smokeLayout.x+id);
        uint lo=pages[p],hi=pages[p+1u];
        bool valid=i+lane<count&&lo!=0xffffffffu&&((lo>>31u)==uint(wide));
        uint2 lower=uint2(lo&65535u,(lo>>16u)&32767u);
        uint2 upper=uint2(hi&65535u,hi>>16u);
        uint result=0;
        // Keep all lanes active through the ballots, including padding.
        [loop]for(uint b=0u;b<bins;++b){
            uint2 pos=origin+b;
            uint mx=WaveActiveBallot(valid&&lower.x<=pos.x&&pos.x<=upper.x).x;
            uint my=WaveActiveBallot(valid&&lower.y<=pos.y&&pos.y<=upper.y).x;
            if(lane==b)result=mx;
            if(lane==b+bins)result=my;
        }
        if(lane<2u*bins)masks[dest+lane]=result;
        dest+=2u*bins;
    }
}
