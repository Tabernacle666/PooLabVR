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

// One independent laboratory pursuit per grid. Buffers in Plan are owned
// by the worker's CUDA context and remain valid across graph replays.
using U=unsigned;
constexpr int N=144,G=N*N,K=1296,Groups=K/16,Lin=9,Rows=581;
constexpr U O=G*65536u,B=O+48683u*8192u,D=B+720u*G*104u,E=D+576u*G*80u;
struct Rect {int y,x,h,w,off;};
struct Layout {int first,n,base;};
struct Peak {float v; int pos;};
struct Choice {double gain; U word;};
struct Candidate {double gate,gain; U word;};
struct State {int step,lo,hi,done;};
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
};
static_assert(sizeof(Plan)==19*8);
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
    if(b>=count){if(!j)p.state[b]={0,0,0,1};return;}
    double z=0;
    for(int i=j;i<G;i+=256)z+=p.src[b*G+i];
    double total=sumBlock(z);
    __shared__ float mean;
    if(!j){
        mean=float(total/G);
        p.words[b*81]=__float_as_uint(mean);
        p.state[b]={0,0,N,0};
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
// One 16-orientation cohort in scratch at a time, reused across all grids.
// A response centred at y reads rows [y+box.y,y+box.y+box.h).
__device__ __forceinline__ void dirty(State s,Rect box,int& lo,int& hi){
    lo=larger(0,s.lo-box.y-box.h+1);
    hi=smaller(N,s.hi-box.y);
}
extern "C" __global__ void columns(const Plan *plan,int group){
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
            int i=x*224+32*j+lane;
            v[j]=product(p.bank[k*113*224+i],p.signal[b*113*224+i]);
        }
        inverse(v,lane,p.roots);
        #pragma unroll
        for(int t=0;t<7;t++)if(7*lane+t<N)tile[warp][7*lane+t]=v[t];
    }
    __syncthreads();
    int col=threadIdx.x%8;
    if(base+col<113)
        for(int y=lo+threadIdx.x/8;y<hi;y+=32)
            p.tmp[((b*16+blockIdx.z)*N+y)*113+base+col]=tile[col][y];
}
extern "C" __global__ void rows(const Plan *plan,int group){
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
        int j=t*32+lane;
        C a=p.tmp[((b*16+blockIdx.z)*N+y)*113+(j>112?224-j:j)];
        if(j>112)a.y=-a.y;
        if(j==0||j==112)a.y=0;
        v[t]=a;
    }
    inverse(v,lane,p.roots);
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
// Separable DCT and all eight Gaussian banks. Both products use the original
// double precision basis. The second multiply reads the transpose in shared memory.
extern "C" __global__ void separated(const Plan* plan,int second){
    const Plan& p=*plan;
    int b=blockIdx.y/9,d=blockIdx.z;
    Layout l=p.layouts[d];
    int y0=(blockIdx.y%9)*16,x0=blockIdx.x*16;
    if(p.state[b].done||y0>=l.n||(second&&x0>=l.n))return;
    int i=threadIdx.x/16,j=threadIdx.x%16,y=y0+i,x=x0+j;
    __shared__ double a[16][17],v[16][17];
    double result=0;
    double *scratch=p.middle+b*Rows*N*2;
    for(int t=0;t<N;t+=16){
        // Pass 1: F @ r. Pass 2: (F @ r) @ F.T. Swapping these two
        // operands transposes the winning centre/frequency in the bitstream.
        const double* left=second?scratch:p.linear;
        a[i][j]=y<l.n?left[(l.first+y)*N+t+j]:0.;
        if(second)v[i][j]=x0+i<l.n?p.linear[(l.first+x0+i)*N+t+j]:0.;
        else v[i][j]=p.r[(b*N+t+i)*N+x];
        __syncthreads();
        #pragma unroll
        for(int k=0;k<16;k++)result+=a[i][k]*(second?v[j][k]:v[k][j]);
        __syncthreads();
    }
    if(y<l.n && (!second||x<l.n))
        scratch[second*Rows*N+(l.first+y)*N+x]=result;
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
extern "C" __global__ void candidates(const Plan *plan){
    const Plan& p=*plan;
    int b=blockIdx.y,d=blockIdx.x,j=threadIdx.x;
    if(p.state[b].done)return;
    __shared__ U w;
    int pos=0x7fffffff;
    double v=0;
    if(d<Lin){
        Layout l=p.layouts[d];
        for(int i=j;i<l.n*l.n;i+=256){
            double q=p.middle[(b*2+1)*Rows*N+(l.first+i/l.n)*N+i%l.n];
            if(higher(q,i,v,pos)){v=q;pos=i;}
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
    __syncthreads();
    double gain=score(p,p.r+b*G,w);
    if(!j){
        if(!isfinite(gain)||!isfinite(v)||w>=E)atomicExch(p.failure+b,2);
        p.picks[b*(Lin+Groups)+d]={v*v,gain,w};
    }
}
__device__ __forceinline__ Choice choose(const Candidate* row){
    Choice best={row[0].gain,row[0].word};
    int gauss=1;
    for(int d=2;d<Lin;d++)if(row[d].gate>row[gauss].gate)gauss=d;
    Choice c={row[gauss].gain,row[gauss].word};
    if(wins(c,best))best=c;
    for(int f=0;f<2;f++){
        Choice local={0,E};
        for(int k=f?45:0;k<(f?Groups:45);k++){
            Candidate v=row[Lin+k];
            Choice q={v.gain,v.word};
            if(v.gate>local.gain&&wins(q,local))local=q;
        }
        if(wins(local,best))best=local;
    }
    return best;
}
extern "C" __global__ void commitWord(const Plan *plan){
    const Plan& p=*plan;
    int b=blockIdx.x,j=threadIdx.x;
    __shared__ U w;
    // Read the flag once per block before thread zero changes it.
    if(!j){
        State& s=p.state[b];
        w=E;
        if(!s.done){
            Choice c=choose(p.picks+b*(Lin+Groups));
            if(c.gain>0&&c.word<E){
                w=c.word;
                p.words[b*81+1+s.step++]=w;
                Rect box=atom(p,w).box;
                s.lo=larger(0,box.y);s.hi=smaller(N,box.y+box.h);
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
        if(accept)*word=newWord;
    }
    __syncthreads();
    if(accept)for(int i=j;i<G;i+=256)r[i]=rem[i];
}
