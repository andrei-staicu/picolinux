#!/bin/bash
# Who holds kernel memory? live.sh UF2 SCRIPT
D=$(cd "$(dirname "$0")" && pwd); L=${LINUX:-$D/../../src/linux}
H=$(arm-none-eabi-nm $L/vmlinux | awk '$3~/^(__kmalloc_noprof|__kmalloc_node_noprof|__kmalloc_cache_noprof|__kmalloc_cache_node_noprof|__kmalloc_node_track_caller_noprof|kmem_cache_alloc_noprof|kmem_cache_alloc_lru_noprof|kmem_cache_alloc_node_noprof|kfree|kmem_cache_free)$/{printf "%s%s:%s",(n++?",":""),$1,$3}')
LIVE=$H SZOFF=${SZOFF:-8} "$D/run.sh" $1 $2 90 > /tmp/live.out 2>&1
python3 - "$L" <<'E2'
import sys,subprocess,collections,bisect
L=sys.argv[1]
s=sorted((int(l.split()[0],16),l.split()[2]) for l in subprocess.check_output(['arm-none-eabi-nm','-n',L+'/vmlinux'],text=True).splitlines() if len(l.split())==3 and l.split()[1] in 'tTwW')
k=[a for a,_ in s]; f=lambda x:s[bisect.bisect_right(k,int(x,16))-1][1].replace('.constprop.0','')
skip={'kstrdup','kstrdup_const','kvasprintf','kvasprintf_const','kobject_set_name_vargs','__kvmalloc_node_noprof','kmemdup_noprof','kasprintf','kmalloc_array_noprof','dev_set_name','kobject_add','kobject_add_varg','kmem_cache_alloc_noprof','__kmalloc_noprof','kzalloc_noprof','kobject_init_and_add'}
def bucket(n):
    for b in (32,64,96,128,192,256,512,1024,2048,4096,8192,16384):
        if n<=b: return b
    return n
c=collections.Counter(); n=collections.Counter(); tot=0
for l in open('/tmp/live.txt'):
    p=l.split(); sz=int(p[2]); b=sz if p[1].startswith('kmem') else bucket(sz)
    ch=[f(x) for x in p[3:]]; w=[x for x in ch if x not in skip][:3]
    key=(b,' < '.join(w)); c[key]+=b; n[key]+=1; tot+=b
print('live bytes',tot,'objects',sum(n.values()))
for (b,w),v in c.most_common(75): print(f'{v:6} {n[(b,w)]:4} x {b:5}  {w}')
E2
