#!/usr/bin/env python3
"""The board's MCP server with the official Python SDK (pip install mcp): mcp_test.py [--pc] COMMAND..
COMMAND starts the server, as in: mcp_test.py ssh root@pico.local mcp. It is started again with --read-only at the end.
--pc: the programs alone, in the chroot of test/pc.sh, where there is no board to ask."""
import asyncio, json, subprocess, sys, time
import mcp
from mcp import Client, StdioServerParameters
pc = sys.argv[1] == '--pc'; cmd = sys.argv[1 + pc:]; bad = 0
def ok(name, good, more=''):
    global bad; bad += not good; print('ok   ' if good else 'FAIL ', name, more if not good else '', flush=True)
async def tool(c, name, **a): r = await c.call_tool(name, a); return r.content[0].text, bool(r.is_error)
async def everything(mode):
    async with Client(StdioServerParameters(command=cmd[0], args=cmd[1:]), mode=mode, read_timeout_seconds=90) as c:
        era = c.protocol_version; tools = (await c.list_tools()).tools; names = [t.name for t in tools]
        ok(f'{mode}: connected, {era}', era == ('2025-11-25' if mode == 'legacy' else '2026-07-28'), era)
        ok('eight tools with schemas', len(tools) == 8 and all(t.description and t.input_schema['type'] == 'object' for t in tools), names)
        ok('annotations', [bool(t.annotations.read_only_hint) for t in tools] == [True] * 4 + [False] * 4)
        t, e = await tool(c, 'run_command', command='echo "a \\"b\\" \\\\ ü €"; echo err >&2; printf "x\\ty"'); ok('run_command', (t, e) == ('a "b" \\ ü €\nerr\nx\ty\n[exit code 0]', False), repr(t))
        t, e = await tool(c, 'run_command', command='exit 7'); ok('exit code', (t, e) == ('[exit code 7]', True), repr(t))
        t, e = await tool(c, 'run_command', command='seq 1 5000', max_output=100); ok('long output is cut', t.startswith('1\n2\n') and len(t) < 200 and '[output cut: 23793 more bytes were left out]\n[exit code 0]' in t and not e, repr(t))
        s = time.time(); t, e = await tool(c, 'run_command', command='echo begins; sleep 60 | cat', timeout_s=2); ok('time limit', t == 'begins\n[stopped after 2 s]' and e and time.time() - s < 30, repr(t))
        s = time.time(); t, e = await tool(c, 'run_command', command='sleep 40 & echo started'); ok('a program in the background does not hold it up', t == 'started\n[exit code 0]' and time.time() - s < 30, repr(t))
        t, e = await tool(c, 'run_command', command='ps | grep -c "[s]leep 60"; printf "\\377\\303\\050\\360\\237\\230\\200"; crash; cat'); ok('nothing left; bytes that are no text', t.startswith('0\n\ufffd\ufffd(\U0001f600'), repr(t))
        text = 'line 1\n\ttab "quotes" \\back ü€😀\x01\x7f\n' * 40; t, e = await tool(c, 'write_file', path='/tmp/mcp test', content=text); n = len(text.encode()); ok('write_file', t == f'/tmp/mcp test: {n} bytes written' and not e, t)
        got = ''; at = 0
        while at < n: t, e = await tool(c, 'read_file', path='/tmp/mcp test', offset=at, length=700); body, _, note = t.rpartition('\n[cut:'); got += body if _ else t; at = int(note.split('offset ')[1][:-1]) if _ else n
        ok('read_file in parts', got == text, repr(got[-80:]))
        t, e = await tool(c, 'read_file', path='/tmp/mcp test', length=60000); ok('read_file gives the same back', t == text, repr(t[:200]))
        t, e = await tool(c, 'write_file', path='/tmp/mcp test', content='more', append=True); t, e = await tool(c, 'run_command', command='tail -c 7 "/tmp/mcp test" | od -c | head -1; rm "/tmp/mcp test"'); ok('append', 'm   o   r   e' in t, t)
        t, e = await tool(c, 'write_file', path='/tmp/w.sh', content='#!/bin/sh\necho it runs\n', executable=True); t, e = await tool(c, 'run_command', command='/tmp/w.sh; rm /tmp/w.sh; ls /tmp | grep -c mcp'); ok('a script', t == 'it runs\n0\n[exit code 1]', repr(t))
        big = '0123456789abcdef' * 1500; t, e = await tool(c, 'write_file', path='/tmp/big', content=big); t, e = await tool(c, 'run_command', command='md5sum < /tmp/big; rm /tmp/big'); import hashlib; ok('24 KB in one message', hashlib.md5(big.encode()).hexdigest() in t, t)
        try: await tool(c, 'write_file', path='/tmp/huge', content='x' * 100000); ok('100 KB refused', False)
        except mcp.MCPError as x: ok('100 KB refused, the connection goes on', 'too long' in str(x) and '[exit code 0]' in (await tool(c, 'run_command', command='true'))[0], str(x))
        for f in ('/nothing', '/etc', '/dev/null'): t, e = await tool(c, 'read_file', path=f); ok(f'read_file {f}', e and t.startswith(f), t)
        t, e = await tool(c, 'write_file', path='/bin/x', content='x') if not pc else ('', True); ok('write_file where nothing can be written', e, t)
        t, e = await tool(c, 'read_file'); ok('a missing parameter is explained', e and 'path is needed' in t, t)
        t, e = await tool(c, 'run_picolyne', program='for i in range(3): print i * i\nprint "{1 / 3:.2f}"\n'); ok('run_picolyne', (t, e) == ('0\n1\n4\n0.33\n[exit code 0]', False) or pc, repr(t))
        t, e = await tool(c, 'run_picolyne', program='x = 1\nprint tepm()\n'); ok("the compiler's error has its mark", e and '2: error' in t and '^' in t or pc, repr(t))
        t, e = await tool(c, 'run_picolyne', program='print "on"\nevery 200 ms:\n    print "tick"\n', timeout_s=3); ok('events until the time limit', t.count('tick') > 3 and 'stopped after 3 s' in t or pc, repr(t))
        try: await tool(c, 'nothing'); ok('unknown tool', False)
        except mcp.MCPError as x: ok('unknown tool', x.code == -32602, x)
        if not pc:
            t, e = await tool(c, 'board_status'); s = json.loads(t); ok('board_status', s['name'] == 'pico' and 10 < s['temperature_c'] < 60 and s['memory_kb']['free'] > 100 and s['files_kb']['total'] == 2048 and s['wifi']['address'].count('.') == 3, t)
            t, e = await tool(c, 'set_pin', pin=14, state='high'); t, e = await tool(c, 'read_pins'); ok('set_pin, read_pins', 'GP14 sio   out' in t and not e, t); t, e = await tool(c, 'run_command', command='peek 0xd0000010 | cut -c15'); ok('the pin is high', t.startswith('4'), t)
            t, e = await tool(c, 'set_pin', pin=14, state='pwm', hertz=50, percent=10); t, e = await tool(c, 'read_pins'); ok('pwm', 'GP14 pwm' in t, t); t, e = await tool(c, 'set_pin', pin=14, state='pullup'); t, e = await tool(c, 'read_pins', pin=14); ok('one pin', t.startswith('0\n') or t.startswith('1\n'), t)
            t, e = await tool(c, 'read_analog', pin=26); ok('read_analog', t.startswith('GP26: ') and ' mV' in t and not e, t); t, e = await tool(c, 'set_pin', pin=24, state='high'); ok('pins of the radio refused', e, t)
async def cancel():     # by hand: the answer has to come soon, and the program has to be gone
    p = await asyncio.create_subprocess_exec(*cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE)
    def send(o): p.stdin.write(json.dumps(dict(jsonrpc='2.0', **o)).encode() + b'\n')
    send(dict(id='a"1', method='tools/call', params=dict(name='run_command', arguments=dict(command='echo in; sleep 77'), ))); await asyncio.sleep(4); s = time.time(); send(dict(method='notifications/cancelled', params=dict(requestId='other'))); send(dict(method='notifications/cancelled', params=dict(requestId='a"1')))
    send(dict(id=2, method='tools/call', params=dict(name='run_command', arguments=dict(command='ps | grep -c "[s]leep 77"')))); a = json.loads(await asyncio.wait_for(p.stdout.readline(), 60)); b = json.loads(await asyncio.wait_for(p.stdout.readline(), 60))
    ok('cancelled', a['id'] == 'a"1' and a['result']['content'][0]['text'] == 'in\n[cancelled]' and time.time() - s < 25 and b['id'] == 2 and b['result']['content'][0]['text'].startswith('0\n'), (a, b))
    send(dict(id=3, method='tools/call', params=dict(name='run_command', arguments=dict(command='sleep 78')))); await asyncio.sleep(3); p.stdin.close(); await asyncio.wait_for(p.wait(), 60); ok('the end of the input ends it', True)
    p = await asyncio.create_subprocess_exec(*cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE); send(dict(id=4, method='tools/call', params=dict(name='run_command', arguments=dict(command='ps | grep -c "[s]leep 78"')))); b = json.loads(await asyncio.wait_for(p.stdout.readline(), 60)); ok('and its program', b['result']['content'][0]['text'].startswith('0\n'), b)
    p.stdin.write(b'{"jsonrpc":"2.0","id":5,"method":"tools/list","params":{"_meta":{"io.modelcontextprotocol/protocolVersion":"1900-01-01","io.modelcontextprotocol/clientCapabilities":{}}}}\n'); b = json.loads(await asyncio.wait_for(p.stdout.readline(), 60)); ok('unsupported version', b['error']['code'] == -32022 and '2026-07-28' in b['error']['data']['supported'] and b['error']['data']['requested'] == '1900-01-01', b); p.stdin.close(); await p.wait()
async def readonly():
    async with Client(StdioServerParameters(command=cmd[0], args=[*cmd[1:-1], cmd[-1] + ' --read-only']), read_timeout_seconds=90) as c:
        names = [t.name for t in (await c.list_tools()).tools]; ok('read-only: tools', names == ['board_status', 'read_file', 'read_pins', 'read_analog'], names)
        for n, a in (('run_command', dict(command='true')), ('set_pin', dict(pin=14, state='low')), ('write_file', dict(path='/tmp/x', content='x')), ('run_picolyne', dict(program='print 1'))):
            try: r = await c.call_tool(n, a); ok(f'read-only: {n} refused', False, r)
            except mcp.MCPError as x: ok(f'read-only: {n} refused', x.code == -32602, x)
        t, e = await tool(c, 'read_file', path='/etc/hostname'); ok('read-only: read_file', t == 'pico\n' and not e, t)
        for f in ('/etc/wifi', '/data/etc/../etc/wifi', '/etc/ssh_host_key', '/proc/1/mem'):
            t, e = await tool(c, 'read_file', path=f); ok(f'read-only: {f} stays secret', e and ('secret' in t or pc), t[:60])
for m in ('auto', 'legacy'): asyncio.run(everything(m))
asyncio.run(cancel()); asyncio.run(readonly()); sys.exit(bool(bad))
