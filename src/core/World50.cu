// Z3. The coarse lattice includes the last row and column, even for a
// one-pixel sliver. Every finer level reads ONLY already known corners.
using byte = unsigned char;
using u16 = unsigned short;
using u64 = unsigned long long;
constexpr int side=128, area=side*side;
__device__ int ceildiv(int a,int b){return (a+b-1)/b;}
__device__ int level(int x,int y,int w,int h){
    if(x==w-1||y==h-1)return 8;
    const int m=x|y;
    return (m&1)?1:(m&2)?2:(m&4)?4:8;
}
// Row-major rank among all known samples before (x,y) at step k.
__device__ int before(int x,int y,int w,int h,int k){
    return y+ceildiv(y,k)*ceildiv(w-1,k)+(y==h-1?x:y%k?0:ceildiv(x,k));
}
__device__ int count(int w,int h,int k){
    return w+h-1+ceildiv(w-1,k)*ceildiv(h-1,k);
}
__device__ int seedIndex(int j,int w,int h){
    int cols=ceildiv(w-1,8),per=cols+8,t=j%per;
    return j>=count(w,h,8)-w?w*h+j-count(w,h,8):
           j/per*8*w+(t<cols?t*8:(t-cols+1)*w-1);
}
__device__ int rankAt(int x,int y,int w,int h,int k){
    int r=before(x,y,w,h,k);
    return k==8?r:r+count(w,h,2*k)-before(x,y,w,h,2*k);
}
__device__ int predict(const short* z,int x,int y,int w,int h,int k){
    int l=x-x%(2*k),t=y-y%(2*k);
    int r=min(w-1,l+2*k),b=min(h-1,t+2*k);
    int den=(r-l)*(b-t);
    int sum=(z[t*w+l]*(r-x)+z[t*w+r]*(x-l))*(b-y)
           +(z[b*w+l]*(r-x)+z[b*w+r]*(x-l))*(y-t);
    int a=sum+den/2;
    return a>=0?a/den:-((-a+den-1)/den);
}
__device__ short residual(const short* z,int i,int w,int h,int k){
    int x=i%w,y=i/w;
    if(k!=8)return short(z[i]-predict(z,x,y,w,h,k));
    if(!x)return short(z[i]-(i?z[i-1]:0));
    if(y==h-1)return short(z[i]-z[i-1]);
    int prev=y%8?i-w:(i-x)+((x-1)/8)*8;
    return short(z[i]-z[prev]);
}
__device__ u16 zig(short v){return u16((unsigned(v)<<1)^unsigned(v>>15));}
__device__ short unzig(unsigned v){return short((v>>1)^-(v&1));}
__device__ byte bitByte(const short* r,int offset,int n,int bits){
    unsigned val=0;
    for(int j=0;j<8;++j){
        int i=offset+j;
        val=(val<<1)|(i<n*bits?((zig(r[i%n])>>(i/n))&1):0);
    }
    return byte(val);
}
__device__ short unpack(const byte* in,int index,int n,int mode,int bits){
    if(mode==2)return ((const short*)in)[index];
    if(mode==3)return unzig(in[index]|(unsigned(in[index+n])<<8));
    unsigned v=0;
    for(int j=0;j<bits;++j){
        int p=index+j*n;
        v|=((in[1+p/8]>>(7-p%8))&1)<<j;
    }
    return unzig(v);
}
#ifndef WORLD50_HOST_TEST
// Each CTA prepares one independently addressable block. Four input streams
// per block: bit planes, signed residuals, split zigzag bytes and labels.
extern "C" __global__ void prepare(const short* heights,const byte* labels,int width,int height,
                                   byte** dst,u64* sizes,byte* tags){
    __shared__ short z[area];
    __shared__ unsigned mask,changed;
    int id=blockIdx.x,tid=threadIdx.x,step=blockDim.x;
    int nx=ceildiv(width,side),ox=id%nx*side,oy=id/nx*side;
    int w=min(side,width-ox),h=min(side,height-oy),n=w*h;
    byte* planes=dst[4*id]; short* r=(short*)dst[4*id+1];
    byte* split=dst[4*id+2]; byte* cover=dst[4*id+3];
    if(!tid){mask=0;changed=0;}
    unsigned m=0,c=0;
    for(int i=tid;i<n;i+=step){
        int pos=(oy+i/w)*width+ox+i%w;
        z[i]=heights[pos];cover[i]=labels[pos];c|=labels[pos]^labels[oy*width+ox];
    }
    __syncthreads();
    for(int i=tid;i<n;i+=step){
        int x=i%w,y=i/w,k=level(x,y,w,h),p=rankAt(x,y,w,h,k);
        short d=residual(z,i,w,h,k);
        unsigned u=zig(d);
        r[p]=d;split[p]=byte(u);split[p+n]=byte(u>>8);m|=u;
    }
    atomicOr(&mask,m);atomicOr(&changed,c);
    __syncthreads();
    int bits=32-__clz(mask),bytes=ceildiv(bits*n,8);
    for(int i=tid;i<bytes;i+=step)planes[1+i]=bitByte(r,i*8,n,bits);
    if(!tid){
        planes[0]=byte(bits);tags[id]=byte((bits<<3)|(changed?0:4));
        sizes[4*id]=bytes+1;sizes[4*id+1]=sizes[4*id+2]=2*n;sizes[4*id+3]=n;
    }
}
// Never send the three discarded candidates back across PCIe.
extern "C" __global__ void gather(const byte** src,const u64* ends,byte* dst){
    int id=blockIdx.x;
    u64 first=id?ends[id-1]:0;
    for(u64 i=first+threadIdx.x;i<ends[id];i+=blockDim.x)dst[i]=src[id][i-first];
}
// A strided destination also lets the build transcode Z2 entirely on the GPU.
extern "C" __global__ void restore(const byte** src,const byte* tags,short* heights,
                                  byte* labels,int width,int height){
    __shared__ short z[area];
    int id=blockIdx.x,tid=threadIdx.x,step=blockDim.x;
    int nx=ceildiv(width,side),ox=id%nx*side,oy=id/nx*side;
    int w=min(side,width-ox),h=min(side,height-oy),n=w*h;
    const byte* in=src[2*id];const byte* cover=src[2*id+1];
    int tag=tags[id],mode=tag&3,bits=tag>>3;
    if(tag==255){
        // Z2 scanline deltas. Carry the inclusive warp prefix between strips.
        int lane=tid%32;
        for(int y=tid/32;y<h;y+=step/32){
            int carry=0;
            for(int start=0;start<w;start+=32){
                int x=start+lane;
                int a=x<w?((const short*)in)[y*w+x]:0;
                for(int s=1;s<32;s*=2){
                    int b=__shfl_up_sync(0xffffffff,a,s);
                    if(lane>=s)a+=b;
                }
                a+=carry;
                if(x<w)z[y*w+x]=short(a);
                carry=__shfl_sync(0xffffffff,a,31);
            }
        }
    }else{
        // A warp decodes the seed deltas, including the two ragged edges.
        if(tid<32){
            int carry=0;
            for(int start=0;start<count(w,h,8);start+=32){
                int j=start+tid;
                int a=j<count(w,h,8)?unpack(in,j,n,mode,bits):0;
                for(int s=1;s<32;s*=2){
                    int b=__shfl_up_sync(0xffffffff,a,s);
                    if(tid>=s)a+=b;
                }
                a+=carry;
                if(j<count(w,h,8))z[seedIndex(j,w,h)]=short(a);
                carry=__shfl_sync(0xffffffff,a,31);
            }
        }
        for(int k=4;k;k/=2){
            __syncthreads();
            int cols=ceildiv(w-1,k),rows=ceildiv(h-1,k);
            for(int i=tid;i<cols*rows;i+=step){
                int x=i%cols*k,y=i/cols*k;
                if(!((x|y)&k))continue;
                int r=rankAt(x,y,w,h,k);
                z[y*w+x]=short(predict(z,x,y,w,h,k)+unpack(in,r,n,mode,bits));
            }
        }
    }
    __syncthreads();
    for(int i=tid;i<n;i+=step){
        int pos=(oy+i/w)*width+ox+i%w;
        heights[pos]=z[i];labels[pos]=cover[tag!=255&&(tag&4)?0:i];
    }
}
#endif
