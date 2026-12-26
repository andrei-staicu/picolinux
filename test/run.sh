#!/bin/sh
# usage: run.sh UF2 [SCRIPT] [MAX_WALL_SECONDS]
# Needs rp2350js with test/rp2350js.patch applied and `npx tsc` run in it (RP2350JS=path).
D=$(cd "$(dirname "$0")" && pwd); E=$(cd "${RP2350JS:-$D/../../src/rp2350js}" && pwd); T=${TMPDIR:-/tmp}
sed "s#@EMU@#$E/dist/cjs#" "$D/run.ts" > "$T/run_t.ts"; cp "$D/cyw43.ts" "$T/cyw43.ts"
"$E/node_modules/.bin/esbuild" "$T/run_t.ts" "$T/cyw43.ts" --format=cjs --platform=node --log-level=error --outdir="$T" --out-extension:.js=.cjs && exec node "$T/run_t.cjs" "$@"
