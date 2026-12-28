#!/bin/bash
# The parsers that meet data from outside, built for this PC with the checks for addresses and undefined behaviour, against
# changed inputs:  test/fuzz/run.sh [SECONDS EACH] [SEED] [NAME..]      needs gcc, python3 and the lwIP of pico-sdk
#   up    a .up file: its head, the unpacker, the record for the boot stage, the search for its pieces in /data
#   net   core 1 as a whole with the real lwIP: frames, DHCP and names for guests, requests for the page, SSH, calls, servers
#   user  img, digit and tar, which read what others send
D=$(cd "$(dirname "$0")" && pwd); W=$(mktemp -d); S=${1:-30}; SEED=${2:-1}; shift 2; bad=0; LW=$D/../../../src/pico-sdk/lib/lwip/src
F="-O1 -g -w -fsanitize=address,undefined -fno-sanitize-recover=undefined -fsanitize-coverage=trace-pc -DNETSIM -Wno-pointer-to-int-cast -I$W -I$D -I$D/../../kernel -I$D/../../boot"; export ASAN_OPTIONS=detect_leaks=0
mkdir -p $W/pico $W/hardware/structs; for h in pico/stdlib pico/rand pico/cyw43_arch hardware/{flash,sync,watchdog,adc,dma} hardware/structs/{watchdog,psm}; do echo '#include "stub.h"' > $W/$h.h; done
python3 "$D/seeds.py" $W; cd $W
go() { echo "$1:"; ( ./$1 $S $SEED ) || { bad=1; cp crash.* ${TMPDIR:-/tmp}/ 2> /dev/null; }; }
gcc -O1 -w -c $D/main.c || exit 1
for t in ${*:-up net user}; do case $t in
up) gcc $F -fno-sanitize=alignment -include seeds_up.h $D/up.c -c -o up.o && gcc $F -fno-sanitize=alignment -fno-builtin $D/upuser.c -c -o upuser.o && gcc $F up.o upuser.o main.o $D/../../boot/crypto/*.c -o up && go up ;;
net) mkdir -p $W/arch; echo '#include "lwip_opts.h"' > $W/lwipopts.h; printf '#include <stdint.h>\n#include <stdio.h>\n#include <stdlib.h>\n#define LWIP_NO_CTYPE_H 0\n' > $W/arch/cc.h
	gcc ${F/-DNETSIM/-DNETSIM -include seeds_net.h} -fno-sanitize=alignment -I$LW/include $D/net.c -c -o net.o && gcc $F -fno-sanitize=alignment -I$LW/include $D/../../boot/{ssh,ap}.c $D/../../boot/crypto/*.c $LW/core/{def,dns,inet_chksum,init,ip,mem,memp,netif,pbuf,tcp,tcp_in,tcp_out,timeouts,udp}.c $LW/core/ipv4/{acd,dhcp,etharp,icmp,igmp,ip4,ip4_addr}.c $LW/netif/ethernet.c $LW/apps/{mdns/*,sntp/sntp}.c -c 2> net.err && gcc $F net.o ssh.o ap.o monocypher*.o def.o dns.o inet_chksum.o init.o ip.o mem.o memp.o netif.o pbuf.o tcp.o tcp_in.o tcp_out.o timeouts.o udp.o acd.o dhcp.o etharp.o icmp.o igmp.o ip4.o ip4_addr.o ethernet.o mdns*.o sntp.o main.o -o net && go net || { cat net.err | head -20; bad=1; } ;;
user) gcc $F -fno-sanitize=integer-divide-by-zero,shift-base -fno-builtin -include seeds_user.h $D/user.c -c -o user.o && gcc $F -fno-sanitize=alignment,shift-base -fno-builtin $D/usertar.c -c -o usertar.o && gcc $F user.o usertar.o main.o -o user && go user ;;	# the M33 divides by 0 and moves bits out at the top without a word
esac; done; rm -rf $W; exit $bad
