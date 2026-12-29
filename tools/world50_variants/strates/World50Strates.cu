// Strates T1. One degree on the native grid. GPU produces a shared predictor,
// then distributes the remaining bytes by the transform coefficients' magnitudes.
// Native page = 128 x 128. Transform side = CUDA warp size. No per-page quota.
using U = unsigned;
using H = unsigned short;
constexpr int P=128, N=32, A=N*N, R=P/N, M=R*R, F=8, Bins=1<<14;
constexpr int Threads=256;  // execution shape, independent of the terrain
__device__ int up(int x,int y){return (x+y-1)/y;}
struct Shape {
    int w,h;
    __device__ int nx()const{return up(w,N);}
    __device__ int cells()const{return nx()*up(h,N);}
    __device__ int px()const{return up(w,P);}
    __device__ int pages()const{return px()*up(h,P);}
    __device__ int cols()const{return up(w-1,P)+1;}
    __device__ int knots()const{return cols()*(up(h-1,P)+1);}
    __device__ int lengths()const{return 3+up(knots()+cells(),2);}
    __device__ int common()const{return lengths()+up(cells(),2);}
    __device__ int header()const{return common()+pages()+1;}
    __device__ int budget()const{
        // 324 bytes / 144^2 samples = one 32-bit word per 256 samples.
        return 4*max(0,up(w*h,256)-header());
    }
    __device__ int cell(int page,int m)const{
        int x=page%px()*R+m%R,y=page/px()*R+m/R;
        return x*N<w&&y*N<h?y*nx()+x:-1;
    }
};
__device__ float blend(float a,float b,float f){return a+(b-a)*f;}
// Sign + 6 exponent bits + 8 fraction bits. Denormals below this
// representable range round to zero. Compare the actual rounded values.
__device__ U packAmp(float a){
    U bits=__float_as_uint(fabsf(a))+(1u<<14);
    if(bits<=(96u<<23))return 0;
    U mag=min(U(Bins-1),(bits-(96u<<23))>>15);
    return mag?mag|(a<0?Bins:0):0;
}
__device__ float magnitude(U k){return k?__uint_as_float((k<<15)+(96u<<23)):0.f;}
__device__ float amp(U a){return (a&Bins?-1.f:1.f)*magnitude(a&(Bins-1));}
using Byte = unsigned char;
__device__ float sample(const H* v,int i,bool detail){
    return detail?amp(v[i]):float(short(v[i]));
}
__device__ float bilinear(const H* v,int pitch,int x,int y,int u,int t,float a,float b,bool detail){
    return blend(blend(sample(v,y*pitch+x,detail),sample(v,y*pitch+u,detail),a),
                 blend(sample(v,t*pitch+x,detail),sample(v,t*pitch+u,detail),a),b);
}
__device__ float coarse(Shape s,const U* out,int x,int y){
    int i=x/P,j=y/P,dx=min(P,s.w-1-i*P),dy=min(P,s.h-1-j*P);
    return bilinear((const H*)(out+3),s.cols(),i,j,i+(dx>0),j+(dy>0),
                    dx?float(x%P)/dx:0.f,dy?float(y%P)/dy:0.f,false);
}
// Use the true centroid of the last (possibly incomplete) interval.
__device__ float axis(int p,int width,int& i,int& j){
    i=max(0,(2*p-N+1)/(2*N));j=min(i+1,up(width,N)-1);
    int a=i*N+min((i+1)*N,width)-1,b=j*N+min((j+1)*N,width)-1;
    return b>a?fminf(1.f,fmaxf(0.f,float(2*p-a)/(b-a))):0.f;
}
__device__ float foundation(Shape s,const U* out,int x,int y){
    int i,j,u,v;
    float a=axis(x,s.w,i,u),b=axis(y,s.h,j,v);
    return coarse(s,out,x,y)+bilinear((const H*)(out+3)+s.knots(),s.nx(),i,j,u,v,a,b,true);
}
__device__ float sumBlock(float x,float* tmp){
    const int lane=threadIdx.x%N,warp=threadIdx.x/N;
    for(int i=N/2;i;i/=2)x+=__shfl_down_sync(~0u,x,i);
    if(!lane)tmp[warp]=x;
    __syncthreads();
    x=lane<Threads/N?tmp[lane]:0.f;
    for(int i=Threads/N/2;i;i/=2)x+=__shfl_down_sync(~0u,x,i);
    __syncthreads();
    return __shfl_sync(~0u,x,0);
}
extern "C" __global__ void knots(Shape s,const short* z,U* out){
    int k=blockIdx.x*blockDim.x+threadIdx.x;
    if(k<s.knots())((H*)(out+3))[k]=H(z[min(s.h-1,k/s.cols()*P)*s.w+min(s.w-1,k%s.cols()*P)]);
}
extern "C" __global__ void means(Shape s,const short* z,U* out,int* bounds){
    __shared__ float sums[N];
    int c=blockIdx.x,x0=c%s.nx()*N,y0=c/s.nx()*N;
    int w=min(N,s.w-x0),h=min(N,s.h-y0);
    int lo=32767,hi=-32768;
    float sum=0;
    for(int i=threadIdx.x;i<A;i+=Threads){
        int x=x0+i%N,y=y0+i/N;
        if(x<s.w&&y<s.h){
            int a=z[y*s.w+x];lo=min(lo,a);hi=max(hi,a);
            sum+=float(a)-coarse(s,out,x,y);
        }
    }
    for(int i=N/2;i;i/=2){
        lo=min(lo,__shfl_down_sync(~0u,lo,i));hi=max(hi,__shfl_down_sync(~0u,hi,i));
    }
    if(threadIdx.x%N==0){atomicMin(bounds,lo);atomicMax(bounds+1,hi);}
    float avg=sumBlock(sum,sums)/float(w*h);
    if(!threadIdx.x)((H*)(out+3))[s.knots()+c]=H(packAmp(avg));
}
// An orthonormal tensor basis, with optional reversible row/column shears.
// A shear follows straight or parabolic lines. No interpolation or discarded samples.
__device__ int shift(int f,int p){
    if(f<2)return 0;
    int t=2*p-(N-1);
    int amount=f<4?p:(t*t+2*N)/(4*N);
    return (f&1)?-amount:amount;
}
__device__ int permute(int f,int j,int direction){
    int x=j%N,y=j/N;
    if(f<6)x=(x+direction*shift(f,y)+N)%N;
    else y=(y+direction*shift(f,x)+N)%N;
    return y*N+x;
}
extern "C" __global__ void tables(float* bank){
    int j=blockIdx.x*blockDim.x+threadIdx.x;
    if(j>=A)return;
    int k=j/N,x=j%N;
    float dc=rsqrtf(float(N));
    bank[j]=k?sqrtf(2.f/N)*cospif(float(k)*(x+.5f)/N):dc;
    int group=k?1<<(31-__clz(k)):1,len=N/group;
    bank[A+j]=!k?dc:(x/len==k-group?((x%len<len/2)?1.f:-1.f)*rsqrtf(float(len)):0.f);
}
extern "C" __global__ void residuals(Shape s,const short* z,const U* out,float* residual){
    int c=blockIdx.x;
    for(int j=threadIdx.x;j<A;j+=Threads){
        int x=min(s.w-1,c%s.nx()*N+j%N),y=min(s.h-1,c/s.nx()*N+j/N);
        residual[c*A+j]=float(z[y*s.w+x])-foundation(s,out,x,y);
    }
}
__device__ bool shortIndex(int j){return j/N<4&&j%N<4;}
extern "C" __global__ void project(Shape s,const float* residual,const float* bank,H* coeff,U* hist){
    __shared__ float l[N][N+1],r[N][N+1],basis[N][N+1];
    const int c=blockIdx.x/F,f=blockIdx.x%F;
    for(int i=threadIdx.x;i<A;i+=Threads){
        l[i/N][i%N]=residual[c*A+permute(f,i,1)];
        basis[i/N][i%N]=bank[(f==1?A:0)+i];
    }
    __syncthreads();
    for(int i=threadIdx.x;i<A;i+=Threads){
        float v=0;
        #pragma unroll
        for(int j=0;j<N;++j)v+=l[i/N][j]*basis[i%N][j];
        r[i/N][i%N]=v;
    }
    __syncthreads();
    for(int i=threadIdx.x;i<A;i+=Threads){
        float v=0;
        #pragma unroll
        for(int j=0;j<N;++j)v+=r[j][i%N]*basis[i/N][j];
        U a=packAmp(v);
        coeff[(c*F+f)*A+i]=H(a);
        if(f==0&&a)atomicAdd(hist+(shortIndex(i)?0:Bins)+(a&(Bins-1)),1u);
    }
}
// Exact byte cost by histograms. Adding 256 to the positive amplitude code
// doubles it. Prefix sums price the 1, 2 and 4 byte encodings together.
__device__ U above(const U* hist,int k){return k<Bins?hist[k]:0;}
__device__ U cost(const U* hist,int k){
    const U* high=hist+Bins;
    return above(hist,k)+2*above(high,k)+above(hist,k+512)
          +2*(above(hist,k+1024)+above(high,k+1024));
}
extern "C" __global__ void cutoff(Shape s,U* hist,U* cut){
    for(int k=Bins-2;k>=1;--k){
        hist[k]+=hist[k+1];hist[k+Bins]+=hist[k+Bins+1];
    }
    int lo=1,hi=Bins;
    while(lo<hi){
        int mid=(lo+hi)/2;
        if(cost(hist,mid)>U(s.budget()))lo=mid+1;else hi=mid;
    }
    cut[0]=lo;
}
// Price the competing representations using the degree's DCT marginal energy.
extern "C" __global__ void choose(Shape s,const H* coeff,const U* cut,U* modes,U* hist){
    __shared__ float sums[N];
    float p=magnitude(cut[0]),best=-1.f,bestL1=0;
    int c=blockIdx.x,winner=0;
    for(int f=0;f<F;++f){
        float gain=0,l1=0;
        for(int j=threadIdx.x;j<A;j+=Threads){
            float v=magnitude(coeff[(c*F+f)*A+j]&(Bins-1));
            gain+=fmaxf(0.f,(v-p)*(v+p));l1+=v;
        }
        gain=sumBlock(gain,sums);l1=sumBlock(l1,sums);
        if(gain>best||(gain==best&&l1<bestL1)){best=gain;bestL1=l1;winner=f;}
    }
    if(!threadIdx.x)modes[c]=winner;
    for(int j=threadIdx.x;j<A;j+=Threads){
        U a=coeff[(c*F+winner)*A+j]&(Bins-1);
        if(a)atomicAdd(hist+(shortIndex(j)?0:Bins)+a,1u);
    }
}
// A subcell descriptor carries its basis and the payload length in bytes.
// Low-frequency 4x4: sign, two magnitude bits and two 2-bit coordinates.
// Other coefficients: sign, four magnitude bits and a 10-bit index.
// Magnitudes beyond the 4-bit scale escape to a full signed coefficient.
__device__ U widthOf(U a,int j,U cut){
    U k=a&(Bins-1);
    if(k<cut)return 0;
    if(k>=cut+1024)return 4;
    return k<cut+512&&shortIndex(j)?1:2;
}
extern "C" __global__ void counts(Shape s,const H* coeff,const U* modes,const U* cut,U* out){
    __shared__ float sums[N];
    int c=blockIdx.x,f=modes[c];
    U n=0;
    for(int j=threadIdx.x;j<A;j+=Threads)n+=widthOf(coeff[(c*F+f)*A+j],j,*cut);
    U bytes=U(sumBlock(float(n),sums));
    if(!threadIdx.x)((H*)(out+s.lengths()))[c]=H((f<<13)|bytes);
}
extern "C" __global__ void offsets(Shape s,U* out,const U* cut,U* tally,const int* bounds,U* size){
    U pos=4*s.header();
    out[0]=__float_as_uint(float(bounds[0]));out[1]=__float_as_uint(float(bounds[1]));
    out[2]=__float_as_uint(magnitude(*cut));
    U* index=out+s.common();
    for(int p=0;p<s.pages();++p){
        index[p]=pos;
        for(int m=0;m<M;++m){
            int c=s.cell(p,m);
            if(c<0)continue;
            tally[c]=pos;
            pos+=((H*)(out+s.lengths()))[c]&8191;
        }
    }
    index[s.pages()]=pos;
    *size=bounds[0]==bounds[1]?4:pos;
}
__device__ U prefix(U x,U* temp){
    const int lane=threadIdx.x%N,warp=threadIdx.x/N;
    for(int i=1;i<N;i*=2){
        U v=__shfl_up_sync(~0u,x,i);
        if(lane>=i)x+=v;
    }
    if(lane==N-1)temp[warp]=x;
    __syncthreads();
    U offset=0;
    for(int i=0;i<warp;++i)offset+=temp[i];
    __syncthreads();
    return x+offset;
}
extern "C" __global__ void emit(Shape s,const H* coeff,const U* modes,const U* cut,const U* tally,U* out,U* bad){
    __shared__ U temp[N],total;
    const int c=blockIdx.x,f=modes[c];
    U pos=tally[c],limit=pos+(((H*)(out+s.lengths()))[c]&8191);
    if(limit>U(4*s.header()+s.budget())){if(!threadIdx.x)atomicOr(bad,1u);return;}
    for(int j=threadIdx.x;j<A;j+=Threads){
        U a=coeff[(c*F+f)*A+j],bytes=widthOf(a,j,*cut);
        U rank=prefix(bytes,temp);
        if(bytes&&pos+rank<=limit){
            Byte* dest=((Byte*)out)+pos+rank-bytes;
            U sign=(a&Bins)?64:0;
            U q=bytes==4?0:U(magnitude(a&(Bins-1))/magnitude(*cut)+.5f);
            if(bytes==1)dest[0]=Byte(sign|((min(4u,q)-1)<<4)|((j/N)<<2)|(j%N));
            else{
                dest[0]=Byte(128|sign|((bytes==4?0:min(15u,q))<<2)|(j>>8));
                dest[1]=Byte(j);
                if(bytes==4){dest[2]=Byte(a);dest[3]=Byte(a>>8);}
            }
        }
        if(threadIdx.x==Threads-1)total=rank;
        __syncthreads();pos+=total;__syncthreads();
    }
    if(!threadIdx.x&&pos!=limit)atomicOr(bad,1u);
}
// The same kernel reads a complete degree during validation and just the
// shared predictor + one compressed page during play.
extern "C" __global__ void reconstruct(Shape s,const U* out,const float* bank,int page,int bytes,
                                         float* precise,short* rounded,U* bad){
    __shared__ float mat[N][N+1],tmp[N][N+1];
    int p=page<0?blockIdx.x/M:page,m=blockIdx.x%M,c=s.cell(p,m);
    if(c<0)return;
    bool flat=bytes==4;
    int x0=(c%s.nx())*N,y0=(c/s.nx())*N;
    U start=0,end=0;
    int f=0;
    if(!flat){
        const U* index=out+s.common();
        const H* desc=(const H*)(out+s.lengths());
        start=page<0?index[p]:4*s.common();
        for(int i=0;i<m;++i){
            int prev=s.cell(p,i);
            if(prev>=0)start+=desc[prev]&8191;
        }
        end=start+(desc[c]&8191);
        f=desc[c]>>13;
        U last=page<0?index[p+1]:U(bytes);
        int lastX=min(R,s.nx()-(p%s.px())*R)-1;
        int lastY=min(R,up(s.h,N)-(p/s.px())*R)-1;
        if(end>last||last>U(bytes)||end-start>4*A||(m==lastY*R+lastX&&end!=last)){
            if(!threadIdx.x)atomicOr(bad,2u);
            return;
        }
    }
    if(start<end){
        const float* basis=bank+(f==1?A:0);
        for(int j=threadIdx.x;j<A;j+=Threads)mat[j/N][j%N]=0;
        __syncthreads();
        if(!threadIdx.x){
            const Byte* input=(const Byte*)out;
            float step=__uint_as_float(out[2]);
            int prev=-1;
            for(U j=start;j<end;){
                U tag=input[j++];
                int idx;
                float a;
                if(tag&128){
                    if(j>=end){atomicOr(bad,4u);break;}
                    idx=int(((tag&3)<<8)|input[j++]);
                    U q=(tag>>2)&15;
                    if(q)a=step*q;
                    else{
                        if(j+2>end){atomicOr(bad,4u);break;}
                        a=magnitude((input[j]|(U(input[j+1])<<8))&(Bins-1));j+=2;
                    }
                }else{
                    idx=((tag>>2)&3)*N+(tag&3);
                    a=step*(1+((tag>>4)&3));
                }
                if(idx<=prev||!(a>0)){atomicOr(bad,4u);break;}
                prev=idx;
                mat[idx/N][idx%N]=(tag&64)?-a:a;
            }
        }
        __syncthreads();
        for(int i=threadIdx.x;i<A;i+=Threads){
            float a=0;
            for(int k=0;k<N;++k)a+=mat[i/N][k]*basis[k*N+i%N];
            tmp[i/N][i%N]=a;
        }
        __syncthreads();
    }
    for(int i=threadIdx.x;i<A;i+=Threads){
        int x=x0+i%N,y=y0+i/N;
        if(x>=s.w||y>=s.h)continue;
        float value=__uint_as_float(out[0]);
        if(!flat){
            float delta=0;
            if(start<end){
                int j=permute(f,i,-1);
                const float* basis=bank+(f==1?A:0);
                for(int k=0;k<N;++k)delta+=tmp[k][j%N]*basis[k*N+j/N];
            }
            value=foundation(s,out,x,y)+delta;
            if(!isfinite(value))atomicOr(bad,8u);
            value=fmaxf(__uint_as_float(out[0]),fminf(__uint_as_float(out[1]),value));
        }
        if(!(value>=-32768.f&&value<=32767.f))atomicOr(bad,16u);
        if(page>=0){
            int pos=(y%P)*min(P,s.w-p%s.px()*P)+x%P;
            precise[pos]=value;rounded[pos]=short(__float2int_rn(value));
        }
    }
}
