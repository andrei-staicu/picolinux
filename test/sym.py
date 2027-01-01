# collapses a PC trace into function names
import subprocess,sys,bisect
import os
elf=os.environ.get('LINUX', os.path.dirname(os.path.abspath(__file__)) + '/../../src/linux') + '/vmlinux'
s=sorted((int(l.split()[0],16),l.split()[2]) for l in subprocess.check_output(['arm-none-eabi-nm','-n',elf],text=True).splitlines() if len(l.split())==3 and l.split()[1] in 'tTwW')
k=[a for a,_ in s]; last=None; out=[]
for l in open(sys.argv[1]):
    a=int(l,16); i=bisect.bisect_right(k,a)-1; n=s[i][1] if 0x10080000<=a<0x10180000 else hex(a)
    if n!=last: out.append(f'{a:08x} {n}'); last=n
print('\n'.join(out[-int(sys.argv[2]):]))
