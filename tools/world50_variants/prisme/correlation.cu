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
// Gather reads each 32-value segment in bit-reversed lane order. This
// removes 14 warp exchanges without touching the arithmetic or table.
template<bool gather=false>
__device__ __forceinline__ void inverse(C *v,int lane,const C *roots) {
    const int r=__brev((unsigned)lane)>>27;
    if constexpr(!gather){
        #pragma unroll
        for(int j=0;j<7;j++)
            v[j]=make_float2(__shfl_sync(0xffffffff,v[j].x,r),__shfl_sync(0xffffffff,v[j].y,r));
    }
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

// One independent laboratory pursuit per grid. Buffers in Plan are owned
// by the worker's CUDA context and remain valid across graph replays.
using U=unsigned;
constexpr int N=144,G=N*N,K=1296,Groups=K/16,Lin=9,Rows=581;
constexpr U O=G*65536u,B=O+48683u*8192u,D=B+720u*G*104u,E=D+576u*G*80u;
struct Rect {int y,x,h,w,off;};
struct Layout {int first,n,base;};
struct Peak {float v; int pos;};
struct Choice {double gain; U word;};
struct Candidate {double gate,gain; U word; int valid;};
struct State {int step,lo,hi,done,left,right;};
struct Span {int lo,hi;};
struct Plan {
    const C *roots,*bank;
    const float *norm;
    const double *shapes,*linear,*amp;
    const Rect *rect;
    const Layout *layouts;
    const short *src;
    U *words;
    State *state;
    double *r,*middle;
    C *horizontal,*signal,*tmp;
    Peak *peaks;
    Candidate *picks;
    int *failure;
    const Span *spans;
    Choice *finalists;
    U *saved; // incumbent and metrics live only during an independent pass
    const int *extent;
    double *metrics,*cost;
    int *edits;
};
static_assert(sizeof(Plan)==26*8 && sizeof(State)==24 && sizeof(Choice)==16);
static_assert(sizeof(Candidate)==24 && sizeof(Rect)==20);
__device__ __forceinline__ int smaller(int a,int b){return a<b?a:b;}
__device__ __forceinline__ int larger(int a,int b){return a>b?a:b;}
__device__ __forceinline__ bool wins(Choice a,Choice b){
    return a.gain>b.gain || (a.gain==b.gain && a.word>b.word);
}
__device__ __forceinline__ bool higher(double a,int i,double b,int j){
    return fabs(a)>fabs(b) || (fabs(a)==fabs(b) && i<j);
}
__device__ __forceinline__ int kindIndex(U w){
    return w<D?int((w-B)/(G*104u)):720+int((w-D)/(G*80u));
}
__device__ __forceinline__ int centre(U w){
    return w<D?int((w-B)/104u%G):int((w-D)/80u%G);
}
__device__ __forceinline__ int family(const Plan& p,U w){
    if(w<O)return 0;
    int i=8,j=(w-O)/8192;
    while(i>1 && j<p.layouts[i].base)--i;
    return i;
}
__device__ __forceinline__ U wave(int j,double sample){
    // Binary16 round-to-nearest-even from double, without an intermediate float.
    double x=fabs(sample/N);
    int e=0;
    if(x>=0x1p-14){frexp(x,&e);e+=14;}
    U q=U((e?e-1:0)*1024)+U(nearbyint(ldexp(x,e?25-e:24)));
    return (U(j)<<16)|(signbit(sample)?32768u:0u)|q;
}
__device__ __forceinline__ U bell(int j,double sample){
    U q=U(nearbyint(4095.*sqrt(fabs(sample)/262144.)));
    return O+U(j)*8192u+(sample<0?4096u:0u)+(q>4095?4095:q);
}
__device__ __forceinline__ U line(int k,int pos,double sample){
    bool arc=k>=720;
    int halfCount=arc?40:52;
    int q=int(nearbyint((arc?4.:5.)*(log2(fmax(2.,fabs(sample)))-1.)));
    return (arc?D:B)+U((k-(arc?720:0))*G+pos)*U(halfCount*2)
           +smaller(q,halfCount-1)+(sample<0?halfCount:0);
}
__device__ __forceinline__ double amplitude(const Plan& p,U w){
    if(w==E)return 0;
    if(w>=D)return p.amp[8192+104+(w-D)%80];
    if(w>=B)return p.amp[8192+(w-B)%104];
    if(w>=O)return p.amp[w&8191u];
    int e=(w>>10)&31;
    return (w&32768?-144.:144.)*ldexp(double((w&1023)+(e?1024:0)),e?e-25:-24);
}
struct Atom {Rect box; int u,v; double a;};
__device__ __forceinline__ Atom atom(const Plan& p,U w){
    if(w>=E)return {{0,0,0,0,0},-1,-1,0.};
    if(w>=B){
        Rect b=p.rect[kindIndex(w)];
        int j=centre(w);
        b.y+=j/N;b.x+=j%N;
        return {b,-1,-1,amplitude(p,w)};
    }
    Layout l=p.layouts[family(p,w)];
    int j=w<O?int(w>>16):int((w-O)/8192)-l.base;
    return {{0,0,N,N,0},(l.first+j/l.n)*N,(l.first+j%l.n)*N,amplitude(p,w)};
}
__device__ __forceinline__ double value(const Plan& p,const Atom& a,int i){
    int y=i/N,x=i%N;
    if(a.u>=0)return p.linear[a.u+y]*p.linear[a.v+x];
    Rect b=a.box;
    y-=b.y;x-=b.x;
    return U(y)<U(b.h)&&U(x)<U(b.w)?p.shapes[b.off+y*b.w+x]:0.;
}
__device__ __forceinline__ double dotWarp(double v){
    #pragma unroll
    for(int s=16;s;s/=2)v+=__shfl_down_sync(0xffffffff,v,s);
    return v;
}
// All block reductions use 256 threads. The second barrier protects repeated calls.
__device__ __forceinline__ double sumBlock(double v){
    __shared__ double partial[8];
    int j=threadIdx.x;
    v=dotWarp(v);
    if(!(j%32))partial[j/32]=v;
    __syncthreads();
    v=dotWarp(j<8?partial[j]:0.);
    __syncthreads();
    return v;
}
extern "C" __global__ void startGrids(const Plan *plan,int count){
    const Plan& p=*plan;
    int b=blockIdx.x,j=threadIdx.x;
    if(b>=count){if(!j)p.state[b]={0,0,0,1,0,0};return;}
    double z=0;
    for(int i=j;i<G;i+=256)z+=p.src[b*G+i];
    double total=sumBlock(z);
    __shared__ float mean;
    if(!j){
        mean=float(total/G);
        p.words[b*81]=__float_as_uint(mean);
        p.state[b]={0,0,N,0,0,N};
        p.failure[b]=0;
    }
    if(j<80)p.words[b*81+j+1]=E;
    __syncthreads();
    for(int i=j;i<G;i+=256)p.r[b*G+i]=double(p.src[b*G+i])-mean;
}
// Forward real FFT via conjugation. A local edit leaves all other row spectra valid.
extern "C" __global__ void forwardX(const Plan *plan){
    const Plan& p=*plan;
    int b=blockIdx.y,y=blockIdx.x*8+threadIdx.x/32,lane=threadIdx.x%32;
    State s=p.state[b];
    if(s.done||y<s.lo||y>=s.hi)return;
    C v[7];
    #pragma unroll
    for(int j=0;j<7;j++){
        int x=32*j+lane;
        v[j]=make_float2(x<N?float(p.r[(b*N+y)*N+x]):0.f,0.f);
    }
    inverse(v,lane,p.roots);
    #pragma unroll
    for(int j=0;j<7;j++){
        int x=7*lane+j;
        if(x<113)p.horizontal[(b*113+x)*N+y]=v[j];
    }
}
extern "C" __global__ void forwardY(const Plan *plan){
    const Plan& p=*plan;
    int b=blockIdx.y,x=blockIdx.x*8+threadIdx.x/32,lane=threadIdx.x%32;
    if(p.state[b].done||x>=113)return;
    C v[7];
    #pragma unroll
    for(int j=0;j<7;j++){
        int y=32*j+lane;
        v[j]=y<N?p.horizontal[(b*113+x)*N+y]:make_float2(0,0);
    }
    inverse(v,lane,p.roots);
    #pragma unroll
    for(int j=0;j<7;j++){
        int y=7*lane+j;
        p.signal[(b*113+x)*224+y]=make_float2(v[j].x,-v[j].y);
    }
}
// Use idle batch slots for more cohorts. Each (grid,shape) has disjoint scratch.
// A response centred at y reads rows [y+box.y,y+box.y+box.h).
__device__ __forceinline__ void dirty(State s,Rect box,int& lo,int& hi){
    lo=larger(0,s.lo-box.y-box.h+1);
    hi=smaller(N,s.hi-box.y);
}
template<bool gather>
__device__ __forceinline__ void columnsWarp(const Plan *plan,int group){
    const Plan& p=*plan;
    __shared__ C tile[8][145];
    int b=blockIdx.y,k=group*16+blockIdx.z,warp=threadIdx.x/32,lane=threadIdx.x%32;
    State s=p.state[b];
    if(s.done)return;
    int lo,hi;
    dirty(s,p.rect[k],lo,hi);
    int base=blockIdx.x*8,x=base+warp;
    if(x<113){
        C v[7];
        #pragma unroll
        for(int j=0;j<7;j++){
            int i=x*224+32*j+(gather?int(__brev((unsigned)lane)>>27):lane);
            v[j]=product(p.bank[k*113*224+i],p.signal[b*113*224+i]);
        }
        inverse<gather>(v,lane,p.roots);
        #pragma unroll
        for(int t=0;t<7;t++)if(7*lane+t<N)tile[warp][7*lane+t]=v[t];
    }
    __syncthreads();
    int col=threadIdx.x%8;
    if(base+col<113)
        for(int y=lo+threadIdx.x/8;y<hi;y+=32)
            p.tmp[((b*gridDim.z+blockIdx.z)*N+y)*113+base+col]=tile[col][y];
}
extern "C" __global__ void columns(const Plan *p,int group){columnsWarp<false>(p,group);}
extern "C" __global__ void columnsGather(const Plan *p,int group){columnsWarp<true>(p,group);}
// Keep the P4 7 x 32 factorization, coefficient bits and evaluation order.
// Split at the permutation instead of shuffling 224 complex samples through
// five warp butterflies. Each thread finishes one independent 32-point FFT.
// The original warp path stays available for verification and selection.
__device__ __forceinline__ void radixSeven(C *v,int r,const C *roots){
    C even[3],odd[3];
    #pragma unroll
    for(int j=0;j<3;j++){
        even[j]=add(v[j+1],v[6-j]);
        odd[j]=sub(v[j+1],v[6-j]);
    }
    C dc=v[0];
    v[0]=add(add(dc,even[0]),add(even[1],even[2]));
    #pragma unroll
    for(int t=1;t<=3;t++){
        C a=dc,b=make_float2(0,0);
        #pragma unroll
        for(int j=0;j<3;j++){
            C w=roots[32*(((j+1)*t)%7)];
            a.x+=w.x*even[j].x; a.y+=w.x*even[j].y;
            b.x-=w.y*odd[j].y; b.y+=w.y*odd[j].x;
        }
        v[t]=product(add(a,b),roots[r*t]);
        v[7-t]=product(sub(a,b),roots[r*(7-t)]);
    }
}

// Match NVRTC's P4 product even when a multiply becomes a common
// subexpression across both arms of the butterfly.
__device__ __forceinline__ C rotateP4(C z,C w){
    return make_float2(__fsub_rn(__fmul_rn(z.x,w.x),__fmul_rn(z.y,w.y)),
                       __fmaf_rn(z.y,w.x,__fmul_rn(z.x,w.y)));
}
template<int span>
__device__ __forceinline__ void stage32(C *v,const C *roots){
    #pragma unroll
    for(int base=0;base<32;base+=2*span){
        #pragma unroll
        for(int j=0;j<span;j++){
            const int i=j*(112/span);
            C a=v[base+j],b=v[base+j+span],t=rotateP4(b,roots[i]);
            v[base+j]=add(a,t);
            // At the axes the original table contains small nonzero
            // sine/cosine values. Never replace those by mathematical zero.
            v[base+j+span]=(i==0||i==56)?add(a,rotateP4(b,roots[i+112])):sub(a,t);
        }
    }
}
__device__ __forceinline__ void firstFour(C *v,const C* src,const C* roots){
    #pragma unroll
    for(int i=0;i<32;i++)v[i]=src[__brev((unsigned)i)>>27];
    stage32<1>(v,roots);
    stage32<2>(v,roots);
    stage32<4>(v,roots);
    stage32<8>(v,roots);
}

__device__ __forceinline__ void finishColumn(const C* src,const C* roots,
                                             C *out,int digit,int lo,int hi){
    C v[32];
    firstFour(v,src,roots);
    // Output y and y+112 share a product. No consumer reads y>=144
    // or a clean row. Do not compute or store such outputs.
    #pragma unroll
    for(int j=0;j<16;j++){
        int y=7*j+digit;
        bool low=y>=lo&&y<hi, high=y+112>=lo&&y+112<hi;
        if(!low&&!high)continue;
        C a=v[j],b=v[j+16],t=rotateP4(b,roots[7*j]);
        if(low)out[113*y]=add(a,t);
        if(high)out[113*(y+112)]=(j==0||j==8)?
            add(a,rotateP4(b,roots[7*j+112])):sub(a,t);
    }
}
extern "C" __global__ void columnsLocal(const Plan *plan,int group){
    const Plan& p=*plan;
    // Pad by one complex number to transpose without shared bank conflicts.
    __shared__ C tile[7][8][33];
    int b=blockIdx.y,k=group*16+blockIdx.z,tid=threadIdx.x;
    State s=p.state[b];
    if(s.done)return;
    int lo,hi;
    dirty(s,p.rect[k],lo,hi);
    int base=blockIdx.x*8,r=tid%32;
    #pragma unroll 1
    for(int col=tid/32;col<8;col+=blockDim.x/32){
        int x=base+col;
        if(x>=113)break;
        C v[7];
        #pragma unroll
        for(int j=0;j<7;j++){
            int i=x*224+32*j+r;
            v[j]=product(p.bank[k*113*224+i],p.signal[b*113*224+i]);
        }
        radixSeven(v,r,p.roots);
        #pragma unroll
        for(int j=0;j<7;j++)tile[j][col][r]=v[j];
    }
    __syncthreads();
    int digit=tid/8,col=tid%8,x=base+col;
    if(digit>=7||x>=113)return;
    C* out=p.tmp+((b*gridDim.z+blockIdx.z)*N)*113+x;
    finishColumn(tile[digit][col],p.roots,out,digit,lo,hi);
}

// Same split for the second axis. Only the real part of the final
// butterfly feeds the norm. Keep the original first-x tie rule.
__device__ __forceinline__ void offer(Peak& best,float a,int x,int *fail){
    if(!isfinite(a))atomicExch(fail,1);
    if(fabsf(a)>fabsf(best.v)||(fabsf(a)==fabsf(best.v)&&x<best.pos))best={a,x};
}
__device__ __forceinline__ float realPart(C z,C w){
    return __fsub_rn(__fmul_rn(z.x,w.x),__fmul_rn(z.y,w.y));
}
__device__ __forceinline__ Peak finishRow(const C *src,const C *roots,
                                         const float *weight,int digit,int *fail){
    C v[32];
    firstFour(v,src,roots);
    Peak best={0.f,N};
    #pragma unroll
    for(int j=0;j<16;j++){
        int x=7*j+digit;
        C a=v[j],b=v[j+16];
        float t=realPart(b,roots[7*j]);
        offer(best,(a.x+t)*(1.f/(224*224))*weight[j],x,fail);
        if(x+112<N){
            float h=j==0?a.x+realPart(b,roots[112]):a.x-t;
            offer(best,h*(1.f/(224*224))*weight[j+16],x+112,fail);
        }
    }
    return best;
}
extern "C" __global__ void rowsLocal(const Plan *plan,int group){
    const Plan& p=*plan;
    __shared__ C tile[8][7][33];
    __shared__ float weights[8][7][21];
    __shared__ Peak peaks[7][8];
    int b=blockIdx.y,k=group*16+blockIdx.z,tid=threadIdx.x;
    State s=p.state[b];
    if(s.done)return;
    int lo,hi;
    dirty(s,p.rect[k],lo,hi);
    int base=lo+blockIdx.x*8,r=tid%32;
    if(base>=hi)return;
    #pragma unroll 1
    for(int row=tid/32;row<8;row+=blockDim.x/32){
        int y=base+row;
        if(y>=hi)break;
        C v[7];
        #pragma unroll
        for(int t=0;t<7;t++){
            int j=t*32+r;
            C a=p.tmp[((b*gridDim.z+blockIdx.z)*N+y)*113+(j>112?224-j:j)];
            if(j>112)a.y=-a.y;
            if(j==0||j==112)a.y=0;
            v[t]=a;
        }
        radixSeven(v,r,p.roots);
        #pragma unroll
        for(int j=0;j<7;j++){
            tile[row][j][r]=v[j];
            if(7*r+j<N)weights[row][j][r]=p.norm[(k*N+y)*N+j*20+smaller(j,4)+r];
        }
    }
    __syncthreads();
    int digit=tid%7,row=tid/7;
    if(row<8&&base+row<hi)
        peaks[digit][row]=finishRow(tile[row][digit],p.roots,weights[row][digit],digit,p.failure+b);
    __syncthreads();
    if(tid<8&&base+tid<hi){
        Peak best=peaks[0][tid];
        #pragma unroll
        for(int j=1;j<7;j++){
            Peak a=peaks[j][tid];
            offer(best,a.v,a.pos,p.failure+b);
        }
        int y=base+tid;
        p.peaks[(b*K+k)*N+y]={best.v,y*N+best.pos};
    }
}
template<bool gather>
__device__ __forceinline__ void rowsWarp(const Plan *plan,int group){
    const Plan& p=*plan;
    int b=blockIdx.y,k=group*16+blockIdx.z,lane=threadIdx.x%32;
    State s=p.state[b];
    if(s.done)return;
    int lo,hi;
    dirty(s,p.rect[k],lo,hi);
    int y=lo+blockIdx.x*8+threadIdx.x/32;
    if(y>=hi)return;
    C v[7];
    #pragma unroll
    for(int t=0;t<7;t++){
        int j=t*32+(gather?int(__brev((unsigned)lane)>>27):lane);
        C a=p.tmp[((b*gridDim.z+blockIdx.z)*N+y)*113+(j>112?224-j:j)];
        if(j>112)a.y=-a.y;
        if(j==0||j==112)a.y=0;
        v[t]=a;
    }
    inverse<gather>(v,lane,p.roots);
    float best=0;
    int xbest=N;
    #pragma unroll
    for(int t=0;t<7;t++)if(lane*7+t<N){
        int x=lane*7+t,ix=t*20+smaller(t,4)+lane;
        float v0=v[t].x*(1.f/(224*224))*p.norm[(k*N+y)*N+ix];
        if(!isfinite(v0))atomicExch(p.failure+b,1);
        if(fabsf(v0)>fabsf(best) || (fabsf(v0)==fabsf(best)&&x<xbest)){best=v0;xbest=x;}
    }
    #pragma unroll
    for(int d=16;d;d/=2){
        float v0=__shfl_down_sync(0xffffffff,best,d);
        int x=__shfl_down_sync(0xffffffff,xbest,d);
        if(fabsf(v0)>fabsf(best)||(fabsf(v0)==fabsf(best)&&x<xbest)){best=v0;xbest=x;}
    }
    if(!lane)p.peaks[(b*K+k)*N+y]={best,y*N+xbest};
}
extern "C" __global__ void rows(const Plan *p,int group){rowsWarp<false>(p,group);}
extern "C" __global__ void rowsGather(const Plan *p,int group){rowsWarp<true>(p,group);}
// First pass retains the full FP64 dot, in ascending sample order. A changed
// rectangle affects (F @ r)[y,x] only for a touched x and intersecting F[y].
// In pass two the x condition becomes intersection with F[x]. Step zero
// covers the full grid, including after slot reuse. No stale interval may
// survive a change to either of its inputs.
__device__ __forceinline__ bool intersects(int lo,int hi,Span span){
    return lo<span.hi && hi>span.lo;
}
// Enclose the result of the original double dot, NOT just the float dot.
// Two round-to-nearest input casts and <= N FMAs give gamma_(N+2) for
// both float sums, relative to sum |a_i b_i|. The FP64 reference has
// smaller error. For k=N+2, k*u < 1/4, so 2*gamma_k/(1-gamma_k) <= 4*k*u.
// Each F coefficient is <= 1. Inputs come from int16 grids and the bounded
// 80-word alphabet. Even treating subnormal casts as FLT_MIN absolute
// errors, the accumulated floor below covers both sums and the reference.
// Round interval endpoints outwards. Ambiguous positions always use FP64.
__device__ __forceinline__ C enclosure(float sum,float mag){
    constexpr float k=N+2, u=0x1p-24f;
    if(!isfinite(sum)||!isfinite(mag))return make_float2(0.f,__int_as_float(0x7f800000));
    float err=__fmaf_ru(4*k*u,mag,4*k*0x1p-126f);
    return make_float2(__fsub_rd(fabsf(sum),err),__fadd_ru(fabsf(sum),err));
}
extern "C" __global__ void separated(const Plan* plan,int second){
    const Plan& p=*plan;
    int b=blockIdx.y/9,d=blockIdx.z+(gridDim.z==8),ty=blockIdx.y%9,tx=blockIdx.x;
    Layout l=p.layouts[d];
    int y0=ty*16,x0=tx*16;
    State s=p.state[b];
    if(s.done||y0>=l.n||(second&&x0>=l.n))return;
    Span fy=p.spans[9*d+ty],fx=second?p.spans[9*d+tx]:Span{x0,x0+16};
    if(!intersects(s.lo,s.hi,fy)||!intersects(s.left,s.right,fx))return;
    int i=threadIdx.x/16,j=threadIdx.x%16,y=y0+i,x=x0+j;
    double *scratch=p.middle+b*Rows*N*2;
    if(!second){
        __shared__ double a[16][17],v[16][17];
        double result=0.;
        for(int t=fy.lo;t<fy.hi;t+=16){
            a[i][j]=y<l.n?p.linear[(l.first+y)*N+t+j]:0.;
            v[i][j]=p.r[(b*N+t+i)*N+x];
            __syncthreads();
            #pragma unroll
            for(int k=0;k<16;k++)result=__fma_rn(a[i][k],v[k][j],result);
            __syncthreads();
        }
        if(y<l.n)scratch[(l.first+y)*N+x]=result;
    }else{
        __shared__ float a[16][17],v[16][17];
        float sum=0.f,mag=0.f;
        for(int t=fx.lo;t<fx.hi;t+=16){
            a[i][j]=y<l.n?__double2float_rn(scratch[(l.first+y)*N+t+j]):0.f;
            v[i][j]=x0+i<l.n?__double2float_rn(p.linear[(l.first+x0+i)*N+t+j]):0.f;
            __syncthreads();
            #pragma unroll
            for(int k=0;k<16;k++){
                sum=__fmaf_rn(a[i][k],v[j][k],sum);
                mag=__fmaf_rn(fabsf(a[i][k]),fabsf(v[j][k]),mag);
            }
            __syncthreads();
        }
        if(y<l.n&&x<l.n)
            reinterpret_cast<C*>(scratch+Rows*N)[(l.first+y)*N+x]=enclosure(sum,mag);
    }
}
__device__ __forceinline__ void maxBlock(double& v,int& pos){
    __shared__ double values[8];
    __shared__ int index[8];
    int j=threadIdx.x;
    #pragma unroll
    for(int t=0;t<2;t++){
        #pragma unroll
        for(int d=16;d;d/=2){
            double f=__shfl_down_sync(0xffffffff,v,d);
            int i=__shfl_down_sync(0xffffffff,pos,d);
            if(higher(f,i,v,pos)){v=f;pos=i;}
        }
        if(!t){
            if(!(j%32)){values[j/32]=v;index[j/32]=pos;}
            __syncthreads();
            v=j<8?values[j]:0.;
            pos=j<8?index[j]:0x7fffffff;
        }
    }
}
__device__ __forceinline__ double score(const Plan& p,const double *r,U w){
    Atom a=atom(p,w);
    Rect box=a.box;
    double gain=0;
    for(int i=threadIdx.x;i<box.h*box.w;i+=256){
        int y=box.y+i/box.w,x=box.x+i%box.w;
        if(U(x)<N&&U(y)<N){
            int z=y*N+x;
            double q=value(p,a,z)*a.a;
            gain+=q*(2.*r[z]-q);
        }
    }
    return sumBlock(gain);
}
extern "C" __global__ void candidates(const Plan *plan,int first){
    const Plan& p=*plan;
    int b=blockIdx.y,d=blockIdx.x+first,j=threadIdx.x;
    if(p.state[b].done)return;
    int pos=0x7fffffff;
    double v=0;
    U w=E;
    if(d<Lin){
        Layout l=p.layouts[d];
        const double *scratch=p.middle+b*Rows*N*2;
        const C *bounds=reinterpret_cast<const C*>(scratch+Rows*N)+l.first*N;
        float lo=0.f;
        for(int i=j;i<l.n*l.n;i+=256)
            lo=fmaxf(lo,bounds[(i/l.n)*N+i%l.n].x);
        __shared__ float limit;
        double q=lo;
        int ignored=j;
        maxBlock(q,ignored);
        if(!j)limit=float(q);
        __syncthreads();
        for(int i=j;i<l.n*l.n;i+=256){
            int y=i/l.n,x=i%l.n;
            if(bounds[y*N+x].y<limit)continue; // strict: keep all possible ties
            const double *a=scratch+(l.first+y)*N;
            const double *f=p.linear+(l.first+x)*N;
            Span fx=p.spans[9*d+x/16];
            double exact=0.;
            #pragma unroll 4
            for(int k=fx.lo;k<fx.hi;k++)exact=__fma_rn(a[k],f[k],exact);
            if(higher(exact,i,v,pos)){v=exact;pos=i;}
        }
        maxBlock(v,pos);
        if(!j)w=d?bell(l.base+pos,v):wave(pos,v);
    }else{
        int k0=(d-Lin)*16;
        for(int i=j;i<16*N;i+=256){
            Peak peak=p.peaks[(b*K+k0)*N+i];
            int at=(i/N)*G+peak.pos;
            if(higher(peak.v,at,v,pos)){v=peak.v;pos=at;}
        }
        maxBlock(v,pos);
        if(!j){
            int k=k0+pos/G,x=pos%N,y=(pos%G)/N,t=x%7;
            int ix=t*20+smaller(t,4)+x/7;
            w=line(k,pos%G,float(v)*p.norm[(k*N+y)*N+ix]);
        }
    }
    if(!j){
        Candidate& c=p.picks[b*(Lin+Groups)+d];
        State s=p.state[b];
        if(!isfinite(v)||w>=E){atomicExch(p.failure+b,2);c={0.,0.,E,0};return;}
        // A score depends only on the quantized word and the residual under
        // its footprint. A skipped group must never revive an invalid score.
        bool keep=false;
        if(s.step&&w>=B&&c.valid&&c.word==w){
            Rect r=atom(p,w).box;
            keep=r.y>=s.hi||r.y+r.h<=s.lo||r.x>=s.right||r.x+r.w<=s.left;
        }
        c={v*v,keep?c.gain:0.,w,int(keep)};
    }
}
// Walk the laboratory gates in their original order. A group's squared
// peak is the exact eligibility test in essai.choose. It is not a bound
// against a different family's winner. Skip BEFORE evaluating the score.
extern "C" __global__ void finalists(const Plan *plan){
    const Plan& p=*plan;
    int b=blockIdx.y,f=gridDim.x==1?1:blockIdx.x;
    if(p.state[b].done)return;
    Candidate *row=p.picks+b*(Lin+Groups);
    int first=f<2?f:(f==2?Lin:Lin+45);
    if(f==1)for(int d=2;d<Lin;d++)if(row[d].gate>row[first].gate)first=d;
    int end=f<2?first+1:(f==2?Lin+45:Lin+Groups);
    Choice best={0.,E};
    // Only lane zero owns the running winner and cache writes. All threads
    // take exactly the same path into sumBlock, including after a cache hit.
    __shared__ U word;
    for(int d=first;d<end;d++){
        Candidate& c=row[d];
        if(!threadIdx.x){
            word=E;
            if(f<2||c.gate>best.gain){
                Choice hit={c.gain,c.word};
                if(!c.valid)word=c.word;
                else if(f<2||wins(hit,best))best=hit;
            }
        }
        __syncthreads();
        U w=word;
        __syncthreads();
        if(w==E)continue;
        double gain=score(p,p.r+b*G,w);
        if(!threadIdx.x){
            if(!isfinite(gain))atomicExch(p.failure+b,2);
            c.gain=gain;c.valid=1;
            Choice hit={gain,w};
            if(f<2||wins(hit,best))best=hit;
        }
    }
    if(!threadIdx.x)p.finalists[b*4+f]=best;
}
extern "C" __global__ void commitWord(const Plan *plan,int onlyBell){
    const Plan& p=*plan;
    int b=blockIdx.x,j=threadIdx.x;
    __shared__ U w;
    // Read the flag once per block before thread zero changes it.
    if(!j){
        State& s=p.state[b];
        w=E;
        if(!s.done){
            Choice c=p.finalists[b*4+onlyBell];
            for(int f=1;f<(onlyBell?1:4);f++){
                Choice q=p.finalists[b*4+f];
                if(wins(q,c))c=q;
            }
            if(c.gain>0&&c.word<E){
                w=c.word;
                p.words[b*81+1+s.step++]=w;
                Rect box=atom(p,w).box;
                s.lo=larger(0,box.y);s.hi=smaller(N,box.y+box.h);
                s.left=larger(0,box.x);s.right=smaller(N,box.x+box.w);
            }else s.done=1;
        }
    }
    __syncthreads();
    if(w==E)return;
    Atom a=atom(p,w);
    for(int i=j;i<G;i+=256){
        double delta=__dmul_rn(value(p,a,i),a.a);
        p.r[b*G+i]-=delta;
    }
}
// Reproduce r = source - decode(words), with the lab's sum in stream order.
extern "C" __global__ void residual(const Plan* plan){
    const Plan& p=*plan;
    int b=blockIdx.y,i=blockIdx.x*256+threadIdx.x;
    if(!p.state[b].step)return;
    __shared__ Atom basis[80];
    if(threadIdx.x<80)basis[threadIdx.x]=atom(p,p.words[b*81+1+threadIdx.x]);
    __syncthreads();
    double z=__uint_as_float(p.words[b*81]);
    for(int j=0;j<p.state[b].step;j++)z+=__dmul_rn(value(p,basis[j],i),basis[j].a);
    p.r[b*G+i]=double(p.src[b*G+i])-z;
}
// Coordinate descent. Each warp tests one neighbouring instruction, without
// changing the family. Centre, angle, profile and length follow ajuste.py.
__device__ __forceinline__ U neighbour(const Plan& p,U w,int j){
    if(w<O)return j==0?w:E;
    int dy=j/3-1,dx=j%3-1;
    if(w<B){
        if(j>=9)return E;
        Layout l=p.layouts[family(p,w)];
        int id=int((w-O)/8192)-l.base;
        int y=id/l.n+dy,x=id%l.n+dx;
        if(U(y)>=U(l.n)||U(x)>=U(l.n))return E;
        return O+U(l.base+y*l.n+x)*8192u;
    }
    int k=kindIndex(w),z=centre(w);
    int span=k>=720?192:144,first=k>=720?720:0,last=k>=720?1296:720;
    if(j<9){
        int y=z/N+dy,x=z%N+dx;
        if(U(y)>=N||U(x)>=N)return E;
        z=y*N+x;
    }else if(j<11){
        int a=j==9?-1:1;
        if(U(k%16+a)>=16)return E;
        k+=a;
    }else if(j<11+span/16){
        k=first+((k-first)/span)*span+k%16+16*(j-11);
    }else{
        if(j>=13+span/16)return E;
        k+=(j==11+span/16)?-span:span;
        if(k<first||k>=last)return E;
    }
    return (first?D:B)+U((k-first)*G+z)*U(first?80:104);
}
__device__ __forceinline__ U requant(const Plan& p,U w,double m,double h){
    if(w<O)return wave(w>>16,m);
    if(w<B)return bell((w-O)/8192,m);
    return line(kindIndex(w),centre(w),m/h);
}
extern "C" __global__ void adjust(const Plan *plan,int at){
    const Plan& p=*plan;
    int b=blockIdx.x,j=threadIdx.x,lane=j%32,warp=j/32;
    if(at>=p.state[b].step)return;
    U *word=p.words+81*b+1+at;
    double *r=p.r+b*G,*rem=p.middle+b*G;
    __shared__ U old,newWord;
    __shared__ Choice options[25];
    if(!j)old=*word;
    __syncthreads();
    if(old==E)return;
    Atom a=atom(p,old);
    double initial=0;
    for(int i=j;i<G;i+=256){
        double q=__dmul_rn(value(p,a,i),a.a);
        rem[i]=r[i]+q;
        initial+=q*(2.*rem[i]-q);
    }
    initial=sumBlock(initial);
    int count=old<O?1:(old<B?9:(old<D?22:25));
    for(int t=warp;t<count;t+=8){
        U v=neighbour(p,old,t);
        if(v==E){
            if(!lane)options[t]={0.,E};
            continue;
        }
        Atom u=atom(p,v);
        Rect box=u.box;
        double m=0.,h=0.;
        for(int i=lane;i<box.h*box.w;i+=32){
            int y=box.y+i/box.w,x=box.x+i%box.w;
            if(U(y)<N&&U(x)<N){
                int z=y*N+x;
                double f=value(p,u,z);
                m+=rem[z]*f;
                if(v>=B)h+=f*f;
            }
        }
        m=dotWarp(m);h=dotWarp(h);
        if(!lane){
            U code=requant(p,v,m,h);
            double alpha=amplitude(p,code);
            options[t]={alpha*(2.*m-alpha*(v<B?1.:h)),code};
        }
    }
    __syncthreads();
    if(!j){
        Choice best={initial,old};
        for(int t=0;t<count;t++)
            if(options[t].word!=E&&(old<O||wins(options[t],best)))best=options[t];
        newWord=best.word;
    }
    __syncthreads();
    if(newWord==old)return;
    Atom u=atom(p,newWord);
    double before=0.,after=0.;
    for(int i=j;i<G;i+=256){
        double z=rem[i]-__dmul_rn(value(p,u,i),u.a);
        before+=r[i]*r[i];
        after+=z*z;
        rem[i]=z;
    }
    before=sumBlock(before);after=sumBlock(after);
    __shared__ int accept;
    if(!j){
        if(!isfinite(after)||!isfinite(before))p.failure[b]=3;
        accept=after<before;
        if(accept){*word=newWord;p.edits[b]=1;}
    }
    __syncthreads();
    if(accept)for(int i=j;i<G;i+=256)r[i]=rem[i];
}

// P4 storage. At World50 resolution a degree holds at most 16 x 16 R4
// packets. One CTA owns the entire dictionary. The key used for Huffman
// selection is (frequency, node ID), including ties between leaves and nodes.
using Byte=unsigned char;
struct PackPlan {const U* raw;Byte* data;U* size;};
struct Tree {
    U weight[511],bits[511],length[511],children[255];
    U root,header;
};
__device__ void put(Byte* dst,U value,int n){
    for(int i=0;i<n;++i)dst[i]=Byte(value>>(8*i));
}
__device__ U takeMin(Tree& t,U end){
    U best=~0u;
    for(U i=0;i<end;++i)if(t.weight[i]){
        U key=(t.weight[i]<<9)|i;
        if(key<best)best=key;
    }
    if(best!=~0u)t.weight[best&511]=0;
    return best;
}
__device__ void makeTree(Tree& t){
    U end=256;
    for(;;){
        U a=takeMin(t,end),b=takeMin(t,end);
        if(b==~0u){t.root=a==~0u?0:a&511;break;}
        t.children[end-256]=(a&511)|((b&511)<<16);
        t.weight[end++]=(a>>9)+(b>>9);
    }
    t.header=2+4*(end-256);
    t.length[t.root]=t.bits[t.root]=0;
    for(int node=int(end)-1;node>=256;--node){
        U pair=t.children[node-256],a=pair&511,b=pair>>16;
        // Even a Fibonacci histogram of 256*80 symbols fits a 32-bit path.
        t.length[a]=t.length[b]=t.length[node]+1;
        t.bits[a]=t.bits[node];
        t.bits[b]=t.bits[node]|(1u<<t.length[node]);
    }
}
extern "C" __global__ void packDegree(const PackPlan* plan,int count){
    __shared__ Tree tree;
    __shared__ U owner[256],size[256],offset[256],total;
    const int id=threadIdx.x;
    const U* raw=plan->raw;
    Byte* dst=plan->data;
    tree.weight[id]=0;
    __syncthreads();
    const U* p=raw+(id<count?81*id:0);
    int n=80;
    if(id<count){
        while(n&&p[n]==E)--n;
        int match=id;
        for(int j=0;j<id;++j){
            int k=0;
            while(k<=80&&p[k]==raw[j*81+k])++k;
            if(k==81){match=j;break;}
        }
        owner[id]=match;
        if(match==id)for(int i=1;i<=n;++i)atomicAdd(&tree.weight[p[i]>>24],1u);
    }
    __syncthreads();
    if(!id)makeTree(tree);
    __syncthreads();
    if(id<count){
        U bits=0;
        for(int i=1;i<=n;++i)bits+=tree.length[p[i]>>24];
        size[id]=owner[id]==U(id)?4+3*n+(bits+7)/8:0;
    }
    __syncthreads();
    if(!id){
        U at=count*4+tree.header;
        for(int j=0;j<count;++j){
            offset[j]=owner[j]==U(j)?at:offset[owner[j]];
            at+=size[j];
        }
        total=(owner[0]==0&&size[0]==4&&at==U(count*4)+tree.header+4)?4:
              (at>=324u*count?324u*count:at);
        *plan->size=total;
    }
    __syncthreads();
    if(total==4){if(!id)put(dst,p[0],4);return;}
    if(total==324u*count){
        for(int i=id;i<81*count;i+=256)put(dst+4*i,raw[i],4);
        return;
    }
    if(!id)put(dst+4*count,tree.root,2);
    if(4*id+2<int(tree.header))put(dst+4*count+2+4*id,tree.children[id],4);
    if(id>=count)return;
    put(dst+4*id,offset[id]|(U(n)<<24),4);
    if(owner[id]!=U(id))return;
    Byte* out=dst+offset[id];
    put(out,p[0],4);
    Byte* tail=out+4+3*n;
    unsigned long long pending=0;
    U bits=0;
    for(int i=1;i<=n;++i){
        put(out+4+3*(i-1),p[i],3);
        U v=p[i]>>24;
        pending|=(static_cast<unsigned long long>(tree.bits[v])<<bits);
        bits+=tree.length[v];
        while(bits>=8){*tail++=Byte(pending);pending>>=8;bits-=8;}
    }
    if(bits)*tail=Byte(pending);
}

// Startup only. The separable passes are idle, so their scratch can hold
// the first grid's 16 column tiles and 16 sets of peak values + positions.
// Compare the bits, including signed zeros, before permitting either path.
extern "C" __global__ void checkFFT(const Plan *plan,int slot){
    const Plan& p=*plan;
    constexpr int cols=16*N*113, size=cols+16*N;
    int i=blockIdx.x*blockDim.x+threadIdx.x;
    if(i>=size)return;
    using Bits=unsigned long long;
    int group=slot/3,variant=slot%3;
    Bits* ref=reinterpret_cast<Bits*>(p.middle);
    Bits* actual=i<cols?reinterpret_cast<Bits*>(p.tmp)+i:
        reinterpret_cast<Bits*>(p.peaks+group*16*N)+(i-cols);
    Bits value=*actual;
    // A missing store must not pass by inheriting the preceding FFT.
    *actual=~Bits(0);
    if(!variant)ref[i]=value;
    else if(value!=ref[i])atomicOr(p.failure,(i<cols?2:4)<<(2*(variant-1)));
}

// Progressive passes. Work on the original padded lattice, but compare decoded
// packets only over real samples, so a duplicated border cannot decide a win.
__device__ __forceinline__ bool nativePixel(const Plan& p,int b,int i){
    return i%N<p.extent[b*2] && i/N<p.extent[b*2+1];
}
extern "C" __global__ void loadSaved(const Plan* plan,int fallback){
    const Plan& p=*plan;
    int b=blockIdx.x,j=threadIdx.x;
    if(j<81)p.words[81*b+j]=p.saved[81*b+j];
    if(!j){
        bool won=fallback && p.metrics[4*b+2]<p.metrics[4*b];
        p.state[b]={80,0,N,int(won),0,N};
        p.edits[b]=0;
    }
}
// mode 0 initializes from the incumbent. 1 requires both errors to go down.
// 2 is the untouched laboratory challenger, ordered by MAE then squared error.
// 3 records the best of the coordinate sweeps, retiring fixed points.
extern "C" __global__ void assess(const Plan* plan,int mode){
    const Plan& p=*plan;
    int b=blockIdx.x,j=threadIdx.x;
    if(mode==3 && !p.state[b].step)return;
    double l1=0.,l2=0.;
    for(int i=j;i<G;i+=256)if(nativePixel(p,b,i)){
        double d=p.r[b*G+i];
        l1+=fabs(d);l2+=d*d;
    }
    l1=sumBlock(l1);
    __syncthreads();
    l2=sumBlock(l2);
    __shared__ int keep;
    if(!j){
        double *m=p.metrics+4*b;
        if(!isfinite(l1)||!isfinite(l2))p.failure[b]=4;
        if(!mode){m[0]=m[2]=l1;m[1]=m[3]=l2;keep=0;}
        else{
            keep=mode==2?(l1<m[2]||(l1==m[2]&&l2<m[3])):(l1<m[2]&&l2<m[3]);
            if(keep){m[2]=l1;m[3]=l2;}
        }
        if(mode==3 && !p.edits[b])p.state[b].step=0;
        p.edits[b]=0;
    }
    __syncthreads();
    if(keep && j<81)p.saved[81*b+j]=p.words[81*b+j];
}
// Cost of freeing each word, evaluated once for the current spectrum.
extern "C" __global__ void removalCost(const Plan* plan){
    const Plan& p=*plan;
    int b=blockIdx.y,j=blockIdx.x;
    Atom a=atom(p,p.words[b*81+j+1]);
    double delta=0.;
    for(int i=threadIdx.x;i<G;i+=256)if(nativePixel(p,b,i)){
        double old=p.r[b*G+i];
        delta+=fabs(old+__dmul_rn(value(p,a,i),a.a))-fabs(old);
    }
    delta=sumBlock(delta);
    if(!threadIdx.x)p.cost[b*80+j]=delta;
}
// For a bell-only repair, add back one word and search the eight scales.
// All scales must see this residual. No cached results from another packet.
extern "C" __global__ void removeBellSlot(const Plan* plan,int at){
    const Plan& p=*plan;
    int b=blockIdx.y,i=blockIdx.x*256+threadIdx.x;
    if(p.state[b].done)return;
    Atom a=atom(p,p.words[b*81+1+at]);
    p.r[b*G+i]+=__dmul_rn(value(p,a,i),a.a);
}
// A line/arc scan contributes one peak per group of 16 orientations. Consume
// them in descending correlation order, refitting amplitudes against the
// updated residual. A rejected offer does not consume the available slot.
extern "C" __global__ void exchangeWord(const Plan* plan,int arg){
    const Plan& p=*plan;
    int b=blockIdx.x,j=threadIdx.x;
    if(p.state[b].done)return;
    bool bellOnly=arg>=0;
    __shared__ U candidate,old;
    __shared__ int at,accept;
    if(!j){
        if(bellOnly){
            at=arg;
            candidate=p.finalists[b*4+1].word;
        }else{
            int begin=arg==-1?Lin:Lin+45,stop=arg==-1?Lin+45:Lin+Groups;
            Candidate* row=p.picks+b*(Lin+Groups);
            int hit=begin;
            for(int k=begin+1;k<stop;k++)if(row[k].gate>row[hit].gate)hit=k;
            candidate=row[hit].word;
            row[hit].gate=-1.;
            at=0;
            for(int i=1;i<80;i++)if(p.cost[b*80+i]<p.cost[b*80+at])at=i;
        }
        old=p.words[81*b+1+at];
    }
    __syncthreads();
    double* r=p.r+b*G;
    double* scratch=p.middle+b*G;
    Atom a=atom(p,old),v=atom(p,candidate);
    if(!bellOnly){
        double dot=0.,norm=0.;
        for(int i=j;i<G;i+=256){
            double f=value(p,v,i);
            double u=r[i]+__dmul_rn(value(p,a,i),a.a);
            dot+=u*f;norm+=f*f;
        }
        dot=sumBlock(dot);
        __syncthreads();
        norm=sumBlock(norm);
        if(!j)candidate=norm>0.?requant(p,candidate,dot,norm):E;
        __syncthreads();
        v=atom(p,candidate);
    }
    double l1=0.,l2=0.;
    for(int i=j;i<G;i+=256){
        double q=__dmul_rn(value(p,a,i),a.a);
        double prev=bellOnly?r[i]-q:r[i];
        double next=(bellOnly?r[i]:r[i]+q)-__dmul_rn(value(p,v,i),v.a);
        scratch[i]=next;
        if(bellOnly)r[i]=prev;
        if(nativePixel(p,b,i)){
            l1+=fabs(next)-fabs(prev);
            l2+=next*next-prev*prev;
        }
    }
    l1=sumBlock(l1);
    __syncthreads();
    l2=sumBlock(l2);
    if(!j){
        accept=candidate<E&&l1<0.&&l2<0.;
        if(accept){
            p.words[b*81+1+at]=candidate;
            if(!bellOnly)p.cost[b*80+at]=__longlong_as_double(0x7ff0000000000000LL);
        }
    }
    __syncthreads();
    if(accept)for(int i=j;i<G;i+=256)r[i]=scratch[i];
}
