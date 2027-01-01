// A CYW43439 radio at the level of its pins (23 power, 24 data and interrupt, 25 chip select,
// 29 clock), so that the unmodified driver runs: PIO, DMA, firmware upload, commands, events,
// frames. Behaviour comes from the driver's source, not from a data sheet, and the "air" is a
// list of networks. Frames of the joined network go to `send` and come back through `receive`.
type AP = { ssid: string; pass: string; rssi: number; ch: number; on: boolean; wpa3?: boolean };
const le = (v: number, n: number) => Array.from({ length: n }, (_, i) => (v / 2 ** (8 * i)) & 255);
const be = (v: number, n: number) => le(v, n).reverse();
const rd = (b: ArrayLike<number>, o: number, n: number) => { let v = 0; for (let i = n; i--; ) v = v * 256 + (b[o + i] ?? 0); return v; };
const swap = (b: number[]) => { const r: number[] = []; for (let i = 0; i < b.length; i += 2) r.push(b[i + 1] ?? 0, b[i]); return r; };

const BT = 0x60000;	// where the shared memory lies in this one

export class Cyw43 {
  aps: AP[]; led = false; joined: AP | null = null; log: (s: string) => void;
  stats = { fw: 0, ioctls: 0, tx: 0, rx: 0, errors: 0, resets: 0 };
  /** test knobs: reply time in microseconds, share of dropped frames, credit offered to the host */
  delay = 300; loss = 0; credit = 8; wrongPasswordTimesOut = false;
  private on = false; private sel = false; private bits = 0; private cur = 0; private bytes: number[] = [];
  private cmd: { w: boolean; fn: number; addr: number; len: number } | null = null;
  private out: number[] = []; private outBit = 0;
  private f0 = new Uint8Array(32); private f1 = new Uint8Array(0x20); private win = 0;
  private ram = new Uint8Array(512 * 1024); private core = new Map<number, number>();
  /** Bluetooth: every packet of the board goes out here as [kind, ..bytes]; btReceive takes the answers */
  bt: ((p: Buffer) => void) | null = null; private btWaits: number[][] = []; private btCode = 0; private btHost = 0; private btOn = false;
  private queue: number[][] = []; private later: { t: number; f: () => void }[] = [];
  private seq = 0; private hostSeq = 0; private pmk = ''; private sae = ''; private auth = 0; private mcast: number[] = []; private lastLine = false; private own = { ssid: '', wsec: 0, up: false };
  readonly mac = [0x28, 0xcd, 0xc1, 0x0a, 0x0b, 0x0c];

  constructor(private mcu: any, aps: AP[], private send: (f: Buffer) => void, log?: (s: string) => void) {
    this.aps = aps; this.log = log ?? (() => {});
    const g = mcu.gpio; this.alarm = mcu.clock.createAlarm({ fire: () => { this.poll(); this.arm(); } });
    g[23].addListener(() => this.power(!!g[23].outputEnable && !!g[23].outputValue));
    g[25].addListener(() => this.select(!!g[25].outputEnable && !g[25].outputValue));
    g[29].addListener((s: number) => { if (s === 1) this.clock(); });
  }
  /** What waits, for a look at a board that no longer answers. */
  state() { return `${this.queue.length} frames wait, first ${this.queue[0]?.length ?? 0} bytes, interrupts ${this.f0[4]}/${this.f0[6]}, line ${this.lastLine}, joined ${this.joined?.ssid ?? 'nothing'}`; }
  private now() { return this.mcu.clock.nanos / 1000; }
  private alarm: any;
  private arm() { const t = Math.min(...this.later.map((x) => x.t)); if (t < Infinity) this.alarm.schedule(Math.max(0, t - this.now()) * 1000 + 10); }
  private after(us: number, f: () => void) { this.later.push({ t: this.now() + us, f }); this.arm(); }
  /** Runs what is due. */
  poll() { const t = this.now(); while (true) { let k = -1; this.later.forEach((x, i) => { if (x.t <= t && (k < 0 || x.t < this.later[k].t)) k = i; }); if (k < 0) break; this.later.splice(k, 1)[0].f(); } this.irq(); }

  private power(v: boolean) {
    if (v === this.on) return;
    this.on = v; this.stats.resets += v ? 1 : 0; this.log(v ? 'power on' : 'power off');
    this.f0.fill(0); this.f0.set([0xad, 0xbe, 0xed, 0xfe], 0x14); this.f1.fill(0); this.win = 0; this.ram.fill(0); this.core.clear();
    this.queue = []; this.later = []; this.seq = this.hostSeq = 0; this.joined = null; this.led = false; this.mcast = []; this.own.up = false;
    this.btWaits = []; this.btCode = this.btHost = 0; this.btOn = false;
  }
  private get wide() { return (this.f0[0] & 1) !== 0; }
  private irq(force = false) {	// the line is shared with the data: set it again after every transfer
    if (this.sel || !this.on) return;
    this.f0[5] = (this.f0[5] & ~0x20) | ((this.core.get(0x18002020) ?? 0) & (this.core.get(0x18002024) ?? 0) ? 0x20 : 0);	// the shared memory has news
    const v = ((rd(this.f0, 4, 2) & rd(this.f0, 6, 2)) !== 0) === ((this.f0[0] & 0x20) !== 0);
    if (force || v !== this.lastLine) { this.lastLine = v; this.mcu.gpio[24].setInputValue(v); }
  }
  private select(v: boolean) {
    if (v === this.sel || !this.on) { this.sel = v && this.on; return; }
    this.sel = v;
    if (v) { this.bits = this.cur = 0; this.bytes = []; this.cmd = null; this.out = []; this.outBit = 0; }
    else { if (this.cmd?.w) this.write(); this.poll(); this.irq(true); }
  }
  private clock() {
    if (!this.sel) return;
    if (this.cmd && !this.cmd.w) {	// answer: the next bit appears on the rising edge
      const b = (this.out[this.outBit >> 3] ?? 0) >> (7 - (this.outBit & 7)) & 1; this.outBit++;
      this.mcu.gpio[24].setInputValue(!!b); return;
    }
    this.cur = this.cur << 1 | (this.mcu.gpio[24].outputValue ? 1 : 0);
    if (++this.bits & 7) return;
    this.bytes.push(this.cur & 255); this.cur = 0;
    if (!this.cmd && this.bytes.length === 4) {
      const w = rd(this.wide ? this.bytes : swap(this.bytes), 0, 4); this.bytes = [];
      this.cmd = { w: w >= 0x80000000, fn: Math.floor(w / 2 ** 28) & 3, addr: Math.floor(w / 2048) & 0x1ffff, len: (w & 2047) || 2048 };
      if (!this.cmd.w) { const r = this.read(); this.out = this.wide ? r : swap(r); }
    }
  }
  private backplane(a: number) { return this.win + (a & 0x7fff); }
  private read(): number[] {
    const { fn, addr, len } = this.cmd!;
    if (fn === 0) {
      if (addr === 8) { const n = this.queue[0]?.length ?? 0; this.f0.set(le(0x20 + (n ? 0x100 + n * 512 : 0), 4), 8); }
      return [...this.f0.subarray(addr, addr + 4)];
    }
    if (fn === 1) {
      const pad = new Array(this.f0[0x1d] || 0).fill(0xee);
      if (addr >= 0x10000) return [...pad, this.f1[addr & 0x1f], 0, 0, 0];
      const a = this.backplane(addr);
      if (a < this.ram.length) return [...pad, ...this.ram.subarray(a, a + len)];
      if (a === 0x18000d68) return [...pad, ...le(BT, 4)];
      return [...pad, ...le(this.core.get(a) ?? ((a & 0xfff) === 0x800 && a >= 0x18100000 ? 1 : 0), 4)];
    }
    const p = this.queue.shift(); if (!p) { this.stats.errors++; this.f0[4] |= 2; return []; }
    if (len < p.length) { this.stats.errors++; this.log(`short read ${len} of ${p.length}`); }
    if (this.queue.length) this.f0[4] |= 0x20;
    return p;
  }
  private write() {
    const { fn, addr, len } = this.cmd!; const b = (this.wide ? this.bytes : swap(this.bytes)).slice(0, len);
    if (b.length < len) { this.stats.errors++; this.log(`short write ${b.length} of ${len}, function ${fn}`); }
    if (fn === 0) {
      if (addr === 4) { const v = rd(this.f0, 4, 2) & ~rd(b, 0, len); this.f0.set(le(v, 2), 4); }
      else if (addr < 8 || addr >= 0x1c) this.f0.set(b.slice(0, 32 - addr), addr & 31);
    } else if (fn === 1) {
      if (addr >= 0x10000) {
        const r = addr & 0x1f; this.f1[r] = b[0];
        if (r === 0xa || r === 0xb || r === 0xc) this.win = this.f1[0xc] * 2 ** 24 + (this.f1[0xb] << 16) + ((this.f1[0xa] & 0x80) << 8);
        if (r === 0xe && b[0] & 8) this.f1[r] |= 0x40;			// crystal clock ready
        if (r === 0x1f) this.f1[r] = b[0] & 1 ? 3 : 0;			// bus kept awake
      } else {
        const a = this.backplane(addr);
        if (a + b.length <= this.ram.length) { this.ram.set(b, a); this.stats.fw += b.length; }
        else if (a >= 0x19000000) { if (a % 4 || b.length % 4) { this.stats.errors++; this.log(`Bluetooth: crooked write at ${a.toString(16)}`); } this.btCode += b.length; if (!this.btOn && this.btCode > 6000) { this.btOn = true; this.after(100000, () => { this.core.set(0x18000c7c, 0x1000100); this.log(`Bluetooth started, ${this.btCode} bytes`); }); } }
        else if (a === 0x18002020) this.core.set(a, (this.core.get(a) ?? 0) & ~rd(b, 0, 4));
        else { if (a === 0x18000d6c) { const v = rd(b, 0, 4), t = v ^ this.btHost; this.btHost = v; if (t & 2) this.btRing(); }
          this.core.set(a, rd(b, 0, Math.min(4, b.length))); if (a === 0x18103800 && !(b[0] & 1)) this.after(20000, () => { this.f1[0xe] |= 0xc0; this.log(`firmware started, ${this.stats.fw} bytes`); }); }
      }
    } else this.packet(b);
  }
  /* ---- Bluetooth: two rings of 4 KB at BT, then the indexes to-in, to-out, from-in, from-out ---- */
  private ix(i: number, v?: number) { const a = BT + 8192 + 4 * i; if (v !== undefined) this.ram.set(le(v & 4095, 4), a); return rd(this.ram, a, 4); }
  private btRing() {
    for (let r = this.ix(1), w = this.ix(0); r !== w; ) {
      const g = (i: number) => this.ram[BT + ((r + i) & 4095)], n = g(0) | g(1) << 8, all = (n + 7) & ~3;
      if (g(2) || all > ((w - r) & 4095)) { this.stats.errors++; this.log(`Bluetooth: bad packet, ${n} bytes of ${(w - r) & 4095}`); this.ix(1, w); break; }
      const p = Buffer.from(Array.from({ length: n + 1 }, (_, i) => g(3 + i))); r = this.ix(1, r + all); this.after(200, () => this.bt?.(p));
    }
    this.btFill();
  }
  private btFill() {
    let news = false;
    while (this.btOn && this.btWaits.length) {
      const p = this.btWaits[0], all = (p.length + 6) & ~3, w = this.ix(2); if (((this.ix(3) - w - 4) & 4095) < all) break;
      [...le(p.length - 1, 3), ...p].forEach((x, i) => (this.ram[BT + 4096 + ((w + i) & 4095)] = x)); this.ix(2, w + all); this.btWaits.shift(); news = true;
    }
    if (news) { this.core.set(0x18002020, (this.core.get(0x18002020) ?? 0) | 0x20); this.irq(); }
  }
  btReceive(p: Buffer) { if (this.btOn && this.btWaits.length < 200) { this.btWaits.push([...p]); this.btFill(); } }
  /* ---- framing ---- */
  private push(ch: number, body: number[]) {
    const hl = ch === 0 ? 12 : 14, n = hl + body.length;
    this.queue.push([...le(n, 2), ...le(~n & 0xffff, 2), this.seq++ & 255, ch, 0, hl, 0, (this.hostSeq + this.credit) & 255, 0, 0, ...(ch ? [0, 0] : []), ...body]);
    this.f0[4] |= 0x20; this.irq();
  }
  private event(type: number, status: number, o: { reason?: number; flags?: number; data?: number[]; itf?: number } = {}) {
    const d = o.data ?? [];
    this.push(1, [0x20, 0, 0, 1, 0, 0, 0, 0, ...this.mac, ...this.mac, 0x88, 0x6c, 0x80, 1, ...be(d.length + 60, 2), 2, 0, 0x10, 0x18, 0, 1,
      0, 2, ...be(o.flags ?? 0, 2), ...be(type, 4), ...be(status, 4), ...be(o.reason ?? 0, 4), ...be(0, 4), ...be(d.length, 4), ...this.mac, ...new Array(16).fill(0), o.itf ?? 0, o.itf ?? 0, ...d]);
  }
  private packet(b: number[]) {
    const n = rd(b, 0, 2), hl = b[7], ch = b[5] & 15;
    if ((n ^ rd(b, 2, 2)) !== 0xffff || n > b.length) { this.stats.errors++; this.log(`bad frame ${n}`); return; }
    if (b[4] !== (this.hostSeq & 255)) { this.stats.errors++; this.log(`sequence ${b[4]}, expected ${this.hostSeq & 255}`); }
    this.hostSeq = (b[4] + 1) & 255;
    if (ch === 0) { const h = b.slice(hl, hl + 16), p = b.slice(hl + 16, n); this.stats.ioctls++; this.after(this.delay, () => this.ioctl(h, p)); }
    else if (ch === 2) {
      const f = b.slice(hl + 4 + 4 * b[hl + 3], n); this.stats.tx++;
      if ((b[hl + 2] === 1 ? this.own.up : this.joined) && Math.random() >= this.loss) this.send(Buffer.from(f));
      if (this.credit < 5 || (this.hostSeq & 3) === 0) this.after(50, () => this.push(2, []));	// credit update without data
    }
  }
  receive(f: Buffer) {
    if (!this.on || !(this.joined || this.own.up) || Math.random() < this.loss) return;
    const mine = this.mac.every((x, i) => f[i] === x), group = f[0] & 1;
    if (!mine && !(group && (f[0] === 255 || this.mcast.join().includes([...f.subarray(0, 6)].join())))) return;
    if (this.queue.length > 24) return;		// the chip's buffers are full
    this.stats.rx++; this.push(2, [0x20, 0, this.own.up ? 1 : 0, 0, ...f]);
  }
  private ioctl(h: number[], p: number[]) {
    const cmd = rd(h, 0, 4), z = p.indexOf(0), name = cmd === 262 || cmd === 263 ? Buffer.from(p.slice(0, z)).toString('latin1') : '', arg = p.slice(z + 1);
    let r: number[] = p.slice();
    if (name && cmd === 262) {
      r = new Array(p.length).fill(0);
      if (name === 'cur_etheraddr') this.mac.forEach((x, i) => (r[i] = x));
      if (name === 'mcast_list') [...le(this.mcast.length / 6, 4), ...this.mcast].forEach((x, i) => (r[i] = x));
    }
    if (cmd === 127) r.splice(0, 4, ...le((this.joined?.rssi ?? 0) >>> 0, 4));	// RSSI
    if (cmd === 23 && this.joined) this.bssid(this.joined).forEach((x, i) => (r[i] = x));
    this.push(0, [...h.slice(0, 12), 0, 0, 0, 0, ...r]);
    if (cmd === 263) {
      if (name === 'gpioout') { if (rd(arg, 0, 4) & 1) { this.led = !!(rd(arg, 4, 4) & 1); this.log('LED ' + (this.led ? 'on' : 'off')); } }
      else if (name === 'mcast_list') this.mcast = arg.slice(4, 4 + 6 * rd(arg, 0, 4));
      // the board as an access point: whoever is on the air has joined it, and the password is only written down
      else if (name === 'bsscfg:ssid') this.own.ssid = Buffer.from(arg.slice(8, 8 + rd(arg, 4, 4))).toString();
      else if (name === 'bsscfg:wsec') this.own.wsec = rd(arg, 4, 4);
      else if (name === 'bss') { this.own.up = rd(arg, 4, 4) === 1; this.after(30000, () => this.event(16, 0, { flags: this.own.up ? 1 : 0, itf: 1 })); this.log(`own network ${JSON.stringify(this.own.ssid)} ${this.own.up ? 'up' : 'down'}${this.own.wsec ? ', password ' + JSON.stringify(this.pmk) : ', open'}`); }
      else if (name === 'escan') this.scan();
      else if (name === 'country') this.log('country ' + Buffer.from(arg.slice(0, 2)).toString());
      else if (name === 'sae_password') this.sae = Buffer.from(arg.slice(2, 2 + rd(arg, 0, 2))).toString();
    }
    if (cmd === 22) this.auth = rd(p, 0, 4);
    if (cmd === 268) this.pmk = Buffer.from(p.slice(4, 4 + rd(p, 0, 2))).toString();
    if (cmd === 26) this.join(Buffer.from(p.slice(4, 4 + rd(p, 0, 4))).toString());
    if (cmd === 52) { this.drop('left', false); this.after(20000, () => { this.event(11, 0); this.event(16, 0, { reason: 2 }); }); }
  }
  private bssid(a: AP) { return [2, 0xaa, 0xbb, 0xcc, 0, this.aps.indexOf(a) + 1]; }
  private scan() {
    this.aps.filter((a) => a.on).forEach((a, i) => this.after(60000 + 90000 * i, () => {
      const ie = a.pass ? [48, 20, 1, 0, 0, 15, 172, 4, 1, 0, 0, 15, 172, 4, 1, 0, 0, 15, 172, 2, 0, 0] : [], s = [...Buffer.from(a.ssid)], n = 128 + ie.length;
      const bss = [...le(109, 4), ...le(n, 4), ...this.bssid(a), ...le(100, 2), ...le(a.pass ? 0x431 : 0x421, 2), s.length, ...s, ...new Array(33 - s.length).fill(0), ...le(8, 4),
        ...new Array(16).fill(0x82), ...le(a.ch | 0x2b00, 2), 0, 0, 1, 0, ...le(a.rssi & 0xffff, 2), 0xa5, 1, 0, 0, ...le(0, 4), a.ch, 0, 0, 0, ...le(0, 4), ...new Array(20).fill(0), ...le(128, 2), 0, 0, ...le(ie.length, 4), ...le(30, 2), 0, 0];
      this.event(69, 8, { data: [...le(12 + n, 4), ...le(109, 4), 1, 0, 1, 0, ...bss, ...ie] });
    }));
    this.after(1500000, () => this.event(69, 0));
  }
  private join(ssid: string) {
    const a = this.aps.find((x) => x.on && x.ssid === ssid); const wrong = a && a.pass && (a.wpa3 ? this.auth !== 3 || a.pass !== this.sae : a.pass !== this.pmk);
    this.joined = null; this.log(`join ${JSON.stringify(ssid)}${this.auth === 3 ? ' (WPA3)' : ''}: ${a ? (wrong ? 'refused' : 'ok') : 'not found'}`);
    if (!a) { this.after(1200000, () => this.event(0, 3)); return; }
    this.after(300000, () => { this.event(3, 0); this.event(7, 0); this.event(16, 0, { flags: 1 }); });
    if (wrong) this.after(this.wrongPasswordTimesOut ? 5000000 : 1500000, () => { this.event(46, 8, { reason: this.wrongPasswordTimesOut ? 15 : 14 }); this.event(6, 0, { reason: 2 }); });
    else this.after(400000, () => { this.joined = a; if (a.pass) this.event(46, 6); this.event(0, 0); });
  }
  private drop(why: string, tell: boolean) { if (this.joined) this.log(why); this.joined = null; if (tell) this.event(16, 0, { reason: 1 }); }
  /** Script control: "ap off NAME", "ap on NAME", "deauth", "loss 0.1", "delay 5000", "credit 2". */
  control(s: string) {
    const [c, a, ...rest] = s.split(' '), n = rest.join(' ');
    if (c === 'ap') { for (const x of this.aps) if (x.ssid === n || !n) { x.on = a === 'on'; if (!x.on && this.joined === x) this.after(6000000, () => { if (!x.on) this.drop('beacons lost', true); }); if (!x.on && this.joined === x) this.joined = null; } }
    else if (c === 'deauth') { this.drop('deauthenticated', false); this.event(6, 0, { reason: 7 }); this.event(16, 0, { reason: 2 }); }
    else if (c === 'loss' || c === 'delay' || c === 'credit') this[c] = +a;
  }
}
