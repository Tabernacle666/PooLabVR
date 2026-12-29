"""A private, low-priority CUDA stream in the existing variant worker."""
import ctypes as c
import os
import numpy as np

P,I,L=c.c_void_p,c.c_int,c.c_uint64
class GPU:
    def __init__(self,ptx,banks):
        self.cuda=c.WinDLL('nvcuda.dll') if os.name=='nt' else c.CDLL('libcuda.so.1')
        self.context=P()
        self.allocations=[]
        self.stream=P()
        self.module=P()
        self.call('cuInit',0)
        count=I()
        self.call('cuDeviceGetCount',c.byref(count))
        choices=[]
        for ordinal in range(count.value):
            device=I()
            self.call('cuDeviceGet',c.byref(device),ordinal)
            label=c.create_string_buffer(256)
            self.call('cuDeviceGetName',label,len(label),device)
            choices.append((device,label.value.decode(errors='replace')))
        if not choices:raise RuntimeError('CUDA : aucun GPU disponible')
        self.device,name=next((pair for pair in choices if '5060 Ti' in pair[1]),choices[0])
        print('Courbes324 CUDA', name,flush=True)
        self.call('cuDevicePrimaryCtxRetain',c.byref(self.context),self.device)
        try:
            self.call('cuCtxPushCurrent_v2',self.context)
            priority=I()
            self.call('cuCtxGetStreamPriorityRange',c.byref(priority),c.byref(I()))
            self.call('cuStreamCreateWithPriority',c.byref(self.stream),0,priority)
            self.call('cuModuleLoadData',c.byref(self.module),c.c_char_p(ptx))
            self.functions={}
            for fn in ['columns','rows']:
                ptr=P()
                self.call('cuModuleGetFunction',c.byref(ptr),self.module,fn.encode())
                self.functions[fn]=ptr
            self.roots=self.upload(np.exp((2j*np.pi/224)*np.arange(224)).astype('c8'))
            self.signal=self.alloc(224*113*8)
            self.device_banks={}
            self.envelope={}
            for tag,(freq,norm) in banks.items():
                assert freq.shape[1:]==(224,113) and len(freq)%16==0 and norm.shape==(len(freq),144,144)
                assert freq.dtype==np.complex64 and norm.dtype==np.float32
                self.device_banks[tag]=(self.upload(freq.transpose(0,2,1)),self.upload(norm))
                self.envelope[tag]=scale(freq,norm)
            length=max(len(pair[0]) for pair in banks.values())
            self.tmp=self.alloc(length*113*144*8)
            self.scores=np.empty(sum(map(len,self.envelope.values())),dtype="f")
            self.maxima=self.alloc(self.scores.nbytes)
        except BaseException:
            self.close()
            raise

    def call(self,name,*args):
        code=getattr(self.cuda,name)(*args)
        if code:
            msg=c.c_char_p()
            self.cuda.cuGetErrorString(code,c.byref(msg))
            raise RuntimeError(f'CUDA {name} ({code}) : {(msg.value or b"").decode(errors="replace")}')
    def alloc(self,n):
        dst=L()
        self.call('cuMemAlloc_v2',c.byref(dst),c.c_size_t(n))
        self.allocations.append(dst)
        return dst
    def upload(self,arr):
        arr=np.ascontiguousarray(arr)
        dst=self.alloc(arr.nbytes)
        self.call('cuMemcpyHtoD_v2',dst,P(arr.ctypes.data),c.c_size_t(arr.nbytes))
        return dst
    def launch(self,name,x,y,*args):
        params=(P*len(args))(*(c.addressof(a) for a in args))
        self.call('cuLaunchKernel',self.functions[name],x,y,1,224,1,1,0,self.stream,params,None)
    def bounds(self,tr,other_candidates):
        arr=np.ascontiguousarray(tr.T,dtype='c8')
        self.call('cuMemcpyHtoD_v2',self.signal,P(arr.ctypes.data),c.c_size_t(arr.nbytes))
        self.call('cuMemsetD32Async',self.maxima,0,c.c_size_t(self.scores.size),self.stream)
        offset=0
        for tag,(freq,norm) in self.device_banks.items():
            m=len(self.envelope[tag])
            dst=L(self.maxima.value+offset*self.scores.itemsize)
            self.launch('columns',113,m*16,freq,self.signal,self.roots,self.tmp)
            self.launch('rows',144,m*16,self.tmp,norm,self.roots,dst)
            offset+=m
        # Overlap the two CPU families with the queued kernels. One barrier and
        # one transfer for both line families. No concurrent writes to the residual.
        cpu=other_candidates()
        energy=spectral_norm(tr)
        self.call('cuStreamSynchronize',self.stream)
        self.call('cuMemcpyDtoH_v2',P(self.scores.ctypes.data),self.maxima,c.c_size_t(self.scores.nbytes))
        if not np.all(np.isfinite(self.scores)):raise RuntimeError('Corrélation CUDA non finie')
        result={}
        offset=0
        for tag,margin in self.envelope.items():
            m=len(margin)
            result[tag]=self.scores[offset:offset+m].astype(float)+energy*margin
            offset+=m
        return result,cpu
    def close(self):
        if not self.context:return
        if self.stream:self.cuda.cuStreamSynchronize(self.stream)
        for ptr in self.allocations:self.cuda.cuMemFree_v2(ptr)
        if self.module:self.cuda.cuModuleUnload(self.module)
        if self.stream:self.cuda.cuStreamDestroy_v2(self.stream)
        self.cuda.cuCtxPopCurrent_v2(c.byref(P()))
        self.cuda.cuDevicePrimaryCtxRelease_v2(self.device)
        self.context=P()

def spectral_norm(f):
    # Parseval for a real 224 x 224 FFT, including both halves of the spectrum.
    power=np.square(f.real,dtype=float)+np.square(f.imag,dtype=float)
    return np.sqrt(power.sum(axis=(-2,-1))+power[...,1:-1].sum(axis=(-2,-1)))/224

def scale(freq,norm):
    # Inflate each magnitude before rejection. Cauchy-Schwarz bounds the
    # absolute sum of the inverse-transform terms, including clipped kernels.
    # Budget eight real ops per complex MAC, a full 224-term dot per axis
    # for each inverse (CUDA and SciPy), plus the spectral product and scale.
    n=(2*2*224+2)*8
    u=np.finfo('f').eps/2
    gamma=(n*float(u))/(1-n*float(u))
    return (gamma*spectral_norm(freq)*norm.max(axis=(1,2))).reshape(-1,16).max(axis=1)
