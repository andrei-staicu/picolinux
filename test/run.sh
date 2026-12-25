#!/bin/sh
# usage: run.sh UF2 [SCRIPT] [MAX_WALL_SECONDS]
# Needs rp2350js with test/rp2350js.patch applied and `npx tsc` run in it (RP2350JS=path).
D=$(cd "$(dirname "$0")" && pwd); E=$(cd "${RP2350JS:-$D/../../src/rp2350js}" && pwd); T=${TMPDIR:-/tmp}
sed "s#@EMU@#$E/dist/cjs#" "$D/run.ts" > "$T/run_t.ts"
"$E/node_modules/.bin/esbuild" "$T/run_t.ts" --format=cjs --platform=node --log-level=error --outfile="$T/run_t.cjs" && exec node "$T/run_t.cjs" "$@"
