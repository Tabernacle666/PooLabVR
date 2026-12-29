"""Ordered GPU batches. The host only packs inputs and commits complete packets."""
import struct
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
        self.running=0
    def open(self,tick):
        self.device=GPU(self.ptx)
        tick()
        packet,=self.device.run([witness()],tick)
        if packet!=WITNESS:
            if len(packet)!=len(WITNESS):
                raise ArithmeticError(f'Témoin CUDA de Prisme incomplet ({len(packet)} octets).')
            i=next(j for j,(a,b) in enumerate(zip(packet,WITNESS)) if a!=b)//4
            where=f'instruction {i}' if i else 'altitude moyenne'
            got=struct.unpack_from('<I',packet,4*i)[0]
            expected=struct.unpack_from('<I',WITNESS,4*i)[0]
            raise ArithmeticError(f'Écart du témoin Prisme à l’{where}. '
                                  f'CUDA {got:08X}, laboratoire {expected:08X}. Aucun bloc publié.')
        self.checked=True
    def fit(self,a,tick):
        return next(self.many([a],tick))
    def many(self,blocks,tick):
        # Compare the entire padded grid. No approximate matches, no hash
        # collisions, and no change to the order of committed checkpoints.
        pending=[]
        batch=[]
        cache={}
        def flush():
            if batch:
                self.running=len(batch)
                tick()
                packets=self.device.run(batch,tick)
                self.running=0
                if len(packets)!=len(batch):raise ArithmeticError('Lot CUDA incomplet')
                for grid,packet in zip(batch,packets,strict=True):cache[grid.tobytes()]=packet
            for key in pending:yield cache[key]
            pending.clear()
            batch.clear()
        for a in blocks:
            if a.min()==a.max():
                packet=struct.pack('<f',a[0,0])+struct.pack('<I',lab.E)*80
                if not pending:yield packet
                else:
                    cache[packet]=packet
                    pending.append(packet)
                continue
            tick()
            if self.device is None:self.open(tick)
            grid=np.pad(a,((0,144-len(a)),(0,144-a.shape[1])),mode='edge')
            key=grid.tobytes()
            if key not in cache:
                cache[key]=None
                batch.append(grid)
            pending.append(key)
            if len(batch)==self.device.capacity:yield from flush()
        yield from flush()
    def close(self):
        if self.device is not None:self.device.close()
