# What to build with it

A Pico 2 W with PicoLinux is a computer that costs a few euros, takes its power from any USB port and is always on. These applications are in [`packages/`](../packages), small enough to read in one sitting. They were tested with the tools named here at the other end, on the simulated board; nothing of this has run on a real one yet.

| Application | What it is | In flash | RAM while it runs |
|---|---|---|---|
| [`station`](../packages/station) | writes a measurement down every few minutes and shows it as a graph in the browser | 6 KB | nothing in between |
| [`mqttd`](../packages/mqttd) | an MQTT broker for sensors and Home Assistant, tested with mosquitto's clients | 4 KB | 13 KB |
| [`kv`](../packages/kv) | a key-value store that speaks the protocol of Redis, tested with `redis-cli` | 8 KB | 16 KB and what is in it |
| [`chat`](../packages/chat) | a room for everyone on the network: `nc pico.local 7000` | 2 KB | 13 KB |
| [`quiz`](../packages/quiz) | up to five people guess at the same time: `nc pico.local 7100`; in PicoLyne, 74 lines | 3 KB | 48 KB |
| [`panel`](../packages/panel) | the board in the browser: values, a curve, buttons with a password; in PicoLyne, 38 lines | 4 KB | 52 KB |
| [`lookout`](../packages/lookout) | watches servers and pages, tells MQTT or a web hook when one is gone; in PicoLyne, 62 lines | 3 KB | 80 KB |
| [`rover`](../packages/rover) | a base with two wheels, driven from a telephone, over the network or by ROS 2, see [robots](robots.md) | 16 KB | 80 KB |
| [`life`](../packages/life), [`cowsay`](../packages/cowsay) | the usual ones | 1 KB | |

![The station in a browser](station.png)

(The curve is made up, to show the page; the board had no sensor.)

    station on 5 temp                                # every 5 minutes, the temperature of the chip
    station on 1 'picolyne /root/outside.lyne'       # or whatever a program prints: a sensor, a price, a distance
    mqttd -u me -P secret &                          # then: mqtt pub -h pico.local -t garden/soil -m 41
    kv /root/kv.db &                                 # then, from anywhere: redis-cli -h pico.local incr visitors

## Servers of your own
`serve` makes a server out of any program. It runs once for everyone who connects, and that person is its input and output:

    serve 7000 cat                                   # says everything back
    serve 7000 ./guess.lyne                          # a game for whoever calls: nc pico.local 7000
    serve 2000 sh -c 'temp; free; uptime'            # answers and hangs up

In C, `net.h` has two functions, and what they return is an ordinary file descriptor:

    int fd = net_accept(7000, who, sizeof who, -1);  // waits for somebody
    int fd = net_connect("example.com", 80);

Up to five callers at a time, three ports. Ports below 1024 are for root. A server that faces other people is better off as a user of its own: `adduser --no-pins games; su - games -c 'serve 7000 ./guess.lyne' &`.

## Other things that fit
- a page with buttons for a lamp, a door or a pump (`/usr/share/examples/page.sh`, or `when request` in PicoLyne)
- something that watches a page, a price or a machine and tells you (`crontab`, `curl`, `mqtt`)
- a pair of hands for an AI model: pins, voltages and files over MCP, with an account that cannot do more than you allow
- a course: a real Linux for every student that nobody has to be afraid of breaking
- an oscilloscope, a signal generator, a sensor on a cable: `scope`, `pwm`, `i2c`, `uart`

What does not fit: anything that needs more than about 200 KB of memory at once, many connections, pictures in large sizes, or a database server. HTTPS works for what the board asks for, but its own pages go out unencrypted.
