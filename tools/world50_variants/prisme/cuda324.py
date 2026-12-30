"""A private, low-priority CUDA stream in the existing variant worker."""
import ctypes as c
import os
import numpy as np

P,I,L=c.c_void_p,c.c_int,c.c_uint64
def spans(vectors):
    # One interval per 16-row tile. Only stored, exactly zero coefficients
    # are outside this interval. No epsilon / Gaussian truncation.
    out=np.zeros((len(vectors),9,2),dtype='<i4')
    for d,matrix in enumerate(vectors):
        for i in range(0,len(matrix),16):
            nz=np.flatnonzero(np.any(matrix[i:i+16]!=0.,axis=0))
            out[d,i//16]=(nz[0]//16*16,(nz[-1]//16+1)*16)
    return out

FFT_PATHS=(('columns','rows'),('columnsLocal','rowsLocal'),('columnsGather','rowsGather'))

def select_fft(times,mismatch):
    # Bit 0 reports a nonfinite value. Next, two bits per alternative:
    # a column mismatch also invalidates the subsequent row comparison.
    best=list(FFT_PATHS[0])
    if mismatch&1:return tuple(best)
    for i,path in enumerate(FFT_PATHS[1:]):
        for axis,name in enumerate(path):
            mask=(2 if axis==0 else 6)<<(2*i)
            if not mismatch&mask and 0<times[name]<times[best[axis]]:
                best[axis]=name
    return tuple(best)

def layout(capacity,count):
    # 1296 shapes = 81 groups of 16. Repartition the original scratch,
    # using divisors of 81 so that the graph has no ragged cohort.
    step=1
    while step<81 and count*step*3<=capacity:step*=3
    # Each group still covers all 1,296 shapes. Launch only occupied lanes.
    return count,step

class GPU:
    def __init__(self,ptx,storage=False):
        self.cuda=c.WinDLL('nvcuda.dll') if os.name=='nt' else c.CDLL('libcuda.so.1')
        self.context=P()
        self.graphs=[]
        self.allocations=[]
        self.stream=P()
        self.module=P()
        self.completion=P()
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
        self.name=name
        print('Prisme CUDA', name,flush=True)
        self.call('cuDevicePrimaryCtxRetain',c.byref(self.context),self.device)
        try:
            self.call('cuCtxPushCurrent_v2',self.context)
            priority=I()
            self.call('cuCtxGetStreamPriorityRange',c.byref(priority),c.byref(I()))
            self.call('cuStreamCreateWithPriority',c.byref(self.stream),0,priority)
            actual=I()
            self.call('cuStreamGetPriority',self.stream,c.byref(actual))
            if actual.value!=priority.value:raise RuntimeError('Priorité du flux Prisme incorrecte')
            print('Prisme CUDA priority',actual.value,'lowest supported',flush=True)
            # Blocking event, timing disabled. Do not spin a CPU core while CUDA runs.
            self.call('cuEventCreate',c.byref(self.completion),1|2)
            self.call('cuModuleLoadData',c.byref(self.module),c.c_char_p(ptx))
            self.functions={}
            if storage:
                ptr=P()
                self.call('cuModuleGetFunction',c.byref(ptr),self.module,b'packDegree')
                self.functions['packDegree']=ptr
                self.src=self.alloc(256*324)
                self.packed=self.alloc(256*324)
                self.size=self.alloc(4)
                self.plan=self.upload(np.array([self.src.value,self.packed.value,self.size.value],dtype='<u8'))
                return
            for fn in ('startGrids','forwardX','forwardY','checkFFT','separated',
                       'columns','rows','columnsLocal','rowsLocal','columnsGather','rowsGather',
                       'candidates','finalists','commitWord','residual','adjust',
                       'loadSaved','assess','removalCost','exchangeWord','removeBellSlot'):
                ptr=P()
                self.call('cuModuleGetFunction',c.byref(ptr),self.module,fn.encode())
                self.functions[fn]=ptr
            # One grid per SM gives the coordinate search at least one CTA per SM.
            # Never allocate more lanes than an actual World50 degree can hold.
            sms=I()
            self.call('cuDeviceGetAttribute',c.byref(sms),16,self.device)
            from world50_spatial import ROWS
            self.capacity=min(sms.value,((ROWS+143)//144)**2)
            self.buffers()
            self.iterations={}
            self.axes=('columns','rows')
            self.up=self.capture(lambda:self.sweep(range(80)))
            self.down=self.capture(lambda:self.sweep(reversed(range(80))))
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
    def buffers(self):
        # Static basis data is produced once. Only source heights and finished
        # packets cross the PCIe bus during the actual pursuit and refinement.
        import essai as lab
        from atoms import C,kernels
        from ajuste import tile
        n=self.capacity
        table=np.exp((2j*np.pi/224)*np.arange(224)).astype('c8')
        # Non-axis half-turns must be exact sign changes for the paired FFT.
        pairs=np.arange(112)
        pairs=pairs[(pairs!=0)&(pairs!=56)]
        self.paired=np.array_equal(table[pairs],-table[pairs+112])
        roots=self.upload(table)
        order=np.concatenate([np.arange(t,144,7) for t in range(7)])
        bank=self.alloc(1296*224*113*8)
        norm=self.alloc(1296*144*144*4)
        rectangles=[]
        shapes=[]
        offset=0
        for tag,start in [(4,0),(8,720)]:
            freq,weights=lab.prep(tag)
            if freq.dtype!=np.complex64 or weights.dtype!=np.float32:
                raise RuntimeError('Précision des filtres CUDA incorrecte')
            self.copy(L(bank.value+start*224*113*8),freq.transpose(0,2,1))
            self.copy(L(norm.value+start*144*144*4),weights[:,:,order])
            for k in range(len(freq)):
                dy,dx,m=tile(tag,k)
                rectangles.append((dy,dx,*m.shape,offset))
                shapes.append(m.ravel())
                offset+=m.size
            del freq,weights
        vectors=[C]+kernels
        layouts=[]
        first=0
        for i,v in enumerate(vectors):
            layouts.append((first,len(v),0 if i==0 else int(lab.offset[i-1])))
            first+=len(v)
        assert first==581 and len(rectangles)==1296
        amps=[(-1 if q&4096 else 1)*262144*((q&4095)/4095)**2 for q in range(8192)]
        for Q,steps in [(104,5),(80,4)]:
            amps.extend((-1 if q>=Q//2 else 1)*2**(1+(q%(Q//2))/steps) for q in range(Q))
        self.src=self.alloc(n*144*144*2)
        self.words=self.alloc(n*324)
        self.failure=self.alloc(n*4)
        self.saved=self.alloc(n*324)
        self.extent=self.alloc(n*2*4)
        self.metrics=self.alloc(n*4*8)
        self.middle=self.alloc(max(n*2*581*144,16*144*(113+1))*8)
        # The order is the Plan ABI in correlation.cu. No host struct padding.
        plan=[roots,bank,norm,self.upload(np.concatenate(shapes).astype('<f8')),
              self.upload(np.vstack(vectors).astype('<f8')),self.upload(np.array(amps,'<f8')),
              self.upload(np.array(rectangles,'<i4')),self.upload(np.array(layouts,'<i4')),
              self.src,self.words,self.alloc(n*24),self.alloc(n*144*144*8),
              self.middle,self.alloc(n*144*113*8),self.alloc(n*224*113*8),
              self.alloc(n*16*144*113*8),self.alloc(n*1296*144*8),self.alloc(n*90*24),
              self.failure,self.upload(spans(vectors)),self.alloc(n*4*16),
              self.saved,self.extent,self.metrics,self.alloc(n*80*8),self.alloc(n*4)]
        self.plan=self.upload(np.array([ptr.value for ptr in plan],dtype='<u8'))
    def copy(self,dst,arr):
        arr=np.ascontiguousarray(arr)
        self.call('cuMemcpyHtoD_v2',dst,P(arr.ctypes.data),c.c_size_t(arr.nbytes))
    def launch(self,name,x,y=1,z=1,arg=None):
        args=[self.plan]
        if arg is not None:args.append(I(arg))
        params=(P*len(args))(*(c.addressof(a) for a in args))
        # Two warps stage 8 columns/rows and then run 7 x 8 register FFTs.
        threads=64 if name in ('columnsLocal','rowsLocal') else 256
        self.call('cuLaunchKernel',self.functions[name],x,y,z,threads,1,1,0,self.stream,params,None)
    def capture(self,record):
        graph=P()
        executable=P()
        self.call('cuStreamBeginCapture_v2',self.stream,1)
        try:
            record()
        finally:
            self.call('cuStreamEndCapture',self.stream,c.byref(graph))
        try:
            self.call('cuGraphInstantiateWithFlags',c.byref(executable),graph,L(0))
        finally:
            self.call('cuGraphDestroy',graph)
        self.graphs.append(executable)
        return executable
    def tune(self,witness,tick):
        # One pursuit iteration, three implementations. Fill the actual device
        # batch so an under-filled witness launch doesn't decide throughput.
        n=self.capacity
        self.copy(self.src,np.broadcast_to(witness,(n,144,144)))
        self.launch('startGrids',n,arg=n)
        self.launch('forwardX',18,n)
        self.launch('forwardY',15,n)
        paths=FFT_PATHS
        times={name:0. for path in paths for name in path}
        events=[]
        try:
            for _ in range(3*len(paths)):
                event=P()
                self.call('cuEventCreate',c.byref(event),0)
                events.append(event)
            # Warm all kernels. Check both alternatives against P4, never against each other.
            for col,row in paths:
                self.launch(col,15,n,16,0)
                self.launch(row,18,n,16,0)
            for group in range(81):
                tick()
                order=(0,2,1) if group%2 else (0,1,2)
                for j,variant in enumerate(order):
                    col,row=paths[variant]
                    a,b,d=events[3*j:3*j+3]
                    self.call('cuEventRecord',a,self.stream)
                    self.launch(col,15,n,16,group)
                    self.call('cuEventRecord',b,self.stream)
                    self.launch(row,18,n,16,group)
                    self.call('cuEventRecord',d,self.stream)
                    self.launch('checkFFT',(16*144*114+255)//256,arg=group*3+variant)
                self.call('cuEventRecord',self.completion,self.stream)
                self.call('cuEventSynchronize',self.completion)
                for j,variant in enumerate(order):
                    for i,name in enumerate(paths[variant]):
                        elapsed=c.c_float()
                        self.call('cuEventElapsedTime',c.byref(elapsed),*events[3*j+i:3*j+i+2])
                        times[name]+=elapsed.value
            flags=np.empty(n,'<i4')
            self.call('cuMemcpyDtoH_v2',P(flags.ctypes.data),self.failure,c.c_size_t(flags.nbytes))
            mismatch=int(np.bitwise_or.reduce(flags))
            if not self.paired:mismatch|=2
            self.axes=select_fft(times,mismatch)
            print('Prisme FFT',self.axes,'controle',mismatch,'ms',times,flush=True)
        finally:
            for event in events:self.cuda.cuEventDestroy_v2(event)
    def original(self):
        # Any graphs already captured refer to the previously selected names.
        self.axes=('columns','rows')
        self.iterations.clear()
    def search(self,n,step):
        self.launch('forwardX',18,n)
        self.launch('forwardY',15,n)
        for group in range(0,81,step):
            self.launch(self.axes[0],15,n,16*step,group)
            self.launch(self.axes[1],18,n,16*step,group)
        self.launch('separated',9,9*n,9,0)
        self.launch('separated',9,9*n,9,1)
        self.launch('candidates',90,n,arg=0)
        self.launch('finalists',4,n)
        self.launch('commitWord',n,arg=0)
    def sweep(self,order):
        for i in order:self.launch('adjust',self.capacity,arg=i)
    def run(self,grids,tick):
        tick()
        n=len(grids)
        assert 0<n<=self.capacity
        src=np.ascontiguousarray(grids,dtype='<i2')
        if src.shape!=(n,144,144):raise ValueError('Grille CUDA invalide')
        lanes,step=layout(self.capacity,n)
        shape=lanes,step
        if shape not in self.iterations:
            self.iterations[shape]=self.capture(lambda:self.search(lanes,step))
        self.copy(self.src,src)
        self.launch('startGrids',self.capacity,arg=n)
        for i in range(80):self.call('cuGraphLaunch',self.iterations[shape],self.stream)
        self.launch('residual',81,self.capacity)
        for graph in (self.up,self.down,self.up,self.down,self.up):
            self.call('cuGraphLaunch',graph,self.stream)
        # No polling or CPU-side interlock between words. Pause at a completed batch.
        self.call('cuEventRecord',self.completion,self.stream)
        self.call('cuEventSynchronize',self.completion)
        errors=np.empty(n,'<i4')
        self.call('cuMemcpyDtoH_v2',P(errors.ctypes.data),self.failure,c.c_size_t(errors.nbytes))
        if errors.any():raise ArithmeticError('Prisme : résultat GPU non fini')
        words=np.empty((n,81),'<u4')
        self.call('cuMemcpyDtoH_v2',P(words.ctypes.data),self.words,c.c_size_t(words.nbytes))
        if not np.isfinite(words[:,0].view('<f4')).all() or words[:,1:].max()>4265992192:
            raise ArithmeticError('Prisme : flux CUDA invalide')
        return [row.tobytes() for row in words]
    def offers(self,stage,n):
        # Separate graphs. No 224-point FFTs in the Gaussian pass. A single
        # residual transform supplies all profiles in a rupture family.
        def bells():
            self.launch('separated',9,9*n,8,0)
            self.launch('separated',9,9*n,8,1)
            self.launch('candidates',8,n,arg=1)
            self.launch('finalists',1,n)
        if stage=='bell':
            self.launch('startGrids',n,arg=n)
            for _ in range(80):
                bells()
                self.launch('commitWord',n,arg=1)
            self.launch('residual',81,n)
            self.launch('assess',n,arg=1)
            # Only grids where pure bells lost need a substitution sweep.
            self.launch('loadSaved',n,arg=1)
            self.launch('residual',81,n)
            for at in reversed(range(80)):
                self.launch('removeBellSlot',81,n,arg=at)
                bells()
                self.launch('exchangeWord',n,arg=at)
        elif stage in ('line','arc'):
            first,end=(0,45) if stage=='line' else (45,81)
            self.launch('removalCost',80,n)
            self.launch('forwardX',18,n)
            self.launch('forwardY',15,n)
            step=layout(self.capacity,n)[1]
            for group in range(first,end,step):
                width=16*min(step,end-group)
                self.launch(self.axes[0],15,n,width,group)
                self.launch(self.axes[1],18,n,width,group)
            self.launch('candidates',end-first,n,arg=9+first)
            for _ in range(first,end):self.launch('exchangeWord',n,arg=-1 if first==0 else -2)
        elif stage=='adjust':
            for i in range(5):
                order=range(80) if i%2==0 else reversed(range(80))
                for at in order:self.launch('adjust',n,arg=at)
                self.launch('residual',81,n)
                self.launch('assess',n,arg=3)
            return
        else:raise ValueError(stage)
        self.launch('residual',81,n)
        self.launch('assess',n,arg=1)

    def challenge(self,stage,grids,prior,extent,reference=None):
        n=len(grids)
        if not 0<n<=self.capacity or len(prior)!=324*n or len(extent)!=n:raise ValueError('Lot Prisme incorrect')
        self.copy(self.src,np.ascontiguousarray(grids,dtype='<i2').reshape(n,144,144))
        self.copy(self.extent,np.asarray(extent,dtype='<i4').reshape(n,2))
        self.copy(self.saved,np.frombuffer(prior,'<u4'))
        self.launch('startGrids',n,arg=n)
        self.launch('loadSaved',n,arg=0)
        self.launch('residual',81,n)
        self.launch('assess',n,arg=0)
        if stage=='exact':
            # Original search has already finished. Compare its complete packet,
            # never a warm-started approximation, with the current best.
            if reference is None or len(reference)!=len(prior):raise ValueError('Référence Prisme invalide')
            self.call('cuStreamSynchronize',self.stream)
            self.copy(self.words,np.frombuffer(reference,'<u4'))
            self.launch('residual',81,n)
            self.launch('assess',n,arg=2)
        else:
            shape=stage,n
            if shape not in self.iterations:
                self.iterations[shape]=self.capture(lambda:self.offers(stage,n))
            self.call('cuGraphLaunch',self.iterations[shape],self.stream)
        self.call('cuEventRecord',self.completion,self.stream)
        self.call('cuEventSynchronize',self.completion)
        words=np.empty((n,81),'<u4')
        errors=np.empty(n,'<i4')
        scores=np.empty((n,4),'<f8')
        for dst,source in ((errors,self.failure),(words,self.saved),(scores,self.metrics)):
            self.call('cuMemcpyDtoH_v2',P(dst.ctypes.data),source,c.c_size_t(dst.nbytes))
        if (errors.any() or not np.isfinite(scores).all() or (scores[:,2]>scores[:,0]).any()
                or (stage!='exact' and (scores[:,3]>scores[:,1]).any())
                or not np.isfinite(words[:,0].view('<f4')).all() or words[:,1:].max()>4265992192):
            raise ArithmeticError('Prisme : comparaison invalide')
        return [row.tobytes() for row in words],scores

    def pack(self,raw):
        count,rem=divmod(len(raw),324)
        if not 1<=count<=256 or rem:raise ValueError('Dimension Prisme invalide')
        self.copy(self.src,np.frombuffer(raw,'u1'))
        self.launch('packDegree',1,arg=count)
        self.call('cuEventRecord',self.completion,self.stream)
        self.call('cuEventSynchronize',self.completion)
        n=c.c_uint32()
        self.call('cuMemcpyDtoH_v2',c.byref(n),self.size,c.c_size_t(4))
        if not 4<=n.value<=len(raw):raise ArithmeticError('Longueur Prisme invalide')
        dst=c.create_string_buffer(n.value)
        self.call('cuMemcpyDtoH_v2',dst,self.packed,c.c_size_t(n.value))
        return dst.raw
    def close(self):
        if not self.context:return
        if self.stream:self.cuda.cuStreamSynchronize(self.stream)
        for graph in self.graphs:self.cuda.cuGraphExecDestroy(graph)
        for ptr in self.allocations:self.cuda.cuMemFree_v2(ptr)
        if self.completion:self.cuda.cuEventDestroy_v2(self.completion)
        if self.module:self.cuda.cuModuleUnload(self.module)
        if self.stream:self.cuda.cuStreamDestroy_v2(self.stream)
        self.cuda.cuCtxPopCurrent_v2(c.byref(P()))
        self.cuda.cuDevicePrimaryCtxRelease_v2(self.device)
        self.context=P()
