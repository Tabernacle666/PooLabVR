#!/usr/bin/env python3
"""CPU model of PTLAS GPU compaction/ABI; not a shader execution test."""
import random
import struct
import unittest

WRITE, UPDATE = 104, 16

def classify(before, after, forced=False):
    # descriptor body, address, active, is MG2 page
    if forced:
        return "write"
    if before[:3] == after[:3]:
        return None
    if before[0] == after[0] and before[2] == after[2] and after[2] and after[3] and before[1] and before[1] != after[1]:
        return "update"
    return "write"

def compact(before, after, forced=()):
    forced=set(forced)
    writes=[i for i in range(len(after)) if classify(before[i],after[i],i in forced)=="write"]
    updates=[i for i in range(len(after)) if classify(before[i],after[i],i in forced)=="update"]
    end=len(after)*WRITE
    assert len(writes)*WRITE <= end-len(updates)*UPDATE
    assert not set(writes)&set(updates)
    base=0x1fffffff0
    a=struct.pack("<IIQQ",0,len(writes),base,WRITE)
    b=struct.pack("<IIQQ",1,len(updates),base+end-len(updates)*UPDATE,UPDATE)
    return writes, updates, [a,b] if writes and updates else [b] if updates else [a]

class Contract(unittest.TestCase):
    def test_noop_and_skipped_generation(self):
        a=[(0,0x1000,True,True)]*100
        b=list(a);b[3]=(0,0x2000,True,True)
        self.assertEqual(compact(a,a)[:2],([],[]))
        self.assertEqual(compact(a,b)[:2],([],[3]))
        self.assertEqual(compact(b,a)[:2],([],[3]))
    def test_force_and_restore(self):
        a=[(0,0x1000,True,True)]*4
        b=[(0,0x2000,True,True),(0,0x3000,True,False),(1,0x1000,True,True),(0,0,False,False)]
        self.assertEqual(compact(a,b,[0])[:2],([0,1,2,3],[]))
    def test_arena_and_address_carry(self):
        rng=random.Random(245)
        for n in range(1,300):
            a=[(0,0x1000,True,True)]*n
            b=[rng.choice([(0,0x1000,True,True),(0,0x2000,True,True),(1,0x1000,True,True)]) for _ in a]
            writes,updates,headers=compact(a,b)
            for header in headers:
                t,count,address,stride=struct.unpack("<IIQQ",header)
                self.assertEqual(stride,UPDATE if t else WRITE)
                self.assertEqual(count,len(updates) if t else len(writes))
                self.assertEqual(address,0x1fffffff0+n*WRITE-len(updates)*UPDATE if t else 0x1fffffff0)
    def test_one_empty_write_header(self):
        a=[(0,0x1000,True,True)]
        self.assertEqual(struct.unpack("<IIQQ",compact(a,a)[2][0])[:2],(0,0))

if __name__=="__main__":
    unittest.main()
