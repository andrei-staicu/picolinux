import socket,struct,time
s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM); s.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1); s.bind(('0.0.0.0',123))
while 1:
    d,a=s.recvfrom(100); t=time.time()+2208988800; T=struct.pack('>II',int(t),int(t%1*2**32))
    s.sendto(bytes([0x24,1,4,0xec])+b'\0'*8+b'GPS\0'+T+d[40:48]+T+T,a)
