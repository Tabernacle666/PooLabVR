RWByteAddressBuffer ledger:register(u0);
[numthreads(256,1,1)]
void ClearLedger(uint3 id:SV_DispatchThreadID){
    if(id.x<2097153u)ledger.Store4(id.x*16,0);
}
