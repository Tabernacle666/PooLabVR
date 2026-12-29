// One 224-point inverse per warp. All lanes participate, including the
// padded edge warps. No global temporary for the radix-7 or radix-32 stages.
using C = float2;
__device__ __forceinline__ C product(C a,C b) {
    return make_float2(a.x*b.x-a.y*b.y, a.y*b.x+a.x*b.y);
}
__device__ __forceinline__ C add(C a,C b) {return make_float2(a.x+b.x,a.y+b.y);}
__device__ __forceinline__ C sub(C a,C b) {return make_float2(a.x-b.x,a.y-b.y);}
__device__ __forceinline__ C butterfly(C a,int lane,const C *roots){
    #pragma unroll
    for(int s=1;s<32;s*=2){
        C b=make_float2(__shfl_xor_sync(0xffffffff,a.x,s),__shfl_xor_sync(0xffffffff,a.y,s));
        C p=product((lane&s)?a:b,roots[(lane%(2*s))*(112/s)]);
        a=add((lane&s)?b:a,p);
    }
    return a;
}
__device__ __forceinline__ void inverse(C *v,int lane,const C *roots) {
    const int r=__brev((unsigned)lane)>>27;
    #pragma unroll
    for(int j=0;j<7;j++)
        v[j]=make_float2(__shfl_sync(0xffffffff,v[j].x,r),__shfl_sync(0xffffffff,v[j].y,r));
    C even[3],odd[3];
    #pragma unroll
    for(int j=0;j<3;j++){
        even[j]=add(v[j+1],v[6-j]);
        odd[j]=sub(v[j+1],v[6-j]);
    }
    C dc=v[0];
    v[0]=butterfly(add(add(dc,even[0]),add(even[1],even[2])),lane,roots);
    #pragma unroll
    for(int t=1;t<=3;t++){
        C a=dc,b=make_float2(0,0);
        #pragma unroll
        for(int j=0;j<3;j++){
            C w=roots[32*(((j+1)*t)%7)];
            a.x+=w.x*even[j].x; a.y+=w.x*even[j].y;
            b.x-=w.y*odd[j].y; b.y+=w.y*odd[j].x;
        }
        v[t]=butterfly(product(add(a,b),roots[r*t]),lane,roots);
        v[7-t]=butterfly(product(sub(a,b),roots[r*(7-t)]),lane,roots);
    }
}
extern "C" __global__ void columns(const C* bank,const C* signal,const C* roots,C* tmp) {
    // Eight adjacent columns share a transposition tile. The second inverse
    // reads contiguous rows, not a 144-element stride across the whole bank.
    __shared__ C tile[8][145];
    int warp=threadIdx.x/32,lane=threadIdx.x%32,k=blockIdx.y;
    int base=blockIdx.x*8,x=base+warp;
    if(x<113){
        C v[7];
        #pragma unroll
        for(int j=0;j<7;j++){
            int i=x*224+32*j+lane;
            v[j]=product(bank[k*113*224+i],signal[i]);
        }
        inverse(v,lane,roots);
        #pragma unroll
        for(int t=0;t<7;t++)if(7*lane+t<144)tile[warp][7*lane+t]=v[t];
    }
    __syncthreads();
    int col=threadIdx.x%8;
    if(base+col<113)
        for(int y=threadIdx.x/8;y<144;y+=32)tmp[(k*144+y)*113+base+col]=tile[col][y];
}
extern "C" __global__ void rows(const C* tmp,const float* norm,const C* roots,unsigned* maxima) {
    int lane=threadIdx.x%32,k=blockIdx.y,y=blockIdx.x*8+threadIdx.x/32;
    C v[7];
    #pragma unroll
    for(int t=0;t<7;t++){
        int j=t*32+lane;
        C a=tmp[(k*144+y)*113+(j>112?224-j:j)];
        if(j>112)a.y=-a.y;
        if(j==0||j==112)a.y=0;
        v[t]=a;
    }
    inverse(v,lane,roots);
    float u=0;
    #pragma unroll
    for(int t=0;t<7;t++)if(lane*7+t<144){
        // Norms are packed in radix-7 output order by the host.
        int p=t*20+(t<4?t:4)+lane;
        float a=fabsf(v[t].x*(1.f/(224*224))*norm[(k*144+y)*144+p]);
        u=isfinite(a)?fmaxf(u,a):__int_as_float(0x7f800000);
    }
    #pragma unroll
    for(int d=16;d;d/=2)u=fmaxf(u,__shfl_down_sync(0xffffffff,u,d));
    if(!lane)atomicMax(maxima+k,__float_as_uint(u));
}
