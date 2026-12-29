"""Lossless P4 storage. A block always expands to the original R4 packet."""
from collections import Counter
import heapq
import struct

END=struct.pack('<I',4265992192)
WORD=struct.Struct('<I')
PAIR=struct.Struct('<HH')

def dictionary(unique):
    # The high byte often repeats (same scale/profile or low frequency).
    # Store the tree once per degree. Leaves are bytes, node IDs start at 256.
    hist=Counter(b''.join(p[7::4] for p in unique))
    heap=[(n,v) for v,n in hist.items()]
    heapq.heapify(heap)
    paths={v:(0,0) for v in hist}
    nodes=[]
    while len(heap)>1:
        a,u=heapq.heappop(heap)
        b,v=heapq.heappop(heap)
        heapq.heappush(heap,(a+b,256+len(nodes)))
        nodes.append((u,v))
    root=heap[0][1] if heap else 0
    paths[root]=(0,0)
    for i in reversed(range(len(nodes))):
        code,bits=paths[256+i]
        for side,v in enumerate(nodes[i]):
            paths[v]=(code|(side<<bits),bits+1)
    return struct.pack('<H',root)+b''.join(PAIR.pack(*t) for t in nodes),paths

def pack(raw):
    if not raw or len(raw)%324:raise ValueError('Paquets R4 incomplets')
    raw=bytes(raw)
    packets=[]
    for i in range(0,len(raw),324):
        p=raw[i:i+324]
        while len(p)>4 and p.endswith(END):p=p[:-4]
        packets.append(p)
    unique=dict.fromkeys(packets)
    if len(unique)==1 and len(packets[0])==4:return packets[0]
    tree,paths=dictionary(unique)
    index=bytearray(4*len(packets))
    data=bytearray(tree)
    for p in unique:
        count=len(p)//4-1
        unique[p]=len(index)+len(data)+(count<<24)
        data.extend(p[:4])
        code=bits=0
        for i in range(4,len(p),4):
            data.extend(p[i:i+3])
            token,n=paths[p[i+3]]
            code|=token<<bits
            bits+=n
        data.extend(code.to_bytes((bits+7)//8,'little'))
    for j,p in enumerate(packets):WORD.pack_into(index,j*4,unique[p])
    return bytes(index+data) if len(index)+len(data)<len(raw) else raw

def expand(blob,count):
    if len(blob)==324*count:return blob
    if len(blob)==4:return (blob+END*80)*count
    base=count*4
    root=struct.unpack_from('<H',blob,base)[0]
    tree=base+2
    if root>510:raise ValueError('Arbre P4 invalide')
    start=tree+max(0,root-255)*4
    output=bytearray()
    for i in range(count):
        ref=WORD.unpack_from(blob,i*4)[0]
        n,at=ref>>24,ref&0xffffff
        if n>80 or at<start or at+4+3*n>len(blob):raise ValueError('Index P4 invalide')
        output.extend(blob[at:at+4])
        at+=4
        bit=8*(at+3*n)
        for j in range(n):
            output.extend(blob[at:at+3])
            at+=3
            v=root
            while v>=256:
                side=(blob[bit//8]>>(bit%8))&1
                bit+=1
                child=PAIR.unpack_from(blob,tree+(v-256)*4)[side]
                if child>=v:raise ValueError('Cycle P4')
                v=child
            output.append(v)
        output.extend(END*(80-n))
    return bytes(output)
