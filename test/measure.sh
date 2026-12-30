#!/bin/bash
# What a fixed set of jobs costs on a running board, one line of CSV each, so that versions can be compared:
#   test/measure.sh SSH-DESTINATION [SSH-OPTIONS..] >> measurements.csv        VERSION,JOB,MS,KB,STATUS   (best of three)
A=$1; shift; S() { ssh "$@"; }; D=$(cd "$(dirname "$0")/.." && pwd); on() { ssh "${OPT[@]}" "$A" "$@"; }; OPT=("$@")
V=$(on '. /etc/os-release; echo $VERSION_ID') || exit 1
on 'cat > /data/m.lyne' < "$D/picolyne/test/speed.lyne"; on 'cat > /data/m.pgm' < <(python3 -c "import sys; sys.stdout.buffer.write(b'P5 160 120 255\n' + bytes((x * y) & 255 for y in range(120) for x in range(160)))")
job() {
	on "for i in 1 2 3; do logbook run $2 > /dev/null 2>&1; logbook runs | tail -1; done" | awk -v v="$V" -v n="$1" '
		{ for (i = 1; i <= NF; i++) { if ($(i) == "s" && !ms) ms = $(i - 1) * 1000; if ($(i) == "KB") kb = $(i - 1) } st = /ended with/ ? "failed" : "ok"; if (best == "" || ms < best) best = ms; if (kb > most) most = kb; ms = 0 }
		END { printf "%s,%s,%d,%d,%s\n", v, n, best, most, st }'
}
job shell "sh -c 'i=0; while [ \$i -lt 300 ]; do i=\$((i+1)); done'"
job compile "picolyne -o /data/m /data/m.lyne"
job run "/data/m"
job gzip "sh -c 'gzip -c /bin/weblyne > /dev/null'"
job sha256 "sha256sum /bin/sh"
job picture "view -w 80 -t 30 /data/m.pgm"
job sync "sh -c 'dd if=/dev/zero of=/data/m.bin bs=1024 count=64; sync'"
on 'rm -f /data/m /data/m.lyne /data/m.pgm /data/m.bin'
