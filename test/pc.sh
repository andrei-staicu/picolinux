#!/bin/bash
# The programs built for user-mode QEMU in a chroot, to try them quickly on a PC. Needs root and qemu-user.
#   test/pc.sh DIR && DIR/run.sh -c 'echo hello'      a shell without -c
#   test/cases.py compare DIR/run.sh
set -e
D=$(cd "$(dirname "$0")" && pwd); O=${1:?directory}; mkdir -p "$O"; O=$(cd "$O" && pwd); R=$O/r; umount "$R/proc" "$R/dev/pts" 2>/dev/null || true
rm -rf "$R"; mkdir -p "$R"/{bin,dev,proc,tmp,etc,root,data/local/bin,mnt,usr/share,lib,lib64}
cat > "$O/start.S" <<'S'
	.syntax unified
	.thumb
	.section .text.start,"ax",%progbits
	.global _start
	.thumb_func
_start:	ldr r0, [sp]
	add r1, sp, #4
	add r2, r1, r0, lsl #2
	add r2, r2, #4
	bl  cmain
	movs r7, #1
	svc 0
	.global sys
	.thumb_func
sys:	cmp r0, #11
	beq qexec
	.global rawsys
	.thumb_func
rawsys:	push {r4-r7, lr}
	mov r7, r0
	mov r0, r1
	mov r1, r2
	mov r2, r3
	ldr r3, [sp, #20]
	ldr r4, [sp, #24]
	ldr r5, [sp, #28]
	svc 0
	pop {r4-r7, pc}
	.global vfork
	.thumb_func
vfork:	mov r3, r7
	movs r7, #190
	svc 0
	mov r7, r3
	bx lr
S
cat > "$O/exec.c" <<'S'
/* execve goes through the emulator's own binary */
#include "pico.h"
long rawsys(long nr, ...);
long qexec(long nr, const char *path, char *const *argv, char *const *envp)
{
	char *a[80], b[128]; int i, k = 0, fd; long r;
	if ((r = rawsys(NR_open, path, 0, 0)) < 0) return r;
	fd = r; r = rawsys(NR_read, fd, b, 100); rawsys(NR_close, fd); b[r > 0 ? r : 0] = 0;
	{ struct stat64 st; rawsys(NR_stat64, path, &st); if (!(st.mode & 0111)) return -13; }
	a[k++] = "qemu-arm";
	if (b[0] == '#' && b[1] == '!') { char *p = b + 2, *q; while (*p == ' ') p++; for (q = p; *q && *q != '\n' && *q != ' '; q++) ; { char *o = *q == ' ' ? q + 1 : NULL; *q = 0; if (o) for (q = o; *q && *q != '\n'; q++) ; *q = 0; a[k++] = "-0"; a[k++] = p; a[k++] = p; if (o) a[k++] = o; } a[k++] = (char *)path; for (i = 1; argv[i]; i++) a[k++] = argv[i]; }
	else if (b[0] == 'b' && b[1] == 'F') { a[k++] = "-0"; a[k++] = argv[0]; a[k++] = "/lib/flat"; a[k++] = (char *)path; for (i = 1; argv[i] && k < 78; i++) a[k++] = argv[i]; }
	else if (b[0] != 0x7f) return -8;
	else { a[k++] = "-0"; a[k++] = argv[0]; a[k++] = (char *)path; for (i = 1; argv[i] && k < 78; i++) a[k++] = argv[i]; }
	a[k] = NULL;
	return rawsys(NR_execve, "/qemu-arm", a, envp);
}
S
cd "$D/../user"
arm-none-eabi-gcc -march=armv7-a -mthumb -mfloat-abi=soft -Os -ffreestanding -fno-builtin -nostdlib -static -fomit-frame-pointer -DVERSION="\"$(sed -n 's,^export VERSION=,,p' ../build.sh)\"" \
	-fno-tree-loop-distribute-patterns -fno-optimize-sibling-calls -ffunction-sections -Wl,--gc-sections,-Ttext=0x10000 -w -DONPC -I. -o "$R/bin/sh" "$O/start.S" "$O/exec.c" \
	lib.c ctl.c tools.c sh.c files.c text.c system.c less.c img.c net.c tls.c edit.c pack.c sftp.c pkg.c daemon.c session.c usual.c mcp.c ../boot/crypto/monocypher.c ../boot/crypto/monocypher-ed25519.c -lgcc
arm-none-eabi-gcc -march=armv7-a -mthumb -mfloat-abi=soft -Os -ffreestanding -fno-builtin -nostdlib -static -fomit-frame-pointer -DONPC -DVERSION=\"\" \
	-fno-tree-loop-distribute-patterns -fno-optimize-sibling-calls -ffunction-sections -Wl,--gc-sections,-Ttext=0x10000 -w -I. -o "$R/bin/weblyne" "$O/start.S" "$O/exec.c" lib.c ctl.c web/weblyne.c -lgcc
arm-none-eabi-gcc -march=armv7-a -mthumb -mfloat-abi=soft -Os -ffreestanding -fno-builtin -nostdlib -static -fomit-frame-pointer -DONPC -DVERSION=\"\" \
	-fno-tree-loop-distribute-patterns -fno-optimize-sibling-calls -ffunction-sections -Wl,--gc-sections,-Ttext=0x10000 -w -I. -o "$R/bin/desktop" "$O/start.S" "$O/exec.c" lib.c ctl.c desk/*.c -lgcc	# test/desktop.py
ln "$R/bin/weblyne" "$R/bin/view"
for a in $(grep -o 'A("[^"]*", [a-z0-9_]*_main' tools.c | grep -v ', other_main' | sed 's/A("\([^"]*\)".*/\1/'); do [ "$a" = sh ] || ln "$R/bin/sh" "$R/bin/$a"; done
cp -r etc share/* "$R/usr/share/"; cp ../picolyne/examples/* "$R/usr/share/examples/"; cp etc/* "$R/etc/"; gzip -9nc man.txt > "$R/usr/share/man.gz"; ln -s bin "$R/sbin"; ln -s ../bin "$R/usr/bin"; ln -s /data/local "$R/usr/local"
Q=$(which qemu-arm); cp "$Q" "$R/"; for l in $(ldd "$Q" | grep -o '/[^ ]*'); do case $l in */ld-*) mkdir -p "$R$(dirname $l)"; cp -L $l "$R$l";; *) cp -L $l "$R/lib/";; esac; done
mount -t proc proc "$R/proc" || true; mkdir "$R/dev/pts"; mount -t devpts -o newinstance,ptmxmode=0666,mode=620 devpts "$R/dev/pts" && ln -s pts/ptmx "$R/dev/ptmx"; for n in null,1,3 zero,1,5 tty,5,0 urandom,1,9; do IFS=, read a b c <<< $n; mknod -m 666 "$R/dev/$a" c $b $c; done
cat > "$O/run.sh" <<S
#!/bin/bash
exec env -i PATH=/usr/local/bin:/bin HOME=/root USER=root TERM=xterm-256color LD_LIBRARY_PATH=/lib $(which chroot) $R /qemu-arm -0 sh /bin/sh "\$@"
S
chmod +x "$O/run.sh"
