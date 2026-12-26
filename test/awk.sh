#!/bin/bash
# awk against mawk, in the chroot of test/pc.sh: awk.sh ROOT RUN.sh   (a few differences are known: rounding in substr, exponents)
A=$(cd "$(dirname "$0")" && pwd); W=$(mktemp -d "$1/root/awkXXXX") || exit 1; RUN=$2; cp "$A"/awk/* "$W"; cp "$A/../user/net.c" "$W/n.c"; cd "$W"; N=/root/$(basename "$W")
i=0; while IFS=$'\t' read -r p f; do [ "$f" = SKIP ] && continue; i=$((i+1)); printf '%s' "$p" > p$i; [ -z "$f" ] && f=/dev/null; /usr/bin/mawk -f p$i $f > w$i 2>/dev/null; echo "rc $?" >> w$i; echo "cd $N; timeout 10 awk -f p$i $f > o$i 2>&1; echo \"rc \$?\" >> o$i"; done < programs > cmds; timeout 200 "$RUN" $N/cmds; for k in $(seq $i); do cmp -s o$k w$k || { echo "--- $k: $(cat p$k)"; diff o$k w$k | head -6; }; done; echo "$i programs"
