"""Ordered GPU batches. The host only packs inputs and commits complete packets."""
import struct
import time
import numpy as np
import essai as lab
from ajuste import refine
from cuda324 import GPU

# Generated offline by reference(witness().astype(float), ...). The diagnostic
# uses no user data and does not redo the pursuit on the CPU during a bake.
WITNESS=bytes.fromhex(
    'be6249431bd99000dcd401000250200151cbb001114bfb03e04a020021c96b032ec9fc03'
    '64d677bcd6c86c0326c86707e8cedec4b247f6070bf9ccbfe47db5c209478b04296b45bb'
    '21a31bb9a8f2e7c34335a7b1bf84fec32545fa035244f20b16448c043471b0c271c3620b'
    'e4c35e0fc3aef6f669aba6bc7a43ed0f75c5959df67f4db6685b2af637cc7cbac79deabf'
    'bde3f1c2f5c1630b524187083dc1f80720ad87fdfabc3dab22338bbeaf871ea7248e67b1'
    'fcf009c11441610b494158132141f10bfac0c416bab5069b25c28a041381d4bf91733e8c'
    'c4c218b9d82280908cc3b2016f3062ad5cc0cd0e5dc0bb1ec63331e453c0591332404f1b'
    '34cd9b9015c0d20ae62e3e8c00c055170c40531785bc04acc86b46fb08c0c912d1c8ffab'
    'ff4de1a3b7bff30b633fe913059c7dc3028355c10b91ad9fc6c479affd8050efe23e4a1f'
)

def witness():
    y,x=np.indices((144,144))
    return ((x*x+3*y*y+x*y)//144-((x*5-y*3)%127)+((y+x*x//144>100)*65)).astype('<i2')

def reference(z,tick):
    buf=struct.pack('<f',z.mean())
    r=z-struct.unpack('<f',buf)[0]
    for step in range(80):
        tick()
        gain,w=max(lab.choose(r,t) for t in (1,2,4,8))
        if gain<=0:
            buf+=struct.pack('<I',lab.E)*(80-step)
            break
        f,c=lab.basis(w)
        r-=f*c
        buf+=struct.pack('<I',w)
    return refine(z,buf)

class Encoder:
    def __init__(self,ptx):
        self.ptx=ptx
        self.device=None
        self.checked=False
        self.batches=self.advanced=0
        self.batch_time=0.
        self.processed=0
        self.running=0
    def open(self,tick):
        self.device=GPU(self.ptx)
        try:self.validate(tick)
        except BaseException:
            # An interrupted calibration must never leave an unchecked device
            # available to the next destination.
            failed,self.device=self.device,None
            if hasattr(failed,'close'):failed.close()
            raise
    def validate(self,tick):
        tick()
        sample=witness()
        self.device.tune(sample,tick)
        packet,=self.device.run([sample],tick)
        if packet!=WITNESS and self.device.axes!=('columns','rows'):
            print('Prisme FFT : reprise du témoin sur les noyaux originaux',flush=True)
            self.device.original()
            packet,=self.device.run([sample],tick)
        if packet!=WITNESS:
            if len(packet)!=len(WITNESS):
                raise ArithmeticError(f'Témoin CUDA de Prisme incomplet ({len(packet)} octets).')
            i=next(j for j,(a,b) in enumerate(zip(packet,WITNESS)) if a!=b)//4
            where=f'instruction {i}' if i else 'altitude moyenne'
            got=struct.unpack_from('<I',packet,4*i)[0]
            expected=struct.unpack_from('<I',WITNESS,4*i)[0]
            raise ArithmeticError(f'Écart du témoin Prisme à l’{where}. '
                                  f'CUDA {got:08X}, laboratoire {expected:08X}. Aucun bloc publié.')
        if hasattr(self.device,'challenge'):
            # A deterministic independent decode of each pass on the creator's
            # GPU, before a single live proposal is eligible for publication.
            from live import waves
            prior=waves([sample.tobytes()])
            def error(raw):
                r=lab.decode(raw)-sample
                return float(np.abs(r).sum()),float((r*r).sum())
            for name in ('bell','line','arc','adjust','exact'):
                tick()
                exact=name=='exact'
                ref=WITNESS if exact else None
                result,_=self.device.challenge(name,sample[None],prior,[(144,144)],ref)
                candidate,=result
                old=error(prior)
                new=error(candidate)
                if not np.isfinite(new).all() or (new>min(old,error(ref)) if exact else
                       (new[0]>old[0] or new[1]>old[1])):
                    raise ArithmeticError(f'Prisme : contrôle de progression invalide ({name})')
                prior=candidate
        self.checked=True
    def fit(self,a,tick):
        return next(self.many([a],tick))
    @staticmethod
    def prepare(z):
        # Pad the native tile once. Each key is either an exact finished
        # constant packet or the full 144 by 144 int16 input, never a digest.
        h,w=z.shape
        ny,nx=(h+143)//144,(w+143)//144
        padded=np.pad(z,((0,ny*144-h),(0,nx*144-w)),mode='edge')
        grids=padded.reshape(ny,144,nx,144).transpose(0,2,1,3).reshape(-1,144*144)
        flat=grids.min(axis=1)==grids.max(axis=1)
        end=struct.pack('<I',lab.E)*80
        return [struct.pack('<f',a[0])+end if same else a.tobytes()
                for a,same in zip(grids,flat,strict=True)]
    def many(self,blocks,tick):
        keys=[self.prepare(a)[0] for a in blocks]
        yield from self.prepared(keys,tick)
    def prepared(self,keys,tick,borrow=None):
        # CUDA lanes are independent. Use the otherwise idle lanes of the
        # last launch only if the next tile is already fully prepared.
        pending=[]
        batch=[]
        cache={}
        def add(key):
            if len(key)!=324 and key not in cache:
                cache[key]=None
                batch.append(key)
        def result(key):
            return key if len(key)==324 else cache[key]
        def flush(final):
            extra=[]
            if batch:
                if final and borrow and len(batch)<self.device.capacity:
                    more,save=borrow()
                    for key in more:
                        add(key)
                        extra.append(key)
                        if len(batch)==self.device.capacity:break
                self.running=len(batch)
                try:
                    tick()
                    grids=np.frombuffer(b''.join(batch),dtype='<i2').reshape(-1,144,144)
                    start=time.perf_counter()
                    packets=self.device.run(grids,tick)
                    self.batch_time+=time.perf_counter()-start
                finally:self.running=0
                self.batches+=1
                self.processed+=len(batch)
                if len(packets)!=len(batch):raise ArithmeticError('Lot CUDA incomplet')
                for key,packet in zip(batch,packets,strict=True):cache[key]=packet
                if extra:
                    save([result(key) for key in extra])
                    self.advanced+=len(extra)
            for key in pending:yield result(key)
            pending.clear()
            batch.clear()
        for key in keys:
            if len(key)==324 and not pending:
                yield key
                continue
            if len(key)!=324:
                if self.device is None:self.open(tick)
                add(key)
            pending.append(key)
            if batch and len(batch)==self.device.capacity:yield from flush(False)
        yield from flush(True)
    def close(self):
        if self.device is not None:self.device.close()
