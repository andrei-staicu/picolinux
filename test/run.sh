#!/bin/sh
# usage: run.sh UF2 [SCRIPT] [MAX_WALL_SECONDS]
D=$(cd "$(dirname "$0")" && pwd); E=${RP2350JS:-$D/../../src/rp2350js}
sed "s#/home/claude/src/rp2350js/src/#$E/dist/cjs/#; s#/home/claude/src/rp2350js/src'#$E/dist/cjs/index.js'#" "$D/run.ts" > ${TMPDIR:-/tmp}/run_t.ts
"$E/node_modules/.bin/esbuild" ${TMPDIR:-/tmp}/run_t.ts --format=cjs --platform=node --log-level=error --outfile=${TMPDIR:-/tmp}/run_t.cjs && exec node ${TMPDIR:-/tmp}/run_t.cjs "$@"
