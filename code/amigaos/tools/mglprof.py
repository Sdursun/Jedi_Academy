import collections,re,bisect,sys
pcs=collections.Counter(); tot=0
for l in open(sys.argv[1]):
    p=l.split()
    if l.startswith('#') or len(p)<2: continue
    tot+=1
    if p[0]=='x':
        a=int(p[1],16)
        if 0x0df2b000<=a<0x0df7a000: pcs[a]+=1
starts=[0x0df2b000]; prev=''
for l in open('minigl.dis'):
    m=re.match(r'\s*([0-9a-f]+):\s+(?:[0-9a-f]{4} )+\s*(\S+)',l)
    if not m: continue
    a=int(m.group(1),16); op=m.group(2)
    if prev in ('rts','rte','rtd'): starts.append(a)
    prev=op
starts.sort()
f=collections.Counter()
for a,n in pcs.items():
    f[starts[bisect.bisect_right(starts,a)-1]]+=n
print('samples in the library',sum(pcs.values()),'= %.1f%%'%(100*sum(pcs.values())/tot))
for s,n in f.most_common(int(sys.argv[2]) if len(sys.argv)>2 else 22):
    i=bisect.bisect_right(starts,s); e=starts[i] if i<len(starts) else 0
    print('%08x-%08x (%5d bytes) %5.2f%%'%(s,e,e-s,100*n/tot))
