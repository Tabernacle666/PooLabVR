// CUDA preselection only. The winning word is always scored and quantized by the laboratory.
// N=224=7*32: one warp per radix-7 output, then a 32 point butterfly in each warp.
using C = float2;
__device__ __forceinline__ C product(C a,C b) {
    return make_float2(a.x*b.x-a.y*b.y, a.y*b.x+a.x*b.y);
}
__device__ __forceinline__ C inverse(C in, const C* roots) {
    __shared__ C v[224];
    int j=threadIdx.x, lane=j%32, t=j/32;
    v[j]=in;
    __syncthreads();
    int r=__brev((unsigned)lane)>>27;
    C a=make_float2(0,0);
    #pragma unroll
    for(int k=0;k<7;k++){
        C b=product(v[r+k*32],roots[32*((k*t)%7)]);
        a.x+=b.x; a.y+=b.y;
    }
    a=product(a,roots[r*t]);
    #pragma unroll
    for(int s=1;s<32;s*=2){
        C b=make_float2(__shfl_xor_sync(0xffffffff,a.x,s),__shfl_xor_sync(0xffffffff,a.y,s));
        C p=product((lane&s)?a:b,roots[(lane%(2*s))*(112/s)]);
        C q=(lane&s)?b:a;
        a=make_float2(q.x+p.x,q.y+p.y);
    }
    // Frequency t+7*lane. The radix-7 twiddle and DIT both use positive phase.
    return a;
}
extern "C" __global__ void columns(const C* bank,const C* signal,const C* roots,C* tmp) {
    int x=blockIdx.x,k=blockIdx.y,j=threadIdx.x;
    C f=product(bank[(k*113+x)*224+j],signal[x*224+j]);
    C a=inverse(f,roots);
    int y=j/32+7*(j%32);
    if(y<144)tmp[(k*113+x)*144+y]=a;
}
extern "C" __global__ void rows(const C* tmp,const float* norm,const C* roots,unsigned* maxima) {
    int y=blockIdx.x,k=blockIdx.y,j=threadIdx.x;
    C a=tmp[(k*113+(j>112?224-j:j))*144+y];
    if(j>112)a.y=-a.y;
    if(j==0||j==112)a.y=0;
    C b=inverse(a,roots);
    int x=j/32+7*(j%32);
    float u=x<144?fabsf(b.x*(1.f/(224*224))*norm[(k*144+y)*144+x]):0.f;
    if(!isfinite(u))u=__int_as_float(0x7f800000);
    #pragma unroll
    for(int d=16;d;d/=2)u=fmaxf(u,__shfl_down_sync(0xffffffff,u,d));
    if(!(j%32))atomicMax(maxima+k/16,__float_as_uint(u));
}
