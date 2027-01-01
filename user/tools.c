/* the board's own hardware, scp, dd, help and the table of commands */
#include "pico.h"
/* Buffers overlap the shell's: a process is one or the other. */
#define buf scratch
#define BUF 1024
static u32 field(const char *k) { char *p = strstr(buf, k); if (!p) return 0; p += strlen(k); while (*p == ' ' || *p == ':' || *p == '\t') p++; return num(p, NULL); }
/* scp FILE [USER@]HOST:[PATH] and back, by way of `ssh HOST cat`, which every computer with a shell understands */
static const char *remote(const char *s) { const char *p; for (p = s; *p && *p != '/'; p++) if (*p == ':') return p; return NULL; }
static int copy_(int c, char **v)
{
	const char *a[2] = { NULL, NULL }, *w[12], *from, *to, *r, *n, *p; char *const cmd = scratch, *const host = scratch + 700, *const file = scratch + 900; int i, k = 0, fd, up, st = 0, pid; struct stat64 s; u32 l;
	opts(&c, &v, "P:i:qpr", a); if (c != 2 || !!remote(v[0]) == !!remote(v[1])) { ps("usage: scp [-P PORT] [-i KEY] FILE [USER@]HOST:[PATH]\n       scp [-P PORT] [-i KEY] [USER@]HOST:PATH FILE\n"); return 1; }
	from = v[0]; to = v[1]; up = remote(to) != NULL; r = up ? to : from; p = remote(r); l = p - r; if (l > 90 || strlen(p) > 200 || strchr(p, '\'')) return fail(r, 36);
	memcpy(host, r, l); host[l] = 0; p++; for (n = r = up ? from : p; *r; r++) if (*r == '/' && r[1]) n = r + 1;
	if (up && ((fd = sys(NR_open, from, 0, 0)) < 0 || sys(197, fd, &s) < 0 || ISDIR(s.mode))) return fail(from, fd < 0 ? fd : 21);
	if (!up) { l = strlen(to); if (l + strlen(n) > 200) return fail(to, 36); memcpy(file, to, l + 1); if (sys(NR_stat64, to, &s) >= 0 && ISDIR(s.mode)) file[l] = '/', memcpy(file + l + 1, n, strlen(n) + 1); if ((fd = sys(NR_open, file, 01101, 0644)) < 0) return fail(file, fd); }
	#define ADD(x) do { const char *q = x; while (*q) *(char *)r++ = *q++; } while (0)
	r = cmd; if (up) { ADD("f='"); ADD(*p ? p : "."); ADD("'; [ -d \"$f\" ] && f=\"$f/"); if (strlen(n) > 100 || strchr(n, '"') || strchr(n, '$') || strchr(n, '`')) return fail(n, 22); ADD(n); ADD("\"; cat > \"$f\""); } else { ADD("cat '"); ADD(p); ADD("'"); } *(char *)r = 0;
	w[k++] = "ssh"; w[k++] = "-T"; if (a[0]) w[k++] = "-p", w[k++] = a[0]; if (a[1]) w[k++] = "-i", w[k++] = a[1]; w[k++] = host; w[k++] = cmd; w[k] = NULL; (void)i;
	if (!(pid = vfork())) { sys(NR_dup2, fd, up ? 0 : 1); sys(NR_execve, "/bin/ssh", w, environ); sys(NR_exit, 127); }
	while (sys(NR_wait4, pid, &st, 0, 0) == -4) ;
	if (st && !up) sys(NR_unlink, file); return st ? 1 : 0;
}
/* The far end of `scp -O`: one line per file, and a zero byte as the answer to everything. */
static int ack(void) { u8 c = 1; return sys(NR_read, 0, &c, 1) == 1 && !c ? 0 : -1; }
int scp_main(int c, char **v)
{
	char *const l = scratch, *const path = scratch + 256, *p, *q; int i = 1, k, sink = 0, fd, ret = 0; long r; u32 n, left; struct stat64 st;
	for (; i < c && v[i][0] == '-'; i++) if (strchr(v[i], 't')) sink = 1; else if (strchr(v[i], 'f')) sink = 2;
	if (!sink || i >= c) return copy_(c, v);
	if (sink == 2) {
		if (ack()) return 1;
		for (; i < c; i++) {
			if ((fd = sys(NR_open, v[i], 0, 0)) < 0 || sys(NR_stat64, v[i], &st) < 0 || ISDIR(st.mode)) { pf("\1scp: %s: not a readable file\n", v[i]); flush(); ret = 1; if (fd >= 0) sys(NR_close, fd); continue; }
			for (p = q = v[i]; *q; q++) if (*q == '/') p = q + 1;
			pf("C0644 %u %s\n", (u32)st.size, p); flush(); if (ack()) return 1;
			for (left = st.size; left && (r = sys(NR_read, fd, buf, left > BUF ? BUF : left)) > 0; left -= r) if (sys(NR_write, 1, buf, r) != r) return 1;
			sys(NR_close, fd); sys(NR_write, 1, "", 1); if (left || ack()) return 1;
		}
		return ret;
	}
	sys(NR_write, 1, "", 1);
	for (;;) {
		for (k = 0; k < 250 && sys(NR_read, 0, l + k, 1) == 1 && l[k] != '\n'; k++) ;
		if (!k) return ret;
		l[k] = 0;
		if (l[0] == 'T') { sys(NR_write, 1, "", 1); continue; }
		if (l[0] != 'C' || !(p = strchr(l, ' ')) || !(q = strchr(p + 1, ' '))) { ps("\1scp: only files\n"); return 1; }
		n = num(p + 1, NULL); r = sys(NR_stat64, v[i], &st); k = strlen(v[i]); if (k + strlen(q) > 250) return 1;
		memcpy(path, v[i], k + 1); if (r >= 0 && ISDIR(st.mode)) { path[k] = '/'; memcpy(path + k + 1, q + 1, strlen(q)); }
		if ((fd = sys(NR_open, path, 01101, 0644)) < 0) { pf("\1scp: %s cannot be written; use /root or /tmp\n", path); flush(); ret = 1; continue; }
		sys(NR_write, 1, "", 1);
		for (left = n, r = 0; left; left -= k) { if ((k = sys(NR_read, 0, buf, left > BUF ? BUF : left)) <= 0) return 1; if (r >= 0) r = sys(NR_write, fd, buf, k); }
		sys(NR_close, fd); ack();
		if (r < 0) { pf("\1scp: %s: no space left\n", path); flush(); ret = 1; } else sys(NR_write, 1, "", 1);
	}
}
/* ---- hardware: no MMU, so registers are directly reachable ---- */
#define SIO 0xd0000000u
#define IO_BANK0 0x40028000u
#define PADS_BANK0 0x40038000u
#define ADC 0x400a0000u
#define SENSOR (R32(0x40000004) & 1 ? 4 : 8)	/* the temperature: channel 4 of an RP2350A (Pico 2 W), 8 of the bigger RP2350B */
#define RESETS 0x40020000u
#define SETB 0x2000u
#define CLRB 0x3000u
/* All pins as they are. An input with a pull-down sticks at 2 V on the first RP2350 (A2, erratum E9) until its input buffer is off for a moment. */
u32 levels(void)
{
	u32 p, m = 0, s; for (p = 0; p < 29; p++) if ((p < 23 || p > 25) && (R32(PADS_BANK0 + 4 + p * 4) & 0x4c) == 0x44 && !(R32(SIO + 0x30) >> p & 1)) m |= 1u << p, R32(PADS_BANK0 + CLRB + 4 + p * 4) = 0x40;
	if (m) { s = R32(0x400b0028); while (R32(0x400b0028) - s < 10) ; for (p = 0; p < 29; p++) if (m >> p & 1) R32(PADS_BANK0 + SETB + 4 + p * 4) = 0x40; s = R32(0x400b0028); while (R32(0x400b0028) - s < 2) ; }
	return R32(SIO + 4);
}
int gpio_main(int c, char **v)
{
	static const char f[] = "hstx\0 spi\0  uart\0 i2c\0  pwm\0  sio\0  pio0\0 pio1\0 pio2\0 clk\0  usb\0  uart2";
	u32 p, i;
	if (c < 2) {
		u32 in = levels(), oe = R32(SIO + 0x30);
		for (i = 0; i < 29; i++) {
			u32 fn = R32(IO_BANK0 + i * 8 + 4) & 31;
			if (i > 22 && i < 26) continue;	/* wired to the radio */
			pf("GP%-2u %-5s %-3s %u%s", i, fn < 12 ? f + 6 * fn : "-", oe >> i & 1 ? "out" : "in", in >> i & 1, i % 3 == 2 ? "\n" : "    ");
		}
		pc('\n'); return 0;
	}
	p = num(v[1], NULL);
	if (p > 28 || (p > 22 && p < 26)) return bad("the pin must be 0-22 or 26-28");
	if (c > 2 && (v[2][0] == '0' || v[2][0] == '1')) {
		R32(SIO + (v[2][0] == '1' ? 0x18 : 0x20)) = 1u << p;
		R32(SIO + 0x38) = 1u << p;
		R32(PADS_BANK0 + 4 + p * 4) = 0x52;
		R32(IO_BANK0 + p * 8 + 4) = 5;
		return 0;
	}
	if (c > 2) {	/* in | up | down */
		R32(SIO + 0x40) = 1u << p;
		R32(PADS_BANK0 + 4 + p * 4) = 0x52 | (v[2][0] == 'u' ? 8 : v[2][0] == 'd' ? 4 : 0);
		R32(IO_BANK0 + p * 8 + 4) = 5;
		nap(1);
	}
	pf("%u\n", levels() >> p & 1);
	return 0;
}
u32 adc(u32 ch)
{
	u32 i, n = 1000000, s = 0;
	R32(RESETS + CLRB) = 1;			/* release ADC from reset */
	while (!(R32(RESETS + 8) & 1) && n--) ;
	for (i = 0; i < 16; i++) {
		R32(ADC) = 1 | 2 | ch << 12;	/* EN | TS_EN | AINSEL */
		for (n = 100000; !(R32(ADC) & 1 << 8) && n; n--) ;
		R32(ADC + SETB) = 1 << 2;	/* START_ONCE */
		for (n = 100000; !(R32(ADC) & 1 << 8) && n; n--) ;
		s += R32(ADC + 4) & 4095;
	}
	return s / 16;
}
int centi(void)	/* chip temperature in 1/100 C */
{
	/* T = 27 - (V - 0.706) / 0.001721, V = raw * 3.3 / 4096 */
	u32 ch = SENSOR;
	adc(ch);		/* first burst settles the sensor */
	return 2700 - ((int)(adc(ch) * 805664 / 1000) - 706000) * 100 / 1721;
}
int temp_main(int c, char **v)
{
	int t = centi();
	pf("%s%d.%d%s\n", t < 0 ? "-" : "", (t < 0 ? -t : t) / 100, (t < 0 ? -t : t) / 10 % 10, c > 1 && !strcmp(v[1], "-n") ? "" : " C");
	return 0;
}
int adc_main(int c, char **v)
{
	u32 ch = c > 1 ? num(v[1], NULL) : 99, r;
	if (ch > 2) return usage();
	R32(PADS_BANK0 + 4 + (26 + ch) * 4) = 0x80;	/* output off, input off, no pulls */
	r = adc(ch); pf("%u  %u mV\n", r, r * 3300 / 4096); return 0;
}
static volatile u32 touched;
static void denied(int sig)	/* the memory protection, or no device, stopped peek or poke; without this it would be a crash */
{
	(void)sig; flush(); ofd = 2;
	pf("%s: %08x: %s\n", me, touched, touched >> 28 == 2 ? "this memory belongs to the kernel and to other programs" : "nothing answers there, or it is not for you");
	flush(); sys(NR_exit, 1);
}
static void careful(void) { u32 sa[5] = { (u32)denied }; sys(NR_sigaction, 11, sa, 0, 8); sys(NR_sigaction, 7, sa, 0, 8); }
int peek_main(int c, char **v)
{
	u32 a, n = 1, x; if (c < 2) return usage();
	a = num(v[1], NULL) & ~3u; if (c > 2) n = num(v[2], NULL);
	careful(); for (; n--; a += 4) { touched = a; x = R32(a); pf("%08x: %08x\n", a, x); }
	return 0;
}
int poke_main(int c, char **v)
{ if (c != 3) return usage(); careful(); touched = num(v[1], NULL) & ~3u; R32(touched) = num(v[2], NULL); __asm__ volatile("dsb"); return 0; }
int led_main(int c, char **v)
{
	int r; if (c != 2) return usage();
	r = pico(!strcmp(v[1], "on") || v[1][0] == '1' ? "led 1" : v[1][0] == 't' ? "led t" : "led 0", NULL, 0);
	return r < 0 ? fail("led", r) : 0;
}
/* button [wait]: the BOOTSEL button, the only one on the board */
static int pressed(void) { char r[4]; long e = pico("button", r, 2); return e < 0 ? e : r[0] == '1'; }
int button_main(int c, char **v)
{
	int r = pressed(), armed = r == 0; (void)v;
	if (r < 0) return fail("button", r);
	if (c < 2) { ps(r ? "pressed\n" : "released\n"); return !r; }
	while (!(armed && r > 0)) { nap(20); if (!(r = pressed())) armed = 1; }
	return 0;
}
/* crash [stack|jump|write|kernel]: checks that a broken program cannot take the system down */
static int __attribute__((noinline)) deep(int n) { volatile char b[200]; b[n % 200] = n; return n > 100000 ? b[0] : deep(n + 1) + b[n % 200]; }
int crash_main(int c, char **v)
{
	if (c > 1 && v[1][0] == 's') return deep(1);
	if (c > 1 && v[1][0] == 'j') ((void (*)(void))0x60000001)();
	if (c > 1 && v[1][0] == 'w') R32(0x60000000) = 1;
	if (c > 1 && v[1][0] == 'k') return R32(0x20000100) & 0;	/* memory of the kernel: out of reach */
	return R32(0x60000000);
}
/* dd: if= of= bs= count= skip= seek= conv=notrunc status=none */
static u32 sized(const char *s) { u32 n = num(s, &s); return *s == 'k' || *s == 'K' ? n * 1024 : *s == 'M' ? n * 1048576 : n; }
int dd_main(int c, char **v)
{
	const char *in = NULL, *out = NULL; u32 bs = 512, count = ~0u, skip = 0, seek = 0, full = 0, part = 0, bytes = 0, keep = 0, quiet = 0, ms; int i, a = 0, b = 1; long r = 0, n; char *m; struct ts t0, t1;
	for (i = 1; i < c; i++) {
		char *e = strchr(v[i], '='); u32 l; if (!e) return usage();
		l = e - v[i]; e++;
		if (!strncmp(v[i], "if", l)) in = e; else if (!strncmp(v[i], "of", l)) out = e; else if (!strncmp(v[i], "bs", l)) bs = sized(e); else if (!strncmp(v[i], "count", l)) count = sized(e);
		else if (!strncmp(v[i], "skip", l)) skip = sized(e); else if (!strncmp(v[i], "seek", l)) seek = sized(e); else if (!strncmp(v[i], "conv", l)) keep = strstr(e, "notrunc") != NULL; else if (!strncmp(v[i], "status", l)) quiet = !strcmp(e, "none"); else return usage();
	}
	if (!bs) return usage();
	m = (char *)sys(NR_mmap2, 0, bs, 3, 0x22, -1, 0); if (BADPTR(m)) return fail("bs", 12);
	if (in && (a = sys(NR_open, in, 0, 0)) < 0) return fail(in, a);
	if (out && (b = sys(NR_open, out, 0101 | (keep || seek ? 0 : 01000), 0644)) < 0) return fail(out, b);
	if (seek && (n = sys(NR_lseek, b, seek * bs, 0)) < 0) return fail(out ? out : "standard output", n);
	if (skip && sys(NR_lseek, a, skip * bs, 0) < 0) while (skip-- && sys(NR_read, a, m, bs) > 0) ;
	sys(NR_clock_gettime, 1, &t0);
	while (count-- && (r = sys(NR_read, a, m, bs)) > 0) { if ((n = sys(NR_write, b, m, r)) != r) { fail(out ? out : "standard output", n < 0 ? n : 28); r = -1; break; } if ((u32)r == bs) full++; else part++; bytes += r; }
	sys(NR_clock_gettime, 1, &t1); ms = (u32)(t1.s - t0.s) * 1000 + ((int)t1.ns - (int)t0.ns) / 1000000; if (!ms) ms = 1;
	if (!quiet) { flush(); ofd = 2; pf("%u+%u records in\n%u+%u records out\n%u bytes copied, %u.%03u s, %u kB/s\n", full, part, full, part, bytes, ms / 1000, ms % 1000, bytes / ms); flush(); ofd = 1; }
	return r < 0;
}
int help_main(int c, char **v)
{
	const struct applet *a; u32 x = 0;
	if (c > 1) { char *m[] = { "man", v[1], NULL }; return run(m); }
	ps("PicoLinux " VERSION ". man NAME or NAME --help tells how to use a command; | > >> < && || ; & work as usual.\n");
	for (a = applets; a->name; a++) {
		const char *n = APP_NAME(a); u32 l = strlen(n);
		if (*n == 2) { pf("\n\033[1m%-9s\033[0m", n + 1); x = 9; continue; }
		if (n[l + 1] == 1) continue;
		if (x + l + 1 > 78) ps("\n         "), x = 9;
		pc(' '); ps(n); x += l + 1;
	}
	pc('\n'); return 0;
}
#include "io.c"
#include "oled.c"
#include "scope.c"
#include "web.c"
#include "selftest.c"
#include "bench.c"
#include "plot.c"
#include "pinout.c"
/* The table lives in flash: offsets instead of addresses, which would need fixing up in RAM.
 * The help text is "ARGUMENTS|what it does"; one that starts with \1 is not listed. */
#define A(name, fn, help) extern int fn(int, char **); __asm__(".pushsection .rodata.applets,\"a\"\n.word 9f-., " #fn "-.\n.popsection\n.pushsection .rodata.names,\"a\"\n9: .asciz \"" name "\", \"" help "\"\n.popsection\n");
#define GROUP(name) __asm__(".pushsection .rodata.applets,\"a\"\n.word 9f-., 0\n.popsection\n.pushsection .rodata.names,\"a\"\n9: .asciz \"\\002" name "\", \"\"\n.popsection\n");
__asm__(".pushsection .rodata.applets,\"a\"\n.balign 4\n.global applets\napplets:\n.popsection\n");
int other_main(int c, char **v) { (void)c; (void)v; return 127; }	/* these are in a binary of their own, ../cc */
GROUP("Files")
A("ls", ls_main, "[-lAa1hRdFrtSi] [PATH..]|lists files") A("ll", ls_main, "\\001[-Aah..] [PATH..]|ls -l") A("cp", cp_main, "[-rafinpv] FROM.. TO|copies files and directories") A("mv", mv_main, "[-finv] FROM.. TO|moves or renames")
A("rm", rm_main, "[-rfivd] FILE..|removes files and directories") A("mkdir", mkdir_main, "[-pv] DIR..|makes directories") A("rmdir", rmdir_main, "DIR..|removes empty directories")
A("touch", touch_main, "[-c] FILE..|makes an empty file or renews its time") A("ln", ln_main, "[-sfnv] TARGET.. [NAME]|links") A("chmod", chmod_main, "[-R] MODE FILE..|changes permissions: 755, u+x")
A("stat", stat_main, "FILE..|everything about a file") A("find", find_main, "[DIR..] [-name P] [-type f|d] [-size N] [-newer F] [-empty] [-maxdepth N] [-exec CMD {} ;] [-delete]|finds files")
A("du", du_main, "[-shak] [PATH..]|space used by files") A("df", df_main, "[-h] [PATH..]|free space") A("mount", mount_main, "[-t TYPE] [-o OPTIONS] [DEV] DIR|mounts, or lists what is mounted") A("umount", umount_main, "DIR..|unmounts") A("sync", sync_main, "|writes everything to flash")
A("dd", dd_main, "[if=F] [of=F] [bs=N] [count=N] [skip=N] [seek=N] [conv=notrunc]|copies blocks") A("basename", basename_main, "PATH [SUFFIX]|the last part of a path") A("dirname", dirname_main, "PATH|a path without its last part")
A("readlink", readlink_main, "[-f] FILE|where a link points") A("realpath", readlink_main, "FILE|the full path")
A("tar", tar_main, "c | x | t [zvO] f FILE [-C DIR] [PATH..]|packs or unpacks many files, with z also smaller") A("gzip", gzip_main, "[-dckfv] [FILE..]|makes files smaller") A("gunzip", gzip_main, "[-ckf] [FILE..]|unpacks .gz files") A("zcat", gzip_main, "[FILE..]|prints .gz files")
A("tree", tree_main, "[-ad] [-L DEPTH] [DIR..]|draws the directories") A("mktemp", mktemp_main, "[-d] [-p DIR] [NAMEXXXXXX]|makes a file or directory with a new name") A("truncate", truncate_main, "[-c] -s SIZE FILE..|makes files shorter or longer") A("split", split_main, "[-l LINES | -b BYTES] [-d] [FILE [NAME]]|cuts a file into pieces") A("mkfifo", mkfifo_main, "NAME..|makes named pipes") A("chown", chown_main, "[-R] NAME[:GROUP] FILE..|gives files to a user") A("chgrp", chown_main, "\\001[-R] GROUP FILE..|gives files to a group")
A("unzip", unzip_main, "[-lopq] [-d DIR] FILE.zip [NAME..]|unpacks .zip files; -l only lists them, -o replaces what is there") A("file", file_main, "[-b] FILE..|what is in a file") A("backup", backup_main, "[FILE]|everything in /data as one file, for another computer") A("restore", restore_main, "[-n | -f] [FILE]|brings a backup back; -n only looks whether it is complete")
GROUP("Text")
A("cat", cat_main, "[-nbsAE] [FILE..]|prints files") A("less", less_main, "[FILE..]|shows a file page by page; h in it for the keys") A("more", less_main, "[FILE..]|the same as less")
A("nano", edit_main, "[+LINE] [FILE]|text editor; the keys are at the bottom of its screen") A("vi", edit_main, "[+LINE] [FILE]|text editor, the usual vi keys") A("edit", edit_main, "\\001[+LINE] [FILE]|text editor, the same as nano") A("vim", edit_main, "\\001[+LINE] [FILE]|the same as vi")
A("grep", grep_main, "[-ivnclqwxohHrEF] [-A N] PATTERN [FILE..]|finds lines") A("egrep", grep_main, "\\001PATTERN [FILE..]|grep -E") A("fgrep", grep_main, "\\001TEXT [FILE..]|grep -F")
A("awk", other_main, "[-F SEPARATOR] [-v NAME=VALUE] PROGRAM | -f FILE [FILE..]|works on lines and their fields") A("sed", sed_main, "[-nEi] SCRIPT [FILE..]|edits a stream: s d p q =, with addresses") A("head", head_main, "[-n N] [-c N] [FILE..]|the first lines") A("tail", tail_main, "[-n N] [-c N] [-f] [FILE..]|the last lines; -f follows")
A("wc", wc_main, "[-lwc] [FILE..]|counts lines, words, bytes") A("sort", sort_main, "[-nrufh] [-k N] [-t C] [FILE..]|sorts lines") A("uniq", uniq_main, "[-cdui] [FILE]|leaves out repeated lines")
A("cut", cut_main, "-d C -f LIST | -c LIST [FILE..]|columns of a text") A("tr", tr_main, "[-dsc] SET [SET]|changes characters") A("tee", tee_main, "[-a] FILE..|copies the input to files and on")
A("xargs", xargs_main, "[-n N] [-I {}] [-0] CMD..|runs a command on the words of the input") A("echo", echo_main, "[-ne] TEXT|prints text") A("printf", printf_main, "FORMAT [ARG..]|prints with a format") A("seq", seq_main, "[FROM [STEP]] TO|counts") A("yes", yes_main, "[TEXT]|repeats a text for ever")
A("tac", tac_main, "[FILE..]|prints the last line first") A("rev", rev_main, "[FILE..]|turns every line round") A("nl", nl_main, "[-b a] [FILE..]|numbers the lines") A("fold", fold_main, "[-s] [-w WIDTH] [FILE..]|breaks long lines") A("column", column_main, "[-t] [-s SEPARATORS] [FILE]|arranges in columns; -t: a table")
A("paste", paste_main, "[-s] [-d CHARACTERS] FILE..|puts files side by side") A("comm", comm_main, "[-123] FILE FILE|the lines that two sorted files share") A("shuf", shuf_main, "[-n N] [-i LOW-HIGH | -e WORD.. | FILE]|random order") A("expr", expr_main, "EXPRESSION|calculates: 2 + 3, length TEXT, TEXT : PATTERN") A("strings", strings_main, "[-n N] [FILE..]|texts inside other data")
A("od", od_main, "[-c | -b | -x] [-A n] [-t x1] [-N BYTES] [FILE]|bytes in octal and more") A("xxd", od_main, "[-p] [-r] [-l BYTES] [-c COLUMNS] [FILE]|bytes in hexadecimal, and back with -r") A("hexdump", hexdump_main, "[-C] [FILE..]|bytes in hexadecimal") A("diff", diff_main, "[-uqw] FILE FILE|the lines that two files do not share") A("cmp", cmp_main, "[-s] FILE FILE|compares two files") A("md5sum", sum_main, "[-c] [FILE..]|MD5 checksums") A("sha256sum", sum_main, "[-c] [FILE..]|SHA-256 checksums") A("sha512sum", sha512_main, "[FILE..]|SHA-512 checksums") A("base64", base64_main, "[-d] [FILE]|encodes or decodes")
GROUP("System")
A("ps", ps_main, "[aux | -ef]|running programs") A("top", top_main, "[-b] [-n N] [-d SECONDS]|programs by processor use; q quits") A("kill", kill_main, "[-SIGNAL | -l] PID..|sends a signal") A("killall", killall_main, "[-SIGNAL] NAME..|kill by name") A("pkill", killall_main, "[-SIGNAL] TEXT..|kill by part of the name") A("pgrep", killall_main, "[-l] TEXT..|numbers of programs by name") A("pidof", killall_main, "NAME..|numbers of programs by name")
A("free", free_main, "[-hmkb]|memory") A("pkg", pkg_main, "update | search [TEXT] | install NAME.. | remove NAME.. | upgrade | list | files NAME | new NAME [c | sh | lib] | make NAME|programs from a repository, see /etc/pkg.conf") A("news", news_main, "[all | VERSION]|what the versions of PicoLinux brought") A("logbook", logbook_main, "[show | on [SECONDS] | off | run COMMAND.. | runs | csv | report | issue [-u] | clear]|writes down how the board is and what programs cost") A("store", store_main, "[NAME]|the packages on the screen, to look around in and to install; keys or mouse") A("apt", pkg_main, "\\001update | search | install | remove|the same as pkg") A("apk", pkg_main, "\\001update | search | add | del|the same as pkg") A("uptime", uptime_main, "|time since the start, load") A("uname", uname_main, "[-asnrvm]|kernel name and version") A("arch", uname_main, "\\001|the kind of processor") A("dmesg", dmesg_main, "[-cCw]|the log of the kernel, services, crontab and rc.local; -w goes on")
A("date", date_main, "[-u] [-d TIME] [-s TIME] [-r FILE] [-RI] [+FORMAT]|shows or sets the time") A("timedatectl", timedatectl_main, "[status | list-timezones | set-timezone ZONE | set-time TIME]|clock and time zone")
A("hostname", hostname_main, "[-I] [NAME]|shows or changes the name of the board") A("whoami", whoami_main, "|the user's name") A("id", id_main, "[-ugGn] [NAME]|the user's numbers and groups") A("who", who_main, "|who is logged in") A("w", who_main, "\\001|who is logged in") A("last", last_main, "|who has logged in since the start: from where, how, for how long") A("lastb", last_main, "|who has tried a wrong password, and how often") A("stty", stty_main, "[-a | -g | size | [-]echo | [-]icanon | raw | sane | rows N | cols N]|settings of the terminal") A("tty", tty_main, "|the terminal's name") A("lscpu", lscpu_main, "|the processor") A("lsblk", lsblk_main, "|how the flash is divided") A("nproc", nproc_main, "|processors for Linux")
A("session", session_main, "[-d] [NAME [CMD..]] | ls | kill NAME | leave NAME|a shell or a program that goes on when the connection breaks; Ctrl-A d leaves it") A("screen", session_main, "\\001[-S NAME] [CMD..] | -r [NAME] | -ls|the same as session, with the options of screen") A("tmux", session_main, "\\001new -s NAME [CMD..] | attach [-t NAME] | ls | kill-session -t NAME|the same as session, with the words of tmux; Ctrl-B d leaves it")
A("bc", bc_main, "[EXPRESSION]|calculates: bc '2 * (3 + 4)', sqrt(2), 2^10; or line by line") A("nice", nice_main, "[-n N] CMD..|runs a command that leaves the processor to others") A("groups", id_main, "[NAME]|the groups of a user") A("whereis", which_main, "\\001NAME..|where a command is") A("htop", top_main, "\\001|the same as top") A("whatis", whatis_main, "\\001NAME..|a command in one line") A("info", man_main, "\\001NAME|the same as man")
A("hostnamectl", hostnamectl_main, "[set-hostname NAME]|the name of the board, and what it is") A("journalctl", journalctl_main, "\\001[-f] [-n N] [-u NAME]|the log, see dmesg") A("apt-get", pkg_main, "\\001update | install | remove|the same as pkg") A("apt-cache", pkg_main, "\\001search|the same as pkg") A("dpkg", pkg_main, "\\001-l | -L NAME | -i FILE.tgz | -r NAME|the same as pkg")
A("env", env_main, "[-i] [NAME=VALUE..] [CMD..]|environment variables") A("printenv", env_main, "\\001[NAME]|environment variables") A("which", which_main, "NAME..|where a command is") A("cal", cal_main, "[-m] [[MONTH] YEAR]|a calendar; -m begins with Monday") A("time", time_main, "CMD..|how long a command takes") A("timeout", timeout_main, "TIME CMD..|stops a command that takes longer") A("watch", watch_main, "[-n SECONDS] CMD..|repeats a command on a full screen") A("sleep", sleep_main, "TIME..|waits: 0.5, 2, 1m, 1h") A("nohup", nohup_main, "CMD..|keeps a command running after logging out") A("su", su_main, "[-] [NAME] [-c COMMAND]|a shell, or a command, as another user") A("sudo", su_main, "[-u NAME] CMD..|runs a command as another user") A("runuser", su_main, "\\001[-u NAME] CMD..|runs a command as another user") A("adduser", adduser_main, "[--no-pins] NAME|makes a user, who cannot change the system") A("useradd", adduser_main, "\\001NAME|makes a user") A("deluser", adduser_main, "\\001NAME|removes a user") A("userdel", adduser_main, "\\001NAME|removes a user")
A("sh", sh_main, "[-n] [-c TEXT | FILE [ARG..]]|the shell; -n only looks for mistakes") A("bash", sh_main, "\\001[-c TEXT | FILE [ARG..]]|the same shell as sh, not the real bash") A("ash", sh_main, "\\001[-c TEXT | FILE [ARG..]]|the shell") A("about", about_main, "|who made this system, and what it is built on") A("help", help_main, "[NAME]|this list") A("man", man_main, "NAME | -k WORD|how to use a command; -k searches") A("apropos", man_main, "\\001WORD|searches in the manual") A("clear", clear_main, "|empties the screen") A("resize", resize_main, "|tells the system the size of a serial terminal's window") A("reset", clear_main, "|puts the terminal right again") A("neofetch", neofetch_main, "|the board at a glance")
A("reboot", reboot_main, "[bootsel]|restarts; with bootsel it becomes a USB drive, for a new version") A("poweroff", reboot_main, "|stops the board") A("halt", reboot_main, "\\001|stops the board") A("shutdown", reboot_main, "[-h | -r] now|stops or restarts the board")
A("true", true_main, "\\001|succeeds") A("false", false_main, "\\001|fails") A("test", test_main, "\\001CONDITION|for if and while: -f FILE, A = B, N -lt M") A("[", test_main, "\\001CONDITION ]|see test") A("[[", test_main, "\\001CONDITION ]]|see test")
A("crontab", crontab_main, "[-e | -l | -r | FILE]|commands at fixed times; -e edits the timetable") A("mcp", mcp_main, "[--read-only]|lets AI models use the board: a server of the Model Context Protocol on standard input and output") A("service", service_main, "[NAME start | stop | restart | status | enable | disable]|programs that run all the time: scripts in /etc/init.d") A("systemctl", service_main, "\\001[start | stop | restart | status | enable | disable] NAME|the same as service")
A("logger", logger_main, "[-t NAME] [-n SERVER] [TEXT]|writes to the log that dmesg shows, or to a server") A("logread", dmesg_main, "[-f]|the log; -f goes on showing what comes")
GROUP("Network")
A("wifi", wifi_main, "[scan | join NAME [PASSWORD] | own NAME [PASSWORD] | on | off | forget | country XX]|Wi-Fi") A("ip", ip_main, "[addr | route | link]|addresses") A("ifconfig", ifconfig_main, "|addresses") A("wol", wol_main, "[-i ADDRESS] MAC..|wakes computers on the network") A("ping", ping_main, "[-c N] [-i SECONDS] HOST|is a computer there?") A("nslookup", nslookup_main, "NAME|address of a name") A("host", nslookup_main, "\\001NAME|address of a name")
A("wget", wget_main, "[-qk] [-O FILE] URL|downloads a file; -k does not check who the server is") A("curl", wget_main, "[-sSfLiIk] [-o FILE | -O] [-X METHOD] [-d DATA | @FILE] [-H HEADER] [-u NAME:PASSWORD] [-K FILE] [-y SECONDS] URL|talks to web servers; -k does not check who the server is") A("mqtt", mqtt_main, "pub -t TOPIC -m TEXT [-r] | sub -t TOPIC [-v] [-C N], with [-h HOST] [-p PORT] [-u USER] [-P PASSWORD] [-S]|messages of sensors and smart homes; pub -l sends every line of the input; -S is TLS") A("mosquitto_pub", mqtt_main, "\\001-h HOST -t TOPIC -m TEXT|the same as mqtt pub") A("mosquitto_sub", mqtt_main, "\\001-h HOST -t TOPIC [-v]|the same as mqtt sub") A("mail", mail_main, "[-s SUBJECT] [-a FILE] ADDRESS.. | setup|sends a letter: its text is the input, -a puts a file to it") A("nc", nc_main, "[-u | -z | -c] HOST PORT | -l PORT|plain connection; -c encrypts it (TLS), -u is UDP, -z only asks who answers, -l waits for a caller") A("serve", serve_main, "[-v] PORT COMMAND..|a server out of any program: runs it for everyone who connects") A("telnet", nc_main, "\\001HOST [PORT]|plain TCP connection") A("scp", scp_main, "[-P PORT] [-i KEY] FROM TO|copies a file to or from another computer, HOST:PATH") A("ssh", ssh_main, "[-p PORT] [-i KEY] [-tTy] [USER@]HOST [COMMAND..]|logs in on another computer; ~. ends it, -y trusts a new one") A("ssh-keygen", keygen_main, "[-f FILE] [-C TEXT] [-y]|makes a key for logging in elsewhere without a password")
A("folder", folder_main, "[-p PORT] [-i KEY] [-y] [USER@]HOST:[PATH] DIR | off DIR|files of another computer in a directory here, over SSH; alone it lists them") A("ssh-copy-id", copyid_main, "[USER@]HOST|lets this board in there with its key, without a password") A("dig", nslookup_main, "\\001NAME|address of a name") A("sftp-server", sftp_main, "\\001|the other end of sftp and scp; ssh starts it") A("passwd", passwd_main, "[off]|sets the SSH password, which turns SSH on") A("firewall", firewall_main, "[allow | deny ADDRESS[/BITS] | all [PORT]] | del N | off|who may connect to the board: the first rule that fits counts") A("sshkey", sshkey_main, "[add [--only COMMAND] [KEY] | del N]|keys that may log in") A("web", web_main, "on [PIN..] | off | password [off]|a page with status, graphs, photo filters and an oscilloscope; also your own in /root/www")
GROUP("Board")
A("gpio", gpio_main, "[PIN [0 | 1 | in | up | down]]|reads and drives pins") A("adc", adc_main, "0 | 1 | 2|measures the voltage on GP26, 27 or 28") A("pwm", pwm_main, "PIN HERTZ PERCENT | PIN servo DEGREES | PIN off|pulses: brightness, sound, servos")
A("pinout", pinout_main, "[PIN]|the board with the names of its pins, and how they are now") A("i2c", i2c_main, "scan | read ADDR REG [N] | write ADDR BYTE..|sensors and displays") A("oled", oled_main, "[-a ADDRESS] [-b] [TEXT | at LINE TEXT | img | clear | invert | normal | off]|a small display, SSD1306, on GP4 and GP5; without TEXT it shows the input like a terminal; -b: big") A("uart", uart_main, "BAUD [PIN]|serial port") A("scope", scope_main, "0 | 1 | 2 [RATE]|draws what GP26, 27 or 28 sees")
A("led", led_main, "on | off | toggle|the LED on the board") A("button", button_main, "[wait]|the BOOTSEL button") A("temp", temp_main, "[-n]|chip temperature; -n: only the number") A("peek", peek_main, "ADDR [COUNT]|reads registers") A("poke", poke_main, "ADDR VALUE|writes a register")
A("img", img_main, "FILE.pgm FILTER..|image processing; run it alone for the filters") A("digit", digit_main, "FILE.pgm|recognizes a handwritten digit") A("update", update_main, "[-nfy] [FILE | URL | -]|looks for a new version of PicoLinux, asks, and puts it in place of this one; -n only looks") A("selftest", selftest_main, "|checks the board: flash, RAM, clock, radio")
A("plot", plot_main, "[-h ROWS] [-t TITLE] [FILE]|draws the numbers it reads, while they come") A("bench", bench_main, "|how fast the board is, in numbers") A("rx", rx_main, "\\001FILE SIZE|receives a file over USB, used by send.py") A("crash", crash_main, "\\001[stack | jump | write | kernel]|breaks on purpose")
GROUP("Programs")	/* in a binary of their own, ../cc */
A("cc", other_main, "[-r] [-o NAME] FILE.c.. [ARGS]|C compiler; -r also runs the program") A("gcc", gcc_main, "\\001[-o NAME] FILE.c|cc under the name that others know") A("picolyne", other_main, "[-o NAME] [FILE.lyne] [ARGS]|runs a PicoLyne program, or makes a command of it; without a file you type at it") A("view", other_main, "[-w COLUMNS] [-t LINES] [FILE | -]|shows a picture in the terminal: PNG, JPEG, PGM, PPM") A("weblyne", other_main, "[-d] [URL | FILE]|a browser: text, links and forms; -d prints the page as text")
__asm__(".pushsection .rodata.applets,\"a\"\n.word 0, 0\n.popsection\n");
