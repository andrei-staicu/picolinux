#!/usr/bin/env python3
"""The package bluetooth, on the board of test/dev/dev boot. The chip, the telephones and the sensors are Bumble, a Bluetooth stack of its own
(pip install bumble bthome-ble), and BTHome is read and written by the library of Home Assistant: nothing here checks the board against itself.
The chip's packets come by UDP from the simulated radio (test/run.ts).  test/bluetooth.py [phone]"""
import asyncio, ctypes, os, random, struct, sys; from onboard import *
from bumble import crypto, hci, smp; from bumble.controller import Controller; from bumble.link import LocalLink; from bumble.host import Host; from bumble.device import Device, DeviceConfiguration, Peer
from bumble.core import AdvertisingData, UUID, ProtocolError; from bumble.pairing import PairingConfig, PairingDelegate; from bumble.keys import MemoryKeyStore
from bthome_ble import BTHomeBluetoothDeviceData; from types import SimpleNamespace
random.seed(3); FCD2 = '0000fcd2-0000-1000-8000-00805f9b34fb'
# the functions of pairing, as the board has them, against Bumble's
open(W + '/f.c', 'w').write('#include <string.h>\n#include <stdio.h>\n#include <stdlib.h>\n#include <fcntl.h>\n#include <unistd.h>\n#include "p256.h"\nint cmd(int a, const void *b, int c) { return 0; } u8 me_[6];\n#include "smp.h"\nvoid l2cap(int c, const u8 *d, u32 n) {}\n' +
    'void t4(u8 *u, u8 *v, u8 *x, int z, u8 *o) { f4(u, v, x, z, o); } void t5(u8 *w, u8 *a, u8 *b, u8 *c, u8 *d, u8 *o) { f5(w, a, b, c, d, o, o + 16); } void t6(u8 *w, u8 *a, u8 *b, u8 *r, u8 *i, u8 *c, u8 *d, u8 *o) { f6(w, a, b, r, i, c, d, o); } void tc(u8 *k, u8 *m, int n, u8 *o) { cmac(k, m, n, o); }\n')
subprocess.run(['gcc', '-w', '-O1', '-shared', '-fPIC', '-I' + D + '/packages/bluetooth', '-o', W + '/f.so', W + '/f.c'], check=True); F = ctypes.CDLL(W + '/f.so'); R = random.randbytes; rev = lambda b: b[::-1]
def call(f, *a, n=16): o = ctypes.create_string_buffer(n); f(*a, o); return o.raw
bad = 0
for i in range(300):
    u, v, x, w, n1, n2, r, io, a1, a2 = R(32), R(32), R(16), R(32), R(16), R(16), R(16), R(3), R(7), R(7); z = random.randrange(256); m = R(i % 90)
    bad += call(F.t4, u, v, x, z) != rev(crypto.f4(rev(u), rev(v), rev(x), bytes([z]))); k, l = crypto.f5(rev(w), rev(n1), rev(n2), rev(a1), rev(a2)); bad += call(F.t5, w, n1, n2, a1, a2, n=32) != rev(k) + rev(l)
    bad += call(F.t6, x, n1, n2, r, io, a1, a2) != rev(crypto.f6(rev(x), rev(n1), rev(n2), rev(r), rev(io), rev(a1), rev(a2))); bad += call(F.tc, x, m, len(m)) != crypto.aes_cmac(m, x)
ok('the functions of pairing, 300 times', bad, 0)
on('killall bluetooth 2> /dev/null; sleep 2'); install('bluetooth'); before = int(on('free').split('Mem:')[1].split()[2]); ok('a radio that does not answer', on('bluetooth scan 1'), 'bluetooth: the radio does not answer\n')
class Chip(asyncio.DatagramProtocol):	# the board's controller
    def __init__(s, link): s.link = link; s.c = Controller('board', link=link, public_address='28:CD:C1:0A:0B:0D/P'); s.c.set_packet_sink(s); s.c.random_address = s.c.public_address; s.c.le_features &= ~hci.LeFeatureMask.LE_EXTENDED_ADVERTISING; s.seen = []	# Bluetooth 4 commands, as the board uses them
    def connection_made(s, t): s.t = t
    def datagram_received(s, d, a): s.seen.append(d); s.c.on_packet(d); d[1:3] == b'\x03\x0c' and s.reset()
    def reset(s): s.c.le_scan_enable = False; s.c.le_legacy_advertiser.stop()	# Bumble leaves this out
    def on_packet(s, p): s.t.sendto(p, ('127.0.0.1', 7706))
    def raw(s, kind, atype, addr, data, rssi=-60): s.on_packet(bytes([4, 0x3e, 12 + len(data), 2, 1, kind, atype]) + bytes.fromhex(addr.replace(':', ''))[::-1] + bytes([len(data)]) + data + struct.pack('b', rssi))
def device(link, name, addr, keys=None):
    c = Controller(name, link=link, public_address=addr + '/P'); d = Device.with_hci(name, hci.Address(addr), c, c); d.keystore = MemoryKeyStore(); return d
async def run(cmd, text='', t=120): return await asyncio.to_thread(on, cmd, text, t)
def popen(cmd): return subprocess.Popen(SH + [cmd], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
class Live:		# a command on the board whose output can be waited for
    def __init__(s, cmd): s.p = popen(cmd); s.o = b''; os.set_blocking(s.p.stdout.fileno(), False); asyncio.get_running_loop().add_reader(s.p.stdout.fileno(), s.more)
    def more(s):
        d = os.read(s.p.stdout.fileno(), 9999); s.o += d
        if not d: asyncio.get_running_loop().remove_reader(s.p.stdout.fileno())
    async def until(s, t, secs=60):
        for _ in range(secs * 20):
            if re.search(t, s.o): return re.search(t, s.o)
            await asyncio.sleep(.05)
        return None
    async def end(s): asyncio.get_running_loop().remove_reader(s.p.stdout.fileno()); s.p.stdin.close(); s.p.terminate(); await run('killall bluetooth 2> /dev/null'); await asyncio.to_thread(s.p.wait)
def home(mac, name, data): b = BTHomeBluetoothDeviceData(); u = b.update(SimpleNamespace(time=1.0, name=name, address=mac, rssi=-50, manufacturer_data={}, service_data={FCD2: data}, service_uuids=[FCD2], source='')); return {k.key: v.native_value for k, v in u.entity_values.items() if k.key not in ('signal_strength', 'packet_id')}, {k.key: v.native_value for k, v in u.binary_entity_values.items()}
class Phone(PairingDelegate):
    def __init__(s, live, wrong=0, io=PairingDelegate.IoCapability.KEYBOARD_INPUT_ONLY): super().__init__(io); s.live = live; s.wrong = wrong; s.at = len(live.o)
    async def get_number(s):
        for _ in range(1200):
            m = re.search(rb'type (\d{6})', s.live.o[s.at:])
            if m: return (int(m[1]) + s.wrong) % 1000000
            await asyncio.sleep(.05)
SVC, RX, TX = [UUID(f'6E40000{i}-B5A3-F393-E0A9-E50E24DCCA9E') for i in '123']
async def main():
    link = LocalLink(); chip = Chip(link); await asyncio.get_running_loop().create_datagram_endpoint(lambda: chip, local_addr=('127.0.0.1', 7707))
    async def listening():
        await asyncio.sleep(1)
        while not chip.c.le_scan_enable: await asyncio.sleep(.1)
        await asyncio.sleep(.5)
    if 'phone' not in sys.argv:
        # who is near
        ok('nobody', await run('bluetooth scan 2 2> /dev/null'), 'nobody\n')
        a = device(link, 'Lamp', 'C0:11:22:33:44:01'); await a.power_on(); await a.start_advertising(advertising_data=bytes(AdvertisingData([(1, b'\x06'), (9, b'Lamp')])), own_address_type=hci.OwnAddressType.PUBLIC, advertising_interval_min=100, advertising_interval_max=100)
        async def noise():
            while True:
                chip.raw(0, 1, 'D0:00:00:00:00:09', b'\x02\x01\x06\x0c\x09\x1b]0;evil\x07\n\x7f', -40); chip.raw(3, 1, 'D0:00:00:00:00:0A', b'\x1f\x09cut off', -90); chip.raw(4, 0, 'D0:00:00:00:00:0B', b'', -70); chip.on_packet(bytes([4, 0x3e, 4, 2, 1, 0, 0])); chip.on_packet(bytes([4, 0x3e, 14, 2, 1, 0, 0]) + bytes(6) + bytes([200, 1, 2, 3])); await asyncio.sleep(.2)
        t = asyncio.create_task(noise()); o = await run('bluetooth scan 3 2> /dev/null'); t.cancel(); l = [x.split('dBm') for x in o.split('\n')[:-1]]
        ok('a lamp, the nearest first, and nobody writes on our screen', (sorted(x[0].split()[0] for x in l)[:1] + [x[0].split() for x in l if x[0][:2] == 'D0'], [x[1].strip() for x in l if x[0][:2] == 'D0'], '\x1b' in o or '\x07' in o), (['C0:11:22:33:44:01', ['D0:00:00:00:00:09', '-40'], ['D0:00:00:00:00:0B', '-70'], ['D0:00:00:00:00:0A', '-90']], ['?]0;evil???', '', ''], False))
        ok('its name', 'Lamp' in o); ok('near', (await run('bluetooth near Lamp 5; echo $?')).split('\n')[1], '0'); ok('near, by its address', (await run('bluetooth near c0:11:22:33:44:01 5; echo $?')).split('\n')[1], '0'); ok('not near', await run('bluetooth near Nothing 2; echo $?'), '1\n'); await a.stop_advertising()
        # sensors
        import bthome_ble.const as C; table = dict(re.findall(r'\{ (0x\w\w), \d, \d, \d, "(\w+)" \}', open(D + '/packages/bluetooth/bluetooth.c').read())); values = []
        for h in table:
            i = int(h, 16); q = C.MEAS_TYPES[i]
            if i: values.append((i, q, R(q.data_length - 1 if q.data_length > 3 else q.data_length - 1) + bytes([random.randrange(128) if q.data_length == 4 else random.randrange(256)]) if str(q.data_format) != 'x' else b''))
        wrong = []; live = Live('bluetooth sensors'); await listening()
        for n, (i, q, b) in enumerate(values):
            if q.data_length == 1 and 0x0f <= i <= 0x2d: b = bytes([b[0] & 1])
            mac = f'E0:00:00:00:{n >> 8:02X}:{n & 255:02X}'; v = int.from_bytes(b, 'little', signed='signed_i' in q.data_format and 'unsigned' not in q.data_format) * q.factor; want = f'{mac} - {table[f"0x{i:02x}"]}='
            for _ in range(2): chip.raw(3, 1, mac, b'\x02\x01\x06' + bytes([5 + len(b), 0x16, 0xd2, 0xfc, 0x40, i]) + b)
            m = await live.until(re.escape(want).encode() + rb'(\S+)\n', 4)
            if not m or abs(float(m[1]) - v) > 1e-9 * max(1, abs(v)) + 1e-9: wrong.append((want, m and m[1], v))
        ok(f'{len(values)} quantities of BTHome, each told once', (wrong, live.o.count(b'\n')), ([], len(values)))
        x = len(live.o); T = struct.pack('<hHHBBB', -512, 4711, 2987, 93, 1, 0); chip.raw(3, 0, 'A4:C1:38:00:00:01', b'\x12\x16\x1a\x18' + bytes(6) + T); chip.raw(3, 0, 'A4:C1:38:00:00:02', b'\x10\x16\x1a\x18' + bytes(6) + struct.pack('>hBBHB', -37, 51, 88, 2950, 7)); chip.raw(3, 0, 'A4:C1:38:00:00:03', b'\x0a\x16\xd2\xfc\x40\x00\x01\x01\x64\x02\xca'); chip.raw(3, 0, 'A4:C1:38:00:00:04', b'\x0b\x16\xd2\xfc\x41\x00\x01\x01\x64\x02\xca\x09'); chip.raw(3, 0, 'A4:C1:38:00:00:05', b'\x0a\x16\xd2\xfc\x40\x53\x04a\x1b[x')
        await asyncio.sleep(3); ok('thermometers of Xiaomi, cut off, encrypted, a text', live.o[x:].decode().split('\n')[:-1], ['A4:C1:38:00:00:01 - temperature=-5.12 humidity=47.11 voltage=2.987 battery=93', 'A4:C1:38:00:00:02 - temperature=-3.7 humidity=51 battery=88 voltage=2.950', 'A4:C1:38:00:00:03 - battery=100', 'A4:C1:38:00:00:04 - encrypted=1', 'A4:C1:38:00:00:05 - text=a_[x']); await live.end()
        t = asyncio.create_task(run('bluetooth sensors -n 2 30; echo = $?')); await listening(); [chip.raw(3, 0, 'A4:C1:38:00:00:03', b'\x08\x16\xd2\xfc\x40\x00\x01\x01' + bytes([v])) for v in (1, 1, 2)]; ok('only two readings', await t, 'A4:C1:38:00:00:03 - battery=1\nA4:C1:38:00:00:03 - battery=2\n= 0\n')
        # the board as a sensor
        def air():		# what is being sent at this moment, and what a listener gets who asks
            on = False; d = n = b''; kind = None
            for x in chip.seen:
                op = x[1:3]; y = x[4:]
                if op == b'\x03\x0c': on = False; d = n = b''
                if op == b'\x0a\x20': on = y[0] == 1
                if op == b'\x08\x20': d = y[1:1 + y[0]]; assert len(y) == 32
                if op == b'\x09\x20': n = y[1:1 + y[0]]; assert len(y) == 32
                if op == b'\x06\x20': assert not on and len(y) == 15; kind = y[4]
            return (kind, AdvertisingData.from_bytes(d), AdvertisingData.from_bytes(n)) if on else None
        async def sent(args, text=''):
            t = asyncio.create_task(run(f'bluetooth send {args}', text)); best = None
            while not t.done():
                await asyncio.sleep(.05); x = air()
                if x: best = x
            if not best: return await t, None, None
            u, d = best[1].get(AdvertisingData.SERVICE_DATA_16_BIT_UUID); assert u == UUID(0xfcd2); return await t, home('28:CD:C1:0A:0B:0D', 'x', bytes(d)), best[2].get(9)
        ok('Home Assistant reads what the board sends', await sent('-n Oven pressure=1013.25 temperature=-21.57 humidity=55.5 2'), ('', ({'temperature': -21.57, 'humidity': 55.5, 'pressure': 1013.25}, {}), 'Oven'))
        ok('door, battery', (await sent('door=1 battery=77 2'))[1], ({'battery': 77}, {'door': True})); ok('a line at a time', (await sent('- 2', 'temperature=1\ntemperature=99.5\n'))[1], ({'temperature': 99.5}, {}))
        ok('mistakes', [(await sent(x))[0] for x in ('heat_=1', 'temperature=x', 'temperature=4000', 'temperature', 'battery=-1')], ['bluetooth: heat_ is not among the quantities (bluetooth send)\n', 'bluetooth: x: a number is needed\n', 'bluetooth: temperature: this number does not fit\n', 'bluetooth: temperature: NAME=VALUE is needed\n', 'bluetooth: battery: this number does not fit\n']); ok('no sensor afterwards', air(), None)
    # a telephone
    B = hci.Address('28:CD:C1:0A:0B:0D/P'); await run('bluetooth forget')
    async def phone(live, mac, d=None, sc=True, mitm=True, **k):
        new = d is None; d = d or device(link, 'Phone', mac)
        if new: await d.power_on()
        d.pairing_config_factory = lambda c: PairingConfig(sc=sc, mitm=mitm, bonding=True, identity_address_type=PairingConfig.AddressType.RANDOM, delegate=Phone(live, **k)); c = await asyncio.wait_for(d.connect(B, own_address_type=hci.OwnAddressType.RANDOM), 20); p = Peer(c); await p.request_mtu(247); await p.discover_all(); svc, = p.get_services_by_uuid(SVC); return d, c, p, svc.get_characteristics_by_uuid(RX)[0], svc.get_characteristics_by_uuid(TX)[0]
    live = Live("bluetooth serial -n Bench 'while read l; do echo \"<$l>\"; done'"); ok('waiting', bool(await live.until(b'waiting as Bench'))); d, c, p, rx, tx = await phone(live, 'C0:11:22:33:44:03'); ok('what a telephone finds', [str(x.uuid) for x in p.services], ['UUID-16:1800 (Generic Access)', 'UUID-16:1801 (Generic Attribute)', str(SVC)]); ok('the name', (await p.read_characteristics_by_uuid(UUID(0x2a00)))[0], b'Bench')
    async def refused(f):
        try: await f; return 'done'
        except ProtocolError as e: return e.error_code
    ok('before pairing nothing goes in or out', (await refused(rx.write_value(b'x\n', True)), await refused(p.subscribe(tx, lambda v: 0))), (5, 5)); await rx.write_value(b'y\n', False); await asyncio.sleep(1)
    async def pair(c):
        try: await asyncio.wait_for(c.pair(), 90); return 'paired'
        except Exception as e: return 'no'
    chunks = []; ok('paired', await pair(c), 'paired'); await p.subscribe(tx, chunks.append)
    async def back(n, secs=60):
        for _ in range(secs * 20):
            if len(b''.join(chunks)) >= n: break
            await asyncio.sleep(.05)
        return b''.join(chunks)
    await rx.write_value(b'hello\n', True); ok('there and back, and nothing from before', await back(8), b'<hello>\n'); chunks.clear(); L = [b'%03d ' % i + b'x' * 50 for i in range(60)]
    for i in range(0, 60, 4): await rx.write_value(b'\n'.join(L[i:i + 4]) + b'\n', True)
    ok('60 lines', await back(60 * 57), b''.join(b'<' + l + b'>\n' for l in L)); await c.disconnect(); await live.until(b'has gone')
    chunks.clear(); d, c, p, rx, tx = await phone(live, '', d); await c.encrypt(); await p.subscribe(tx, chunks.append); await rx.write_value(b'again\n', True); ok('the telephone is known now', (await back(8), live.o.count(b'type ')), (b'<again>\n', 1)); await c.disconnect()
    d2, c, p, rx, tx = await phone(live, 'C0:11:22:33:44:04', wrong=1); ok('wrong digits', (await pair(c), await refused(rx.write_value(b'x\n', True))), ('no', 5)); await c.disconnect()
    d2, c, p, rx, tx = await phone(live, 'C0:11:22:33:44:05', sc=False); ok('an old telephone', (await pair(c), await refused(rx.write_value(b'x\n', True))), ('no', 5)); await c.disconnect()
    d2, c, p, rx, tx = await phone(live, 'C0:11:22:33:44:06', mitm=False, io=PairingDelegate.IoCapability.NO_OUTPUT_NO_INPUT); ok('a telephone without digits', (await pair(c), await refused(rx.write_value(b'x\n', True))), ('no', 5)); await c.disconnect()
    ok('nothing of that came through', b'x' in live.o.split(b'paired')[-1].replace(b'wrong digits', b''), False); ok('keys only for the owner', await run('ls -l /etc/bluetooth | cut -c1-10'), '-rw-------\n'); await live.end()
    # nonsense from a telephone
    live = Live('bluetooth serial cat'); await live.until(b'waiting'); d2, c, p, rx, tx = await phone(live, 'C0:11:22:33:44:07')
    for i in range(300): cid = random.choice([4, 4, 5, 6, 6, 77]); m = bytes([random.choice([1, 2, 3, 4, 5, 6, 8, 9, 10, 12, 13, 16, 18, 0x52, 0xd2, random.randrange(256)])]) + R(random.choice([0, 1, 2, 4, 6, 16, 64, 20])); d2.send_l2cap_pdu(c.handle, cid, m); await asyncio.sleep(.03)
    await asyncio.sleep(3); await c.disconnect(); d2, c, p, rx, tx = await phone(live, 'C0:11:22:33:44:08'); ok('after 300 packets of nonsense it still works', await pair(c), 'paired'); await live.end()
    # the command line
    live = Live('bluetooth terminal'); await live.until(b'waiting'); d, c, p, rx, tx = await phone(live, 'C0:11:22:33:44:09'); ok('paired', await pair(c), 'paired'); chunks.clear(); await p.subscribe(tx, chunks.append); await rx.write_value(b'echo $((6 * 7)); hostname\n', True); await asyncio.sleep(4); o = b''.join(chunks).decode(); ok('the command line', (o, '42\r\n' in o and 'not found' not in o), lambda r: r[1]); await rx.write_value(b'exit\n', True); ok('exit ends it', bool(await live.until(b'has gone', 20))); await live.end()
    ok('another program uses it', await run('bluetooth scan 9 > /dev/null 2>&1 & sleep 3; bluetooth scan 1; killall bluetooth'), lambda o: 'another program uses it' in o)
    ok('only root', 'only root' in await run("adduser guest > /dev/null 2>&1; su guest -c 'bluetooth scan 1'")); after = int((await run('sleep 2; free')).split('Mem:')[1].split()[2]); ok('free memory before and after, KB', (before, after), lambda x: x[1] > x[0] - 20)
asyncio.run(main()); done()
