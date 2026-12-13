// Preserve the previous complete GPU cut on an admission miss. The CPU
// never reads the selection or waits to decide which data is published.
ByteAddressBuffer PriorRoutes:register(t0);
ByteAddressBuffer PriorRanges:register(t1);
ByteAddressBuffer PriorMeshlets:register(t2);
ByteAddressBuffer PriorBounds:register(t3);
ByteAddressBuffer PriorBoxes:register(t4);
ByteAddressBuffer PriorIndices:register(t5);
ByteAddressBuffer PriorFirst:register(t6);
ByteAddressBuffer PriorAddresses:register(t7);
ByteAddressBuffer Status:register(t8);
RWByteAddressBuffer Routes:register(u0);
RWByteAddressBuffer Ranges:register(u1);
RWByteAddressBuffer Meshlets:register(u2);
RWByteAddressBuffer Bounds:register(u3);
RWByteAddressBuffer Boxes:register(u4);
RWByteAddressBuffer Indices:register(u5);
RWByteAddressBuffer First:register(u6);
RWByteAddressBuffer Addresses:register(u7);
RWByteAddressBuffer Shape:register(u8);
cbuffer Config:register(b0){uint4 words0,words1;};
[numthreads(1,1,1)]
void Mg2FallbackShape(){
    uint n=0;
    if(Status.Load(5*4)!=0){
        n=max(max(max(words0.x,words0.y),max(words0.z,words0.w)),
              max(max(words1.x,words1.y),max(words1.z,words1.w)));
    }
    uint groups=(n+63u)/64u;
    Shape.Store3(0,uint3(min(groups,65535u),(groups+65534u)/65535u,1));
}
[numthreads(64,1,1)]
void Mg2FallbackCopy(uint3 tid:SV_DispatchThreadID){
    uint i=tid.x+tid.y*65535u*64u,offset=i*4u;
    if(i<words0.x)Routes.Store(offset,PriorRoutes.Load(offset));
    if(i<words0.y)Ranges.Store(offset,PriorRanges.Load(offset));
    if(i<words0.z)Meshlets.Store(offset,PriorMeshlets.Load(offset));
    if(i<words0.w)Bounds.Store(offset,PriorBounds.Load(offset));
    if(i<words1.x)Boxes.Store(offset,PriorBoxes.Load(offset));
    if(i<words1.y)Indices.Store(offset,PriorIndices.Load(offset));
    if(i<words1.z)First.Store(offset,PriorFirst.Load(offset));
    if(i<words1.w)Addresses.Store(offset,PriorAddresses.Load(offset));
}
