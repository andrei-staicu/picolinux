# What to build with it

A Pico 2 W with PicoLinux is a computer that costs a few euros, takes its power from any USB port and is always on. These applications are in [`packages/`](../packages), small enough to read in one sitting. They were tested in the simulator, with the tools named here at the other end. On a real board all of them install, and `kv`, `mqttd`, `chat`, `drop` and `notes` were used over Wi-Fi; `lookout`, `quiz`, `panel`, `rover`, `ros` and `homeassistant` have not run there yet.

| Application | What it is | In flash | RAM while it runs |
|---|---|---|---|
| [`station`](../packages/station) | writes a measurement down every few minutes and shows it as a graph in the browser | 6 KB | nothing in between |
| [`mqttd`](../packages/mqttd) | an MQTT broker for sensors and Home Assistant, tested with mosquitto's clients | 4 KB | 13 KB |
| [`kv`](../packages/kv) | a key-value store that speaks the protocol of Redis, tested with `redis-cli` | 8 KB | 16 KB and what is in it |
| [`chat`](../packages/chat) | a room for everyone on the network: `nc pico.local 7000` | 2 KB | 13 KB |
| [`quiz`](../packages/quiz) | up to five people guess at the same time: `nc pico.local 7100`; in PicoLyne, 74 lines | 3 KB | 48 KB |
| [`panel`](../packages/panel) | the board in the browser: values, a curve, buttons with a password; in PicoLyne, 38 lines | 4 KB | 52 KB |
| [`lookout`](../packages/lookout) | watches servers and pages, tells MQTT or a web hook when one is gone; in PicoLyne, 62 lines | 3 KB | 80 KB |
| [`drop`](../packages/drop) | files and a piece of text between telephones, computers and the board, in the browser, with a password | 14 KB | nothing in between |
| [`notes`](../packages/notes) | pages of notes in the browser, with links, lists to tick off and a search; plain files in `/data/notes` | 19 KB | nothing in between |
| [`house`](../packages/house) | a first page for the house: links, values that commands print, curves, the machines that `lookout` watches | 14 KB | nothing in between |
| [`poll`](../packages/poll) | a question for a class or a meeting: telephones answer, the bars grow on the big screen, the results stay as a table | 14 KB | nothing in between |
| [`stock`](../packages/stock) | what is in the workshop, where it lies, how many there are, what has to be bought; one table for any spreadsheet | 14 KB | nothing in between |
| [`rover`](../packages/rover) | a base with two wheels, driven from a telephone, over the network or by ROS 2, see [robots](robots.md) | 16 KB | 80 KB |
| [`story`](../packages/story) | a language model of 260 000 numbers that tells simple stories, on the board itself and without a network; it cannot answer questions | 288 KB | 160 KB |
| [`ros-board`](../packages/ros-board) | the board as a node of ROS 2 with one command: temperature and free memory go out, the LED listens; brings `ros` with it | 1 KB | 20 KB |
| [`notify`](../packages/notify) | a message to Discord, Telegram, ntfy, a mailbox or a webhook, out of any script | 3 KB | nothing in between |
| [`bluetooth`](connections.md#bluetooth) | who is near, thermometers, the board as a sensor, a line to a telephone | 16 KB | 30 KB |
| [`tailscale`](connections.md#from-anywhere-tailscale), [`wireguard`](connections.md#a-vpn-wireguard) | the board reached from anywhere, or behind a VPN | 28, 15 KB | 150, 30 KB |
| [`apollo`](../packages/apollo) | this board beside the computer that landed on the Moon | 1 KB | |
| [`snake`](../packages/snake), [`life`](../packages/life), [`cowsay`](../packages/cowsay) | the usual ones | 1 to 3 KB | |

![The station in a browser](station.png)

(The curve is made up, to show the page; the board had no sensor.)

    station on 5 temp                                # every 5 minutes, the temperature of the chip
    station on 1 'picolyne /root/outside.lyne'       # or whatever a program prints: a sensor, a price, a distance
    mqttd -u me -P secret &                          # then: mqtt pub -h pico.local -t garden/soil -m 41
    kv /root/kv.db &                                 # then, from anywhere: redis-cli -h pico.local incr visitors

    drop on                                          # asks for a password; then http://pico.local/drop/
    notes on; stock on; poll on                      # the same: pages with a password of their own
    house on; house edit                             # links, `value Cellar = cat /tmp/cellar`, `graph Outside = /station/data.csv`, `lookout`

These five are programs that the web server runs for each request, as the user `www`, so they cost no memory while nobody looks (about 20 KB while somebody does). What they keep is in `/data/NAME`, and `backup` takes it along. The pages are dark, with a button for light, and fit a telephone. Passwords and files travel unencrypted, as all pages of the board do: they are for your own network. `notes` tells when two people change the same page, and keeps the version before.

| notes | house | poll | stock |
|---|---|---|---|
| ![notes](notes.png) | ![house](house.png) | ![poll](poll.png) | ![stock](stock.png) |

(With invented contents.)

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
