// Boots the real UF2 in rp2350js: bootrom, both Cortex-M33 cores, USB CDC host.
import { RP2350 } from '@EMU@/index';
import { USBCDC } from '@EMU@/usb/cdc';
import { ConsoleLogger, LogLevel } from '@EMU@/utils/logging';
import { Cyw43 } from './cyw43.cjs';
import fs from 'fs';
import dgram from 'dgram';
const [uf2, script, maxs, delay] = [process.argv[2], process.argv[3], +(process.argv[4] || 60), +(process.argv[5] || 0)];
const mcu: any = new RP2350({ coreArch: 'arm', xipTiming: !!process.env.XIP, flashBusyTiming: !!process.env.XIP } as any);
mcu.logger = new ConsoleLogger(+(process.env.LOG || LogLevel.Error));
mcu.loadFirmware(uf2, { initChip: false });
if (process.env.GARBAGE) for (let i = 0x200000; i < 0x400000; i++) mcu.flash[i] = (i * 2654435761) >>> 24; // leftovers of another firmware
if (process.env.NOISE) { let x = +process.env.NOISE | 1; for (const m of [mcu.sram, mcu.usbDPRAM]) for (let i = 0; i < m.length; i++) { x ^= x << 13; x ^= x >>> 17; x ^= x << 5; m[i] = x >>> 11; } } // RAM as it wakes up on a real chip
if (mcu.adc?.channelValues) { const b = process.env.PACKAGE === '0'; mcu.adc.channelValues[4] = b ? 46 : 876; mcu.adc.channelValues[8] = b ? 876 : 0; } // the temperature sensor at about 27 C. PACKAGE=0: an RP2350B
if (mcu.otp?.fuse) mcu.otp.fuse.set([0xcdef, 0x89ab, 0x4567, 0x0123]); // the number of the chip: 0123456789abcdef
// WHOLE=1: FLASHIN and the power cut are about all of the flash, not only /data; WORD: what the cut waits for instead of GO
const LOW = process.env.WHOLE ? 0 : 0x200000, WORD = process.env.WORD || 'GO';
if (process.env.FLASHIN) mcu.flash.set(fs.readFileSync(process.env.FLASHIN).subarray(LOW, 0x400000), LOW);
// CUT=ms: lose power that long after the word GO appears, with the last flash operation half done
const CUT = +(process.env.CUT || 0); let cutAt = Infinity, before: Uint8Array | null = null;
function cutPower() {
  const f = mcu.flash as Uint8Array, torn = []; let n = 0;
  for (let i = LOW; i < 0x400000; i++) if (f[i] !== before![i - LOW]) { n++; const old = before![i - LOW]; if (Math.random() < 0.5) f[i] = Math.random() < 0.5 ? old : old ^ ((old ^ f[i]) & (Math.random() * 256)); }
  if (process.env.FLASHOUT) fs.writeFileSync(process.env.FLASHOUT, f.subarray(0, 0x400000));
  process.stderr.write(`\n[power cut at ${simt()}, ${n} bytes were being written]\n`); process.exit(0);
}
// what the ADC sees: a 1 kHz sine with a third harmonic on GP26, a square wave on GP27
if (mcu.adc) mcu.adc.onADCRead = (ch: number) => { const t = mcu.clock.nanos / 1e6, a = mcu.adc; a.channelValues[0] = 2048 + 1200 * Math.sin(6.2832 * t) + 400 * Math.sin(18.85 * t) + Math.random() * 12 | 0; a.channelValues[1] = t % 0.5 < 0.15 ? 3700 : 60; a.currentChannel = ch; a.sampleAlarm.schedule(a.sampleTime * 1000); };
// parts on the pins: an I2C memory at 0x50 that counts, and UART0 wired back to itself
{ let reg = 0, first = true; const b = mcu.i2c[0];
  // and at 0x3c a display with an SSD1306; OLED=file keeps what it shows as a picture
  let who = 0, ctl = 0, page = 0, col = 0, args = 0; const ram = new Uint8Array(1024), shown = process.env.OLED;
  const command = (v: number) => { if (args) args--; else if ((v & 0xf8) === 0xb0) page = v & 7; else if (v < 16) col = col & 0xf0 | v; else if (v < 32) col = col & 15 | (v & 15) << 4; else if ([0xd5, 0xa8, 0xd3, 0x8d, 0x20, 0xda, 0x81, 0xd9, 0xdb].includes(v)) args = 1; };
  const keep = () => { const o = Buffer.alloc(8192); for (let i = 0; i < 8192; i++) o[i] = ram[(i >> 10) * 128 + i % 128] >> (i >> 7 & 7) & 1 ? 255 : 0; fs.writeFileSync(shown, Buffer.concat([Buffer.from('P5\n128 64\n255\n'), o])); }; if (shown) { setInterval(keep, 500).unref(); process.on('exit', keep); }
  b.onStart = () => b.completeStart(); b.onConnect = (a: number, m: number) => { first = true; who = a; args = 0; b.completeConnect(a === 0x50 || a === 0x3c); };
  b.onWriteByte = (v: number) => { if (who === 0x3c) { if (first) ctl = v; else if (ctl & 0x40) { ram[page * 128 + col] = v; col = (col + 1) % 128; } else command(v); } else if (first) reg = v; first = false; b.completeWrite(true); }; b.onReadByte = () => b.completeRead((0xa0 + reg++) & 255); b.onStop = () => b.completeStop();
  mcu.uart[0].onByte = (v: number) => mcu.uart[0].feedByte(v ^ (v >= 97 && v <= 122 ? 32 : 0)); }
// ROBOT=1500: two motors with a driver (PWM, IN1, IN2 on 6 7 8 and 9 10 11) and their encoders (12 13 and 14 15), so many counts a second at full
// speed, 100 ms to get there; says when a motor is driven differently. ROBOT=1500,800: also, when pin 22 goes up, 10007 steps forward and 1234 back
// on pins 2 and 3, 800 ns each.
if (process.env.ROBOT) { const [top, ns] = process.env.ROBOT.split(',').map(Number), g = mcu.gpio, on = (p: number) => g[p].value === 1, tell = (s: string) => process.stderr.write(`[robot ${(mcu.clock.nanos / 1e9).toFixed(3)} ${s}]\n`);
  const phase = (p: number, n: number) => { g[p].setInputValue(((n + 1) & 2) === 2); g[p + 1].setInputValue((n & 2) === 2); }, alarm = (f: () => void) => { const a = mcu.clock.createAlarm({ fire: f }); return a; };
  const wheels = [[6, 7, 8, 12, 1], [9, 10, 11, 14, 1]].map(([pwm, a, b, enc]) => { const w = { since: 0, high: 0, speed: 0, at: 0, n: 0, said: '', pwm, a, b, enc }; phase(enc, 0); g[pwm].addListener((v: number, was: number) => { const t = mcu.clock.nanos; if (was === 1) w.high += t - w.since; w.since = t; }); return w; });
  let ticks = 0, told = 0; const step = 250000, a = alarm(() => { a.schedule(step); const t = mcu.clock.nanos, say = ++ticks % 40 === 0;
    for (const w of wheels) { w.speed += ((((w as any).duty ?? 0) * top) - w.speed) * step / 1e8; w.at += w.speed * step / 1e9; while (w.n < Math.floor(w.at)) phase(w.enc, ++w.n); while (w.n > Math.floor(w.at)) phase(w.enc, --w.n);
      if (say) { if (on(w.pwm)) w.high += t - w.since, w.since = t; const d = Math.min(1, w.high / (40 * step)) * (+on(w.a) - +on(w.b)); w.high = 0; (w as any).duty = d; } }
    if (say) { const s = wheels.map((w) => Math.round((w as any).duty * 100)).join(' '); const rests = s === '0 0' && wheels.every((w) => Math.abs(w.speed) < 1) && told !== wheels[0].n + wheels[1].n; if (rests || s !== wheels[0].said) { told = wheels[0].n + wheels[1].n; wheels[0].said = s; tell(`${s} at ${wheels[0].n} ${wheels[1].n}`); } } }); a.schedule(step);
  if (ns) { phase(2, 0); let n = 0, k = 0; const q = alarm(() => { phase(2, k < 10007 ? ++n : --n); if (++k < 11241) q.schedule(ns); else tell(`${n} steps`); }); g[22].addListener((v: number) => { if (v === 1) k = 0, n = 0, q.schedule(1e6); }); } }
// STRICT=1: report any use of the flash by a core or by DMA while it is being erased or programmed (the chip faults, the emulator does not)
const STRICT = !!process.env.STRICT, qmi = mcu.xipQmi; const bad = new Map<string, number>(); let writes = 0, wasDirect = false;
const away = () => qmi.directCsrEn || (mcu.qspi[1].ctrl >>> 14 & 3) === 2 || mcu.clock.nanos < qmi.flashBusyUntilNanos;
const inFlash = (a: number) => (a >>> 0) >= 0x10000000 && (a >>> 0) < 0x18000000;
const blame = (what: string) => { const k = `${what} core${mcu.currentCore} pc=${mcu.core[mcu.currentCore].PC.toString(16)}`; bad.set(k, (bad.get(k) ?? 0) + 1); };
if (STRICT) for (const f of ['readUint32', 'readUint16', 'readUint8']) { const g = mcu[f].bind(mcu); mcu[f] = (a: number) => { if (inFlash(a) && away()) blame('read ' + (a >>> 0).toString(16)); return g(a); }; }
function strict() { const d = away(); if (d && !wasDirect) writes++; wasDirect = d; if (d) for (const c of [0, 1]) if (inFlash(mcu.core[c].PC)) { const k = `run core${c} pc=${mcu.core[c].PC.toString(16)}`; bad.set(k, (bad.get(k) ?? 0) + 1); } }
mcu.reset();
const woke = Uint8Array.from(mcu.sram.subarray(0x81000, 0x82000)); // where core 1 keeps its stack
if (process.env.NOISE) process.stderr.write("[ram starts as " + Buffer.from(mcu.sram.subarray(0x40000, 0x40008)).toString("hex") + "]\n");
let cdc = new USBCDC(mcu.usbCtrl);
let out = '', conn = false;
const lines = script && fs.existsSync(script) ? fs.readFileSync(script, 'latin1').split('\n').filter((l) => l) : [];
let hold = 0, seen = 0, li = 0, until = 0; // script lines starting with ! drive the simulated radio
const dec = new TextDecoder();
cdc.onDeviceConnected = () => { conn = true; process.stderr.write(`[usb connected t=${simt()}]\n`); };
cdc.onSerialData = (v: Uint8Array, n: number) => { const s = dec.decode(v.subarray(0, n)); out += s; process.stdout.write(Buffer.from(v.subarray(0, n))); };
// A chip reset drops the bus: plug the emulated host in again.
function plug() { const c = new USBCDC(mcu.usbCtrl); (c as any).onDeviceConnected = cdc.onDeviceConnected; c.onSerialData = cdc.onSerialData; return c; }
const simt = () => (mcu.clock.nanos / 1e9).toFixed(3);
const E_CALLS = parseInt(process.env.CALLS ?? '0', 16), callers = new Map<number, number[]>();	// CALLS=address: who calls this place, how often, and the sum of the third argument
const E_BREAK = parseInt(process.env.BREAK ?? '0', 16); let broke = false;	// BREAK=address: when core 0 comes there first, its registers are printed and the RAM goes to the file DUMP
const prof = new Map<number, number>(); let profDone = false;
let t0 = Date.now(); const start = t0; const q: number[] = [];
let lastw = 0, last = 0, idleAt = 0;
const trc = new Uint32Array(1 << 23); let ti = 0;
const km = process.env.KM ? new Map(process.env.KM.split(',').map((x) => { const [a, n] = x.split(':'); return [parseInt(a, 16), n] as [number, string]; })) : null;
const kml: string[] = [];
// Live kernel allocations by call site (test/live.sh)
const E_LIVE = process.env.LIVE; const hook = new Map<number, string>(), live = new Map<number, string>(), pend = new Map<number, string>();
if (E_LIVE) for (const x of E_LIVE.split(',')) { const [a, n] = x.split(':'); hook.set(parseInt(a, 16), n); }
function liveStep() {
  const c = mcu.core[0], pc = c.PC >>> 0, r = (c.registers ?? c.regs).r;
  const pe = pend.get(pc); if (pe !== undefined) { const [sp, rest] = pe.split('|'); if (+sp === r[13] >>> 0) { pend.delete(pc); if (r[0]) live.set(r[0] >>> 0, rest); } }
  const n = hook.get(pc); if (!n) return;
  if (n === 'kfree') live.delete(r[0] >>> 0); else if (n === 'kmem_cache_free') live.delete(r[1] >>> 0);
  else { let sz = n.startsWith('__kmalloc_cache') ? (n.includes('node') ? mcu.readUint32(r[13] >>> 0) : r[2]) : n.startsWith('kmem_cache_alloc') ? mcu.readUint32((r[0] >>> 0) + +(process.env.SZOFF || 0)) : r[0];
    let st = ''; for (let i = 0, k = 0; i < 60 && k < 5; i++) { const w = mcu.readUint32(((r[13] >>> 0) & ~3) + i * 4); if ((w & 1) && w > 0x10080060 && w < 0x10140000) { st += ' ' + (w - 1).toString(16); k++; } }
    pend.set((r[14] & ~1) >>> 0, `${r[13] >>> 0}|${n} ${sz} ${((r[14] & ~1) >>> 0).toString(16)}${st}`); }
}
let ub = +(process.env.UBRK || 0);
const E_STK = !!process.env.STK, E_TRACE = !!process.env.TRACE, FAST = !E_STK && !E_TRACE && !process.env.KM && !process.env.UBRK && !process.env.LIVE && !process.env.STRICT;
const lowpc = new Map<number, number>(), lowst = new Map<number, string>(), ulow = new Map<number, number>();
const lows = new Uint16Array(128).fill(4096);
let c1low = 1e9;
if (process.env.FLASHOUT) process.on('SIGUSR2', () => fs.writeFileSync(process.env.FLASHOUT!, mcu.flash.subarray(0, 0x400000)));	// the flash and
process.on('SIGUSR2', () => { const a: string[] = []; for (let i = 0; i < 40; i++) { for (let k = 0; k < 5000; k++) mcu.step(); a.push(mcu.core.map((c: any) => c.PC.toString(16)).join(' ')); } process.stderr.write(`[at ${(mcu.clock.nanos / 1e9).toFixed(3)} s: ${a.join(', ')}]\n`); if (radio) process.stderr.write(`[radio: ${JSON.stringify(radio.stats)}, ${radio.state()}]\n`); if (process.env.DUMP) fs.writeFileSync(process.env.DUMP, Buffer.from(mcu.sram)); }); // the RAM, at any time
function step1() { if (E_LIVE) liveStep(); if (E_STK) { const q = (mcu.core[1].registers ?? mcu.core[1].regs).r[13] >>> 0; if (q >= 0x20081000 && q < 0x20082000 && q < c1low) c1low = q; const c = mcu.core[0]; const r = c.registers ?? c.regs; if (r.ipsr) { const sp = r.r[13] >>> 0; if (sp >= 0x20000000 && sp < 0x2007b000) { const p = (sp - 0x20000000) >>> 12; if ((sp & 4095) < lows[p] && (sp & 4095)) { lows[p] = sp & 4095; if ((sp & 4095) < 2300) { lowpc.set(p, c.PC); if (c.PC !== 0) lowst.set(p, [...Array(300)].map((_, i) => mcu.readUint32((sp & ~3) + 4 * i)).filter((w: number) => (w & 1) && w > 0x10080000 && w < 0x10140000).slice(0, 60).map((w: number) => (w - 1).toString(16)).join(' ')); } } } } else { const sp = r.r[13] >>> 0; if (sp >= 0x20028000 && sp < 0x2007b000) { const t = mcu.sram; ulow.set(sp >>> 13, Math.min(ulow.get(sp >>> 13) ?? 1e9, sp & 8191)); } } } if (km) { const n = km.get(mcu.core[0].PC); if (n) { const r = (mcu.core[0].registers ?? mcu.core[0].regs).r; kml.push([n, r[0] >>> 0, r[1] >>> 0, r[2] >>> 0, (r[14] >>> 0).toString(16)].join(' ')); } }
  if (ub && mcu.core[0].PC >= +(process.env.UB0 || 0x10180000) && mcu.core[0].PC < +(process.env.UB1 || 0x10200000)) { ub--; if (process.env.UMEM) { const sp = (mcu.core[0].registers ?? mcu.core[0].regs).r[13]; process.stderr.write('mem ' + sp.toString(16) + ': ' + Array.from({ length: 20 }, (_, i) => mcu.readUint32(sp + i * 4).toString(16)).join(' ') + '\n'); } const r = (mcu.core[0].registers ?? mcu.core[0].regs).r; process.stderr.write(mcu.core[0].PC.toString(16) + ' ' + [...r].map((x: number, i: number) => `r${i}=${(x >>> 0).toString(16)}`).join(' ') + '\n'); }
  try { mcu.step(); } catch (e: any) {
  process.stderr.write('\nEMU: ' + e.message + '\n'); const r = mcu.core[0].registers ?? mcu.core[0].regs;
  try { process.stderr.write([...r.r].map((x: number, i: number) => `r${i}=${(x >>> 0).toString(16)}`).join(' ') + '\n'); } catch {}
  if (process.env.TRACE) { const a = []; for (let k = Math.max(0, ti - 8388607); k < ti; k++) a.push(trc[k & 8388607].toString(16)); fs.writeFileSync(process.env.TRACE, a.join('\n')); }
  done('emulator error'); } }
// The network side is a TAP helper process (test/net-up.sh).
function tap(got: (f: Buffer) => void) {
  const p = require('child_process').spawn(process.env.TAPD || '/tmp/tapd', [], { stdio: ['pipe', 'pipe', 'inherit'] });
  let b = Buffer.alloc(0);
  p.stdout.on('data', (d: Buffer) => { b = Buffer.concat([b, d]); while (b.length >= 2 && b.length >= 2 + b.readUInt16LE(0)) { const n = b.readUInt16LE(0); got(b.subarray(2, 2 + n)); b = b.subarray(2 + n); } });
  return (f: Buffer) => { const h = Buffer.alloc(2); h.writeUInt16LE(f.length); if (process.env.NETLOG) process.stderr.write(`[tx ${f.length} t=${simt()}]\n`); p.stdin.write(Buffer.concat([h, f])); };
}
// NET=tx,rx (NETSIM builds): frames cross through RAM, without a radio.
const net = process.env.NET ? (() => {
  const [tx, rx] = process.env.NET!.split(',').map((x) => parseInt(x, 16) - 0x20000000), inq: Buffer[] = [];
  const send = tap((f) => { if (inq.length < 200) inq.push(f); });
  return () => { const m = Buffer.from(mcu.sram.buffer); const n = m.readUInt32LE(tx);
    if (n && n <= 1520) { send(Buffer.from(m.subarray(tx + 4, tx + 4 + n))); m.writeUInt32LE(0, tx); }
    if (inq.length && !m.readUInt32LE(rx)) { const f = inq.shift()!; f.copy(m, rx + 4); m.writeUInt32LE(f.length, rx); } };
})() : null;
// RADIO=1: the real driver talks to a simulated radio chip; RADIO=tap connects its network to the TAP.
const radio: Cyw43 | null = process.env.RADIO ? new Cyw43(mcu, [
  { ssid: 'Test Network', pass: 'secret123', rssi: -51, ch: 6, on: true }, { ssid: 'Cafe', pass: '', rssi: -70, ch: 1, on: true }, { ssid: 'Neighbour', pass: 'x', rssi: -84, ch: 11, on: true },
  { ssid: 'Modern', pass: 'secret123', rssi: -60, ch: 13, on: true, wpa3: true } ],
  process.env.RADIO === 'tap' ? tap((f) => radio!.receive(f)) : () => {}, (s) => process.stderr.write(`[radio ${simt()}: ${s}]\n`)) : null;
if (radio && process.env.RADIO === 'tap') { const s = dgram.createSocket('udp4'); s.on('error', () => {}); s.on('message', (m) => radio.btReceive(m)); s.bind(7706, '127.0.0.1', () => s.unref()); radio.bt = (p) => s.send(p, 7707, '127.0.0.1', () => {}); } // Bluetooth: test/bluetooth.py is the chip
for (const c of (process.env.AIR || '').split(';')) if (c) radio?.control(c); // AIR="loss 0.05;delay 5000;credit 2"
let timed = 0;
const PACED = !!process.env.NET || process.env.RADIO === 'tap';
function batch() {
  for (let k = 0; k < 40; k++) {
    // PROF=file: how many cycles core 0 (or PROFCORE) spent at each address, between a line "<<" and a line ">>" of the output (tools/prof.py adds the names)
    if (process.env.PROF && !profDone && out.includes("\n<<")) { const c = mcu.core[+(process.env.PROFCORE ?? 0)]; for (let i = 0; i < 4000; i++) { const p = c.PC, t = c.cycles; if (p === E_CALLS) { const r = (c.registers ?? c.regs).r, k = r[14] >>> 0; const o = callers.get(k) ?? [0, 0]; o[0]++; o[1] += r[2]; callers.set(k, o); } mcu.step(); prof.set(p, (prof.get(p) ?? 0) + c.cycles - t); }
      if (out.includes('\n>>')) { profDone = true; for (const [a, [n, z]] of [...callers].sort((x, y) => y[1][0] - x[1][0]).slice(0, 25)) process.stderr.write(`caller ${a.toString(16)} ${n} ${z}\n`); fs.writeFileSync(process.env.PROF, [...prof].map(([a, n]) => a.toString(16) + ' ' + n).join('\n')); } }
    else if (E_BREAK && !broke) { const c = mcu.core[0], q = c.registers ?? c.regs; for (let i = 0; i < 4000 && !broke; i++) { mcu.step(); if (c.PC === E_BREAK) { broke = true; process.stderr.write(`[break at ${(mcu.clock.nanos / 1e9).toFixed(4)} s: ${Array.from(q.r as ArrayLike<number>).map(x => (x >>> 0).toString(16)).join(' ')} psp ${(q.psp ?? c.psp ?? 0).toString(16)}]\n`); fs.writeFileSync(process.env.DUMP!, Buffer.from(mcu.sram)); } } }
    else if (E_TRACE) { for (let i = 0; i < 20000; i++) { const p = mcu.core[0].PC; if (p !== trc[(ti - 1) & 8388607]) trc[ti++ & 8388607] = p; step1(); } }
    else if (CUT && cutAt < Infinity && mcu.clock.nanos > cutAt - 1e6) for (let i = 0; i < 1500; i++) mcu.step();	// fine steps: catch single operations
    else if (FAST) {
      // skip idle time, but let nobody outside (network, terminal) see time run faster than real
      const now = mcu.clock.nanos, lim = now + 2e7; if (PACED && Date.now() - t0 - now / 1e6 > 100) t0 = Date.now() - now / 1e6 - 100;	// a slow computer: time lost is not made up for in a rush, or waiting would end too soon for the others
      mcu.fastForward = !PACED || now / 1e6 < Date.now() - t0;
      for (let i = 0; i < 20000 && mcu.clock.nanos < lim; i++) mcu.step();
    }
    else if (STRICT) for (let i = 0; i < 20000; i++) { mcu.step(); strict(); }
    else for (let i = 0; i < 20000; i++) step1();
    if (process.env.BOOTCUT && LOW === 0 && mcu.flash[0] === 255 && mcu.flash[1] === 255) { before = Uint8Array.from(mcu.flash.subarray(0, 0x400000)); cutPower(); }	// while `update` replaces the boot stage
    if (CUT) { if (cutAt === Infinity && out.includes('\n' + WORD)) cutAt = mcu.clock.nanos + CUT * 1e6;
      if (mcu.clock.nanos >= cutAt && before && (CUT % 4 === 0 || Buffer.compare(mcu.flash.subarray(LOW, 0x400000), before))) cutPower(); if (mcu.clock.nanos > cutAt - 1e6) before = Uint8Array.from(mcu.flash.subarray(LOW, 0x400000)); }
    if (net) net();
    if (hold > 0) hold--; else if (q.length) { const b = q.shift()!; if (b === 0xfe) hold = 200; else { cdc.sendSerialByte(b); for (let z = 0; z < 60 && q.length > 200 && q[0] !== 0xfe; z++) cdc.sendSerialByte(q.shift()!); } }
  }
  { const m = Buffer.from(mcu.sram.buffer, 0x80000, 8).readUInt32LE(4); if (m < lastw) { process.stderr.write('[chip reset seen]\n'); cdc = plug(); } lastw = m; }
  if (out.length !== last) { last = out.length; idleAt = Date.now(); }
  const tail = out.slice(seen);
  if (!q.length && li < lines.length && lines[li].startsWith('!!')) {	// !!SECONDS button 1|0: without waiting for a prompt
    const m = /^!!([\d.]+) button ([01])/.exec(lines[li])!; if (!timed) timed = mcu.clock.nanos + +m[1] * 1e9;
    if (mcu.clock.nanos >= timed) { mcu.qspi[1].setInputValue(m[2] !== '1'); timed = 0; li++; seen = out.length; }
  }
  else if (!q.length && mcu.clock.nanos >= until && /(\x1b\[0m#|>) (\x1b\[K\r\x1b\[\d+C)?$/.test(tail)) {
    seen = out.length;
    while (li < lines.length && lines[li][0] === '!') { const c = lines[li++].slice(1); if (c.startsWith('sleep ')) { until = mcu.clock.nanos + +c.slice(6) * 1e9; seen = 0; break; } if (c.startsWith('button ')) mcu.qspi[1].setInputValue(c[7] !== '1'); else radio?.control(c); }
    if (mcu.clock.nanos < until) {}
    else if (li < lines.length) { const l = lines[li++].replace(/\\x(..)/g, (_, h) => String.fromCharCode(parseInt(h, 16))); for (const c of l) q.push(c.charCodeAt(0)); if (!l.endsWith('\x03') && !l.endsWith('\xfe')) q.push(13); }
    else if (script && !process.env.STAY) return done('script finished');
  }
  if ((Date.now() - start) / 1000 > maxs) return done('time limit');
  setImmediate(batch);
}
function done(why: string) {
  if (E_TRACE) { const a = []; for (let k = Math.max(0, ti - 8388607); k < ti; k++) a.push(trc[k & 8388607].toString(16)); fs.writeFileSync(process.env.TRACE!, a.join('\n')); }
  if (process.env.NOISE) { let n = 0; while (n < 4096 && mcu.sram[0x81000 + n] === woke[n]) n++; process.stderr.write(`\ncore 1 stack: ${n} of 4096 bytes never used\n`); }
  if (STRICT) process.stderr.write(`\nflash taken over ${writes} times, ${bad.size} kinds of use while it was away\n` + [...bad].slice(0, 20).map(([k, n]) => `  ${n} x ${k}\n`).join(''));
  if (radio) process.stderr.write('\nradio: ' + JSON.stringify(radio.stats));
  const c = mcu.cores ?? [mcu.core0, mcu.core1];
  process.stderr.write(`\n[${why}; sim ${simt()} s, wall ${((Date.now() - start) / 1000).toFixed(0)} s]\n`);
  if (process.env.KMSG) { const d = Buffer.from(mcu.sram); process.stderr.write('\n--- ring ---\n' + d.subarray(0x8001c, 0x8001c + Math.min(2048, d.readUInt32LE(0x80004))).toString('latin1') + '\n'); }
  if (process.env.STACK1) { const r = mcu.core[1].registers ?? mcu.core[1].regs; const sp = r.r[13]; const a = []; for (let i = 0; i < 80; i++) { const w = mcu.readUint32((sp & ~3) + i * 4); if (w >= 0x10000000 && w < 0x10050000 && w & 1) a.push((w - 1).toString(16)); } process.stderr.write(`core1 pc=${mcu.core[1].PC.toString(16)} lr=${r.r[14].toString(16)} stack: ${a.join(' ')}\n`); }
  { const w = mcu.pwm.channels?.[7] ?? {}; if (process.env.PWMDUMP) process.stderr.write('pwm7: ' + [0, 4, 8, 12, 16].map((o) => mcu.readUint32(0x400a8000 + 7 * 20 + o).toString(16)).join(' ') + '\n'); }
  process.stderr.write('gpio5=' + mcu.gpio[5].value + ' gpio6=' + mcu.gpio[6].value + '\n');
  if (process.env.STK) process.stderr.write('kernel stack free (bytes): ' + [...lows].filter((x) => x < 4096).sort((a, b) => a - b).slice(0, 12).join(' ') + '\n');
  if (E_STK) process.stderr.write('core1 stack free: ' + (c1low - 0x20081000) + ' of 4096\n');
  if (process.env.STK) { for (const [p, pc] of lowpc) process.stderr.write(`low page ${p} free ${lows[p]} pc ${pc.toString(16)} : ${lowst.get(p)}\n`); process.stderr.write('user sp low offsets: ' + [...ulow].map(([k, v]) => v).sort((a, b) => a - b).slice(0, 8).join(' ') + '\n'); }
  if (E_LIVE) fs.writeFileSync('/tmp/live.txt', [...live].map(([a, v]) => a.toString(16) + ' ' + v).join('\n'));
  if (km) fs.writeFileSync('/tmp/km.txt', kml.join('\n'));
  if (process.env.FLASHOUT) fs.writeFileSync(process.env.FLASHOUT, mcu.flash.subarray(0, 0x400000));
  if (process.env.DUMP) fs.writeFileSync(process.env.DUMP, Buffer.from(mcu.sram));
  try { for (const x of c) process.stderr.write(`pc=${(x.PC ?? x.registers?.pc ?? x.regs?.pc)?.toString(16)} `); } catch {}
  process.exit(0);
}
batch();
