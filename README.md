<p align="center"><img src="docs/logo/logo.svg" width="300" alt="PicoLinux"></p>

<p align="center"><b><a href="https://andrei-staicu.github.io/picolinux/">Website and downloads</a></b> &nbsp;|&nbsp; <a href="https://andrei-staicu.github.io/picolinux/#install">Install in three steps</a> &nbsp;|&nbsp; <a href="https://andrei-staicu.github.io/picolyne/">PicoLyne, its language</a></p>

# PicoLinux

Linux 6.12 running natively on a stock Raspberry Pi Pico 2 W: 520 KB of RAM, 4 MB of flash, one USB cable. No PSRAM, no SD card, nothing soldered on, and no emulator on the board: the kernel is ordinary ARM code executed in place from flash on the RP2350's Cortex-M33.

**Only for the Pico 2 W** (and boards built like it, with an RP2350 and the same radio), not for the Raspberry Pi 3, 4 or 5: those are computers with a Linux of their own, Raspberry Pi OS.

It behaves like a small distribution: a shell with scripts, history, completion and job control, more than 200 of the usual commands with their usual options and manual pages, `nano`, `vi`, `awk` and `less`, `/etc` and `/root` that survive a restart, services, `crontab`, a package manager and a store for its packages, Wi-Fi, an SSH server with SFTP, `ssh`, `scp`, `ping` and MQTT to other computers, `wget` and `curl` with https, and a small web browser that shows pictures, too. It also compiles its own programs: there is a C compiler on the board, and a small language of our own, [PicoLyne](picolyne/README.md), that reads like Python and becomes native code. On top of that it has image processing, a small neural network that reads handwritten digits, an oscilloscope, and a web page to try them from a phone, which also has room for pages of your own. Of the 420 KB Linux manages, 300 KB are free once the shell is up. Programs are protected from each other, and the kernel from them.

<p align="center"><img src="docs/pico-2-w.png" width="240" alt="A Raspberry Pi Pico 2 W, the board that PicoLinux runs on"><br><em>All the hardware it needs: a Raspberry Pi Pico 2 W, 51 by 21 mm, and its USB cable.</em></p>

![The desktop](docs/desktop.png)

| Several windows | CodeLyne, for programming on the board | Light |
|---|---|---|
| ![several windows](docs/windows.png) | ![CodeLyne](docs/codelyne.png) | ![light](docs/desktop-light.png) |

*A desktop of its own, in any terminal: these are screens of a real board, sent over SSH. [More about it](#a-desktop-in-the-terminal).*

## New in 1.16: the board and everything around it

<table>
<tr>
<td align="center" colspan="3"><br><img src="docs/icons/anywhere.svg" width="112" alt=""><h3><a href="docs/connections.md#from-anywhere-tailscale">Tailscale: your board, from anywhere</a></h3>Type <code>tailscale up</code>, open the address that it shows, and <code>ssh</code> reaches the board<br>from your laptop or your telephone, wherever you are. No open port, nothing to set in the router.<br><br><sub>An unofficial, small client written for this board, not made by Tailscale Inc.</sub><br><br></td>
</tr>
<tr>
<td align="center" valign="top" width="33%"><img src="docs/icons/vpn.svg" width="64" alt=""><br><b><a href="docs/connections.md#a-vpn-wireguard">A VPN</a></b><br><sub><code>wireguard</code>, for a VPN service, your router or a server of your own</sub></td>
<td align="center" valign="top" width="33%"><img src="docs/icons/bluetooth.svg" width="64" alt=""><br><b><a href="docs/connections.md#bluetooth">Bluetooth</a></b><br><sub>who is near, thermometers, a sensor for Home Assistant, a line to your telephone</sub></td>
<td align="center" valign="top" width="33%"><img src="docs/icons/folder.svg" width="64" alt=""><br><b><a href="docs/connections.md#a-folder-of-another-computer">A folder of your computer</a></b><br><sub>on the board, over SSH; nothing is copied</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="33%"><img src="docs/icons/messages.svg" width="64" alt=""><br><b><a href="docs/connections.md#messages">Messages</a></b><br><sub><code>notify "The oven is hot"</code>: Discord, Telegram, ntfy, a webhook</sub></td>
<td align="center" valign="top" width="33%"><img src="docs/icons/mail.svg" width="64" alt=""><br><b><a href="docs/connections.md#messages">E-mail</a></b><br><sub><code>mail</code> sends letters out of any script, with a picture if you like</sub></td>
<td align="center" valign="top" width="33%"><img src="docs/icons/update.svg" width="64" alt=""><br><b>Small updates</b><br><sub>only what has changed: 113 KB instead of 1.3 MB, from 1.14.1 to 1.15</sub></td>
</tr>
</table>

The connections have their buttons in Settings, under Connections. [How each part works, step by step, and what has been tried where](docs/connections.md).

## New in 1.15

<table>
<tr>
<td align="center" valign="top" width="20%"><img src="docs/icons/pkg.svg" width="64" alt=""><br><b><code>update</code></b><br><sub>one command for a new version</sub></td>
<td align="center" valign="top" width="20%"><img src="docs/icons/bot.svg" width="64" alt=""><br><b>Telegram</b><br><sub>the board answers in a chat</sub></td>
<td align="center" valign="top" width="20%"><img src="docs/icons/games.svg" width="64" alt=""><br><b>Games</b><br><sub>from tetris to chess, in the <a href="https://andrei-staicu.github.io/picolinux/store.html">store</a></sub></td>
<td align="center" valign="top" width="20%"><img src="docs/icons/weather.svg" width="64" alt=""><br><b>Weather</b><br><sub>now and the next six days, for your city</sub></td>
<td align="center" valign="top" width="20%"><img src="docs/icons/calendar.svg" width="64" alt=""><br><b>Calendar</b><br><sub>Calculator and Notes, on the desktop</sub></td>
</tr>
</table>

[What every version brought](https://andrei-staicu.github.io/picolinux/news.html)

![Four of the games](docs/games.png)

**PicoLyne fills the terminal**: `draw`, `box` and `key`, and modules from the store. **Packages of your own** begin with `pkg new` ([step by step](docs/your-app.md)).

## What it looks like

![A new version over Wi-Fi](docs/update.gif)

*A new version over Wi-Fi: one command, 42 seconds on a real board. The board checks the file and its signature, restarts, and keeps your files and settings. Recorded in a terminal; only the waiting is shortened.*

![This board beside the Apollo Guidance Computer](docs/apollo.png)

*Part of the idea comes from Apollo: in 1969 two computers with [2048 words of memory and 36 864 words of programs](https://www.righto.com/2019/01/inside-apollo-guidance-computers-core.html) each, about 4 KB and 72 KB, flew with Apollo 11 to the Moon. This board has 130 times that memory, so a whole Linux should fit. The picture is the package [`apollo`](packages/apollo), run on a real board; the free memory in it is measured at that moment.*

> **Public beta.** It runs on more than one board: on the author's Raspberry Pi Pico 2 W since 28 December 2026, and users report it on theirs, among them a Pimoroni Pico Plus 2 W. It is still a beta, so expect rough edges, and please report them (versions up to 1.12 do not start on real hardware). Used so far on the author's board: Wi-Fi, SSH, files, the web page, https, the C compiler and PicoLyne, the desktop, the store, pictures in WebLyne, signed updates over the network, a network of the board's own with a Mac as its guest, and packages: all of them install, and `kv`, `mqttd`, `chat`, `drop`, `notes` and the pages of the others answered over Wi-Fi. All 26 pins were measured with a meter (on, off and pulses), and the power was cut five times in the middle of writing without a damaged file. Still to be tried on real hardware: sensors and motors at the pins, several people at once for a long time. These have passed their tests in the simulator that the project uses for its automatic tests. If a board of yours behaves differently, please open an issue.

Measured on that board, over Wi-Fi from a Mac (1.12.5 to 1.13.0):

| | |
|---|---|
| free memory after the start | 296 of 420 KB |
| a new SSH connection, with a key | 150 of them, in two series: 0.16 to 2.9 s, half below 0.35 s, 7 above 1 s |
| from the board, to the board | 34 to 157 KB/s, 42 to 124 KB/s, depending on the state of the Wi-Fi |
| the same in the board's own network | 137 to 157 KB/s, 58 to 75 KB/s |
| a page from the board | 27 to 285 ms, half below 35 ms |
| 200 KB to `drop` in the browser's way, and back | 3.9 s, 1.1 s |
| 200 requests to `kv` in one go | 0.04 s |
| starting a command | 6.4 ms |
| writing and reading flash | 243 KB/s, 4.8 MB/s |
| Wikipedia's main page as text, over https | 8.6 s |
| temperature | about 31 °C |

And with 1.14, also on that board, with `logbook run`:

| | time | memory |
|---|---|---|
| `story`, 145 pieces of words | 15.3 s, 9.7 pieces a second | 160 KB |
| installing `story`, 256 KB over Wi-Fi | 6.1 s | 80 KB |
| compiling a PicoLyne program of 326, 634, 962 lines | 1.3, 2.2, 3.1 s | 140, 164, 196 KB |
| a JPEG of 1200 x 700 points, a PNG of 260 KB with `view` | 0.3 s, 1.5 s | 44, 76 KB |
| a page of 19 KB over https | 1.6 s | 68 KB |

| A session over SSH | nano |
|---|---|
| ![session](docs/session.png) | ![nano](docs/nano.png) |

| The oscilloscope in a terminal | The self-test after flashing |
|---|---|
| ![scope](docs/scope.png) | ![selftest](docs/selftest.png) |

<details><summary>The web page</summary>

![web page](docs/web.png)

</details>

<details><summary>A small display on two pins</summary>

![display](docs/oled.png)

</details>

(Session, nano, self-test, PicoLyne and WebLyne: recorded on the real board. Oscilloscope, web page, display and station: from the simulator, with invented signals.)

<p align="center"><img src="docs/logo/story.svg" width="520" alt="A bead jumps out of a raspberry and lands on a penguin's flipper"><br><i>One small piece of the raspberry is enough for a whole Linux. The bead is also the one that surfs in the logo of <a href="picolyne/README.md">PicoLyne</a>, its language.</i></p>

## Install (macOS, Linux, Windows)
Download `picolinux.zip`, or `picolinux-desktop.zip` for the one with the desktop, from the [releases](https://github.com/andrei-staicu/picolinux/releases), and unpack it: inside is one `.uf2` file. There is nothing to install on your computer: the board shows up as a USB drive, and the system is that one file.

1. Hold BOOTSEL, plug the board in, let go. A drive called `RP2350` appears.
2. Copy the `.uf2` file to it. The board restarts by itself, and the drive disappears.
3. Open the console on the same cable, then press Enter:

| | copy the file | open the console | leave it |
|---|---|---|---|
| macOS | in Finder, or `cp picolinux.uf2 /Volumes/RP2350/` | `screen /dev/cu.usbmodem*` | Ctrl-A, K, Y |
| Linux | in the file manager, or `cp picolinux.uf2 /media/$USER/RP2350/` (Fedora, Arch: `/run/media/$USER/RP2350/`) | `screen /dev/ttyACM0` | Ctrl-A, K, Y |
| Windows 10, 11 | in Explorer | [PuTTY](https://www.chiark.greenend.org.uk/~sgtatham/putty/): Serial, the `COM` port that the Device Manager shows under "Ports" | close the window |

On Linux, "Permission denied" means that your user may not use serial ports yet: `sudo usermod -aG dialout $USER` (Arch: `uucp`), then log in again. Once the board is on your Wi-Fi, no cable is needed: `ssh root@pico.local` is the same on all three, in PowerShell too. If the name is not found, use the address that `wifi` shows; on Linux names that end in `.local` need Avahi. PicoLinux itself has been installed from macOS and, as a user reports, from Windows 11 with PuTTY; for Linux these are the usual steps for such a board.

The first time, run `selftest`: it checks the flash image, RAM, clock, storage and radio. `help` lists the commands and `man NAME` explains one. `reboot bootsel` brings the USB drive back. After `poweroff`, the BOOTSEL button turns the board on again.

## Wi-Fi, SSH and the web page
The radio is 2.4 GHz only.

    wifi scan
    wifi join NetworkName      # asks for the password, remembers it, reconnects by itself
    passwd                     # sets the SSH password; SSH stays off until you do
    web on                     # starts the page at http://pico.local; off by default
    wifi country RO            # optional: allows the channels of your country (12 and 13 in Europe)

From any computer on the same network (up to six people at a time; the web page and calls from the board take connections beside them, eight in all):

    ssh root@pico.local
    ssh -t root@pico.local 'img /usr/share/moon.pgm edges'      # draws in the terminal
    ssh root@pico.local 'img - blur edges' < in.pgm > out.pgm
    ssh root@pico.local 'cat > notes' < notes.txt
    ssh root@pico.local sh < script.sh
    scp script.sh root@pico.local:        # also scp -r, sftp, sshfs and file managers that know SFTP

To log in without typing the password, give the board your public key (up to four, ed25519 only; `ssh-keygen -t ed25519` makes one):

    ssh root@pico.local sshkey add < ~/.ssh/id_ed25519.pub
    ssh root@pico.local passwd off        # optional: from now on only keys can log in

OpenSSH 10.1 and newer print a warning about a missing post-quantum key exchange. The connection is encrypted (curve25519, ChaCha20-Poly1305), but the newer key exchange does not fit in this board's RAM; `WarnWeakCrypto no` for this host in `~/.ssh/config` hides the message.

`hostname NAME` changes the name, also on the network (NAME.local).

Where there is no router, the board makes a network itself, for up to six guests. A phone that joins it is led to the board's page; SSH works the same way at 192.168.4.1. There is no internet behind it, and `wifi join` ends it:

    wifi own "Rover 1"         # asks for a password for the guests; remembered, also after a restart

Whoever knows the SSH password controls the board completely, and the web page is open to everybody on the network until you give it a password of its own with `web password`: it offers only the board's status, the LED, the photo filters, the digit reader, the oscilloscope, the pins that you name with `web on 15 16`, and what you put into `/root/www`. Do not forward either port to the internet.

What stands between the board and others on the network:
- `web password` protects all of its pages, yours too. Browsers send it unencrypted, as the page itself, so take another one than for SSH.
- Three connections from one address may wait at the login at the same time, and a request for the web page may take 15 seconds without progress.
- An address with five wrong passwords, for SSH or the page, has to wait 5 seconds, then 10, 20 and so on up to 320. New connections from there are dropped before they cost anything, so others can still log in.
- The page of another web site, open in your browser, cannot use the board through it: requests that come from elsewhere, or under a name that does not belong to this network, are refused, and `/led`, `/pin` and `/tone` have to be sent with POST: `curl -d '' 'http://pico.local/led?1'`. A program of your own in `/root/www` that changes something should look at `$REQUEST_METHOD`, too.
- `firewall allow 192.168.1.20 ssh; firewall deny all ssh` says who may connect at all, by address and port. `last` shows who has logged in, from where, `lastb` who has given wrong passwords.

[What is protected, and what is not](docs/security.md) has the whole list, also what was never tried.

## Using it
What works as on any Linux:

    nano /etc/rc.local                    # runs at every start
    timedatectl set-timezone Europe/Bucharest; date
    ps aux; top; free -h; df -h; dmesg | less; neofetch
    find / -name '*.sh' | xargs grep -n led
    sed -i 's/600/60/' script.sh; sort -t: -k2 -n data | uniq -c | head
    wget https://example.com/data.csv; curl -d 'temp=21' http://192.168.1.5:8080/
    while true; do echo "$(date) $(temp)"; sleep 10; done >> log &

The words of a command complete with Tab (`wifi j`Tab), `man NAME` explains the options, and `man -k WORD` searches.

### To and from other computers
    ssh-keygen; ssh me@192.168.1.5 uptime         # keys or passwords; known computers are remembered
    scp log me@192.168.1.5:backup/
    mqtt pub -h 192.168.1.5 -t pico/temp -m 21.5  # or mosquitto_pub, with the same options
    mqtt sub -h 192.168.1.5 -t light | while read x; do led $x; done
    curl -u name:password -d @data.json https://example.com/api
    wol 01:23:45:67:89:ab                         # wakes a computer; or a name from /etc/ethers
    logread -f | logger -n 192.168.1.9 &          # the log, to a computer that collects logs (syslog)
    nc -z 192.168.1.5 20-25; echo hi | nc -u 192.168.1.5 7777

### A browser in the terminal
    weblyne                               # a start page; g asks for an address or for words to look up in Wikipedia
    weblyne https://www.kernel.org
    weblyne -d page.html | grep -i pico   # the page as text, for scripts

![WebLyne](docs/weblyne.png)

WebLyne shows text, links, tables, and forms; keys and mouse work, `h` lists them. Pictures stand in the text as links: Enter shows one in the whole window (PNG and JPEG, made of characters). A page is read piece by piece and only its text is kept, so its size matters little; when memory gets short, it shows the beginning. There is no JavaScript, there are no pictures and no cookies, and https needs TLS 1.3. Pages cannot send commands to your terminal.

### Things that run by themselves
    crontab -e                            # */10 * * * * temp >> /root/temperatures
    service thermo enable                 # /etc/init.d/thermo, a script that goes on running, starts with the board
    service                               # what runs, since when; one that fails starts again
    dmesg -w                              # what they print, and messages of the kernel; logger adds to it

All of this is done by `init`, so it costs no memory until something runs.

### A session that stays
    session                               # a shell that goes on when Wi-Fi or your computer is gone; Ctrl-A d leaves it
    session                               # later, from anywhere: the same one again
    session -d job 'sh long-job.sh'       # begins something without looking at it; session ls, session job

`screen` and `tmux` are other names for it, and know the usual words of these two. A session takes 40 KB, one with a shell or an editor in it 60, so two or three fit beside your own.

### Backup
    ssh root@pico.local backup > pico.tgz              # everything of yours: files, settings, passwords, packages
    ssh root@pico.local restore -n < pico.tgz          # only looks whether it is complete
    ssh root@pico.local restore < pico.tgz             # on this board, or on a new one

A restore is unpacked beside what is there and checked to the last byte before anything is replaced, and a power cut in the middle does no harm. The file contains your Wi-Fi password and keys: keep it where others do not look.

### More than one user
    adduser ana                           # may use the pins; adduser --no-pins ana for one who may not
    su - ana                              # a shell as ana; sudo -u ana CMD for one command
    ssh root@pico.local "sshkey add --only 'su - ana'" < ana.pub       # this key opens a shell as ana, nothing else
    ssh root@pico.local "sshkey add --only 'su - ana -c mcp'" < ai.pub # an AI model without the rights of root

Users cannot read the passwords and the files of others, change the system, stop programs of others, restart the board or listen at other terminals. The kernel sees to that, down to the memory: without the group `gpio`, a program cannot even reach the registers of the pins. There are no passwords for them, since only root logs in with one.

### Web pages of your own
`web on` shows the board's page with graphs of temperature, processor and memory, and the pins. Files in `/root/www` are pages too; an executable one is run, and what it prints is sent (as with CGI: `$QUERY_STRING`, `$REQUEST_METHOD`, the body on standard input). It runs as the user `www`, who may use the pins but cannot read passwords or change files; after `chmod u+s PAGE` it runs as the owner of the file. What lies in a folder that belongs to a user is read and run with that user's rights. What it prints as errors goes to `dmesg`:

    mkdir www; cp /usr/share/examples/page.sh www/index.cgi       # http://pico.local is yours now, /board the board's

### AI models: the board as an MCP server
`mcp` speaks the [Model Context Protocol](https://modelcontextprotocol.io), so that an AI model can use the board: run commands and PicoLyne programs, read and write files, read and switch pins, measure voltages. There is no open port for it. The client starts it through SSH, which does the login and the encryption:

    ssh root@pico.local sshkey add < ~/.ssh/id_ed25519.pub      # once: programs log in with a key, not with a password

In a client with a configuration file (Claude Desktop, editors and others):

    { "mcpServers": { "pico": { "command": "ssh", "args": ["-T", "-o", "BatchMode=yes", "root@pico.local", "mcp"] } } }

In Claude Code: `claude mcp add pico -- ssh -T -o BatchMode=yes root@pico.local mcp`

**Whoever may use this can run anything on the board, as root, and switch whatever is wired to its pins.** That is what it is for, but give it to a model only when you would give it a shell, keep the confirmation for each step switched on in the client where something depends on it, and remember that a model may follow text that it reads somewhere. For looking only, there are `mcp --read-only` and a key that can do nothing else:

    ssh root@pico.local "sshkey add --only 'mcp --read-only'" < ~/.ssh/watcher.pub

Such a model sees the status, pins, voltages and files, without the Wi-Fi password and the SSH keys.

For many boards, give each a name of its own; it is the name on the network, the prompt, and what the model sees as `picolinux-NAME`:

    ssh root@pico.local hostname shelf-07             # from now on shelf-07.local
    for n in 01 02 03; do claude mcp add shelf-$n -- ssh -T -o BatchMode=yes root@shelf-$n.local mcp; done

New boards all start as `pico.local`, so name them one after another.

### Packages, and a store for them
    store                                 # all packages on the screen: arrows or mouse, Enter installs and then opens
    pkg update; pkg search game; pkg install snake; pkg upgrade; pkg remove snake

The store is an application of the desktop, too. [All packages on one page](https://andrei-staicu.github.io/picolinux/store.html); their sources are in [`packages/`](packages). Among them are games, a small language model that tells stories on the board itself ([`story`](packages/story)), ROS 2 over Wi-Fi, an MQTT broker and pages for the browser. `apt` is another name for `pkg`.

    pkg new hello-you; pkg make hello-you; pkg install hello-you-1.0.tgz    # a package of your own, made on the board

[How your app gets into the store](docs/your-app.md), step by step.

The packages come from this project's own list. The list is signed with an Ed25519 key, and holds the SHA-256 of every package, so neither the server nor the network has to be trusted. A power cut during an installation leaves the package either complete or not there. For packages of your own, `tools/mkrepo.py` makes such a list, out of programs in C, C++, Rust, PicoLyne or shell: a folder of files for any web server. Two lines in `/etc/pkg.conf` then name its address and its key instead.

### Questions to a language model, and a chat with the board
    pkg install ask telegram
    ask setup                             # the address, the model and, when it needs one, your key
    ask what is a fuse for; dmesg | ask "what is wrong?"
    telegram setup                        # wants the token of a bot of yours, and learns who you are

`ask` talks to Ollama, LM Studio or llama.cpp on a computer of yours, or to a service in the internet. The model runs there, not on the board, so think about what you send. The Telegram bot does only what stands in your list, and only for you. Key and token stay on the board, in files that only you can read.

### A new version of the system
    update                                                # looks for a new version, tells what it brings, asks, and installs it
    update -n                                             # only looks; `update -y` does not ask
    pkg update; pkg upgrade                               # the packages first, then the system
    ssh root@pico.local update - < picolinux.up           # from another computer; `update -n FILE` only looks

The board never looks for a new version by itself. The `.up` files are in the [releases](https://github.com/andrei-staicu/picolinux/releases) too: `picolinux.up`, and `picolinux-desktop.up` for the image with the desktop. While the project is in beta, 1.13.**1** repairs mistakes and 1.**14** brings new things; PicoLyne has the number of the PicoLinux it comes with.

Everything in `/data` stays: files, settings, passwords, packages. The new version is checked completely before anything is replaced, needs about 1.4 MB of room in `/data` for a while, and the board writes it before it starts again. If the power fails meanwhile, it goes on at the next start. Only in the last seconds, while the part that starts the board is replaced, the chip would be left waiting as a USB drive; copying a `.uf2` to it by hand then helps, and `/data` is still there. The repository's list is signed. A `.up` file that comes by hand can be, too (`tools/sign.py`): with a `key` in `/etc/pkg.conf`, the board takes only such ones, `update -f` any. Without a key there is only a checksum, so take the file from where you trust.

### What is new, and how the board is
    news                                  # what this version brought; after an update the first login says it once
    logbook on                            # memory, load, temperature, signal and errors, once a minute, in /data/log
    logbook; logbook report               # lowest, average, highest, what happened; the text for a bug report
    logbook issue                         # an address that opens a bug report here, filled in; you send it, not the board
    logbook run picolyne big.lyne         # how long a command took, and how much memory it needed

The logbook is off until you turn it on, and nothing leaves the board by itself. The report has no names, addresses or serial number.

### Servers and applications
    serve 7000 ./program                  # everyone who connects to port 7000 talks to the program
    nc -l 7000                            # waits for one caller
    pkg install station                   # writes a measurement down every few minutes, with a graph in the browser

![A station in the browser](docs/station.png)

(Made-up numbers.)

### Robots: topics of ROS 2
    pkg install ros
    echo 10.0.0.5:8888 > /etc/ros         # the computer with the micro-ROS agent, started with: tcp4 --port 8888
    ros sub /cmd_vel Twist                # one line for every message: metres and radians per second
    ./wheels | ros pub /odom Odometry     # one message for every line: x y heading forward turn

The board becomes a node, over Wi-Fi. Several topics go through one `ros`, and `packages/ros/ros.h` does the same inside a C program. It has been tried with the original agent and with DDS at the other end, not yet with a complete ROS 2 installation. Messages have the fields that a small robot needs: `ros types` lists them.

[What to build with it](docs/ideas.md) has more: files from telephone to computer, notes, a page for the house, questions for a class, what is in the workshop, an MQTT broker, a store that speaks the protocol of Redis, a chat room.

## A desktop in the terminal
In the image `picolinux-desktop.uf2`; the plain one needs 80 KB less. Type `desktop` on the USB console or over SSH (`ssh -t` when it is given as a command): windows, a dock and a mouse, made of characters in 256 colours, or in all colours when `COLORTERM` says so. No other cable and no program on the computer is needed.

| | |
|---|---|
| mouse | the title moves a window, its shadow at the right and below changes the size, a double click on the title fills the screen |
| `F1`, or a click on PicoLinux | all programs; or type there: three letters of a program's name open it, everything else is a command |
| `F2` `F3` `F4` `F5` | next window, minimise, close, fill the screen |
| `F6` `F7` `F9` `F10` | move and resize with the arrows, side by side, light or dark, quit |
| `Ctrl-]` | the same without F keys: a line at the bottom says which letter does what; `Ctrl-]` `v` pastes |

It is dark; `F9`, Settings or `desktop -l` make it [light](docs/desktop-light.png), and `-d` dark again. The choice stays, for each user in `~/.desktop`, together with the wallpaper. The raspberry is drawn by `tools/raspberry.py`; it needs 80 x 24 characters, and is left out in a smaller terminal.

There are a terminal, files, an editor, a monitor, the pins, pictures (PGM, PPM), CodeLyne, settings, WebLyne, plots, the store, the news, a calendar (or a click on the clock), a calculator and notes. At most eight windows and four terminals are open at the same time. Some terminal programs keep the mouse for themselves with Shift or Option: that is how text is selected and copied. Shift-PageUp shows the older lines of a terminal. The mouse marks text in a terminal and copies it at once, for the editors and for other terminals of the desktop.

**CodeLyne** is for programming in PicoLyne, C and shell: files and examples at the left, up to four files open. `F5` saves, compiles and runs; the output is below, takes input and stays there until `Esc`. When the compiler complains, the line is marked.

| | |
|---|---|
| `Tab` | behind a letter: completes names of the file, of its modules (`bme280.` and `Tab`) and of PicoLyne, with what stands in the brackets |
| `Ctrl-F` `Ctrl-G` | find; `Tab` goes on to what is put there instead, `Enter` replaces one, `Ctrl-A` all. Find again |
| `Ctrl-Z` `Ctrl-Y` | undo, redo; the last 1 to 3 KB of changes are kept |
| `Ctrl-D` or `F12` | to the line that defines the name under the cursor, also into a module; `Ctrl-L` to a line by its number |
| `Ctrl-/`, `Tab`, `Shift-Tab` | for the lines that are selected: a comment or not, further in, further out |
| `Ctrl-P` | runs the program and draws the numbers it prints |
| `Shift-F5` `F8` `Ctrl-O` | stop, change between text and output, the list of files |

The Editor has the same keys, apart from those for running. In **Files** `c`, `x`, `v` copy, cut and paste a file or a folder, `r` gives another name, `f` makes a folder, `n` a file, `t` opens a terminal there, and `d` twice deletes; a name that is taken gets `-2`, nothing is overwritten.

**Monitor** lists the programs; `s` twice, or Stop, ends the chosen one.

**Plot** draws the temperature, free memory or an analog pin once a second, or the numbers that a command prints, up to three in a line; `s` saves them. **Pins** shows the board, sets pins, and names what the chosen one can do. The commands `plot` and `pinout` do the same without a desktop:

![plot](docs/plot.png)

![pinout](docs/pinout.png)

The icons are drawn in `tools/icons.py`. A PicoLyne program can open a window of its own with `import window`; `lamp.lyne` in the examples shows how.

## Programming on the board
    cc hello.c -o hello && ./hello        # a C compiler; programs begin at 250 bytes
    cc -r life.c                          # compiles and runs
    picolyne primes.lyne                  # our own language, see picolyne/README.md

    every 500 ms:                         # this is a complete PicoLyne program
        led toggle
    when button:
        print "pressed at {time("%H:%M:%S")}, {temperature():.1f} C"

![PicoLyne on the board](docs/picolyne.png)

`cc` knows C99 with the usual headers and `<pico.h>` for the pins. Left out are 64-bit integers, bit fields and structures as arguments or results; `double` has 32 bits. The random programs of `test/ccfuzz.py` give the same results as with gcc and clang. Its code is simpler than theirs: about the speed of gcc -O2 for fractions, and up to two times slower elsewhere.

### On your computer, in C, C++ or Rust
`kit/picobuild` makes programs with the big compilers and sends them over:

    kit/picobuild kit/examples/shapes.cpp --send root@pico.local
    ssh root@pico.local shapes

It needs `arm-none-eabi-gcc` (macOS: `brew install --cask gcc-arm-embedded`), and for Rust `rustup target add thumbv8m.main-none-eabi`. In C++ the standard containers work, without exceptions; in Rust `alloc` does, and the module `picolinux` has printing, files and pins. The examples have 3 KB (C), 25 KB (C++) and 38 KB (Rust).

## What only this board has

    pinout; pinout 15                     # the board with its pins: names, what they can do, how they are now
    while true; do temp; sleep 1; done | plot    # any numbers as a line that grows
    img /usr/share/moon.pgm blur edges    # filters, drawn in the terminal
    digit photo.pgm                       # reads one handwritten digit
    while button wait; do led toggle; done   # BOOTSEL, the only button on the board
    pwm 15 1000 50; scope 0 100000        # a wire from GP15 to GP26: draws the signal
    i2c scan; i2c read 0x50 0 16          # sensors on GP4 and GP5
    dmesg -w | oled                       # a display with an SSD1306 on the same pins, as a small terminal
    oled -b "$(temp)"; oled img < /tmp/x  # large letters; pictures
    uart 9600                             # serial port on GP0 and GP1
    crash; crash stack; crash kernel; dmesg    # broken programs die alone
    bench                                 # how fast this board is: flash, RAM, kernel calls, starting a command, files

`/usr/share/examples` has a few scripts. `python3 mac/send.py picture.jpg` sends a picture over USB.

| Where | What |
|---|---|
| `/etc`, `/root`, `/usr/local` | in flash, survive restarts and updates (they are part of `/data`, 1.9 MB). A power cut while writing does not damage other files |
| `/tmp` | in RAM |
| `/bin`, `/usr/share` | part of the image, read-only |

What is different from a big distribution: you log in as root; programs that you run from files are loaded into RAM; all shell variables are exported; the commands know the common options, not all of them (`man NAME` lists those that exist).

## How it fits
| Where | What |
|---|---|
| flash 0x10000000, 348 KB | boot stage, USB, Wi-Fi, TCP/IP, SSH, radio firmware |
| flash 0x1007f000 | device tree |
| flash 0x10080000, 778 KB | kernel, executed in place |
| flash 0x10148000, 46 KB | C library for programs made on the board or with the kit, one copy for all |
| flash 0x10155000, up to 684 KB | read-only root file system; programs also run straight from flash |
| flash 0x10200000, 1984 KB | `/data` (jffs2); the last 64 KB stay free, because every UF2 image writes a block to the end of the flash |
| RAM, 476 KB | Linux, on core 0 |
| RAM, 36 KB + 8 KB | core 1: USB, Wi-Fi, lwIP, SSH, HTTP, flash writes |

Linux owns core 0. Core 1 never runs Linux: it is the "network and USB card", reached through a mailbox in shared RAM and an inter-core interrupt, and it sleeps until there is something to do. It also writes the flash, because nothing can execute from flash during a write. For every connection it borrows a page of memory from Linux (keys, packets, terminal) and gives it back at the end, so an idle board pays nothing for the six people it could serve.

A stock kernel does not fit in this much RAM. `kernel/linux-6.12.123.patch` is mostly removals: 4 KB kernel stacks, one worker, one system queue, no reclaim, softirq or jffs2 threads, small hash tables, a console driver of its own, and devices nobody can see are not created. `kernel/heap.c` replaces the kernel's object allocator: best fit with 4 bytes per object instead of separate pages for every size. The kernel also shares the Cortex-M33's floating-point unit between programs, which Linux does not do on this kind of processor: it stays off until a program uses it, and its registers are only saved when another program wants it. A program full of fractions runs 17 times faster than with software (72 ms and 4.2 ms for the Mandelbrot test). Files in the image are read straight from flash, and nothing that is not in use stays in memory. All of it together took free memory from 100 KB to 300 KB. The programs are one binary that runs in place, so each running command costs 8 KB.

When something breaks:
- there is no MMU: all programs and the kernel share one address space of physical addresses, without virtual memory and without swap, and a program cannot `fork` a copy of itself (it starts others with `vfork` and `exec`)
- memory is protected all the same: a program reaches only its own, the image in flash (read only) and, as root or in the group `gpio`, the chip's devices; the kernel, core 1, other programs and `/data` are closed to it. What does this is the M33's memory protection unit (MPU). It has only eight regions, so the kernel uses it as a small TLB: an access to an area that has no region faults, and when the area belongs to the program it gets one of four regions in turn. The kernel remembers the areas of the running program in a small table, and the code that uses it lies in RAM: so such a fault costs about 2 microseconds instead of more than 20 (measured on the board with `bench`). Every address that a program hands to the kernel is checked, too. This stops mistakes, not a determined attacker with an account on the board: [what is protected, and what is not](docs/security.md)
- a program that touches bad memory, jumps nowhere or overflows its stack gets a signal; the rest keeps running (stack overflows are caught by the M33's stack limit register)
- a kernel fault restarts the board, and `dmesg` then shows where it happened
- each core watches the other through the hardware watchdog, so a hang ends in a restart after 8 seconds
- after three such restarts in a row it starts in safe mode, without the network, `rc.local` and memory protection

## Source
- `kernel/`: RP2350 driver (timer, terminals, flash, faults, restart), object allocator, configuration, patch
- `boot/`: boot stage and core 1: USB bridge, `net.c`, and `ssh.c`, an SSH server written from scratch on top of Monocypher (`boot/crypto`)
- `user/`: init with services and `crontab` (`init.c`), shell (`sh.c`), editors (`edit.c`), files, text, system and network commands, the browser (`web/weblyne.c`) and its pictures (`web/view.c`), TLS (`tls.c`), SSH client (`sshc.c`), SFTP (`sftp.c`), the MCP server (`mcp.c`), packages (`pkg.c`) and their store (`store.c`), the manual (`man.txt`), written from scratch without a C library; `digit.c` and the web page
- `picolyne/`: the language: its compiler, the code generator behind it, runtime, guide, examples and tests
- `cc/`: the C compiler and `awk`, which use that code generator
- `libc/`: the C library in flash and its headers
- `kit/`: programs from a computer: `picobuild`, start code, Rust module, examples
- `tools/`: ELF to bFLT converter, UF2 writer, trainer for the digit network, `mkrepo.py` for package repositories (recipes in `packages/`), `storepage.py` for the page that shows them, letters of the small display (`mkfont.py`)
- `test/`: emulator runner, simulated radio chip (`cyw43.ts`), network, power-cut and hostile-request tests, SSH fuzzer, digit accuracy test; `cases.txt`, 159 small scripts whose output is compared with bash and the GNU tools; random programs for both languages (`ccfuzz.py`, `picofuzz.py`), `fpu.c` for the floating-point registers, TLS servers and forged certificates (`tls.sh`), `pack.sh`, `awk.sh`, `pkg.sh` and `pkg-cut.sh` with power cuts, `keys.py` for the keyboard, `cron.sh` for the timetable, `users.py` with six people at once, `login.sh` for passwords, guessing and foreign pages, `protect.sh` for programs that try to reach the kernel, `versus.sh` for PicoLyne against gcc, `fill.sh` for terminals, `accounts.sh` for users and pages, `session.py` for sessions that stay, `daily.sh` for the commands of every day with backup and restore, `restore-cut.sh` for power cuts during a restore, `pages.py` for the packages with a page, in Chrome, `udp.sh` for datagrams, `update-sign.sh` for signed updates, `guard.sh` for logins and the firewall, `fuzz/` for the code that reads what others send (`test/fuzz/run.sh`), `crowd.py` for six who all send data, `web/` for the browser with keys, mouse and broken pages, `mcp_test.py` with the official MCP client and `mcp_fuzz.py`, `sftp_fuzz.py`

## Build (Linux, or Windows with WSL)
On Ubuntu 24.04, as an ordinary user:

    sudo apt update && sudo apt install -y git make gcc g++ python3 gcc-arm-none-eabi libnewlib-arm-none-eabi cmake ninja-build flex bison bc device-tree-compiler genromfs

Then the sources and the build, which takes a few minutes. Together with the tools it needs about 7 GB:

    mkdir -p ~/pico/src && cd ~/pico &&
    git clone --depth 1 https://github.com/andrei-staicu/picolinux &&
    git clone --depth 1 -b v6.12.123 https://github.com/gregkh/linux src/linux &&
    git clone --depth 1 -b 2.3.1 https://github.com/raspberrypi/pico-sdk src/pico-sdk &&
    git -C src/pico-sdk submodule update --init --depth 1 lib/tinyusb lib/cyw43-driver lib/lwip &&
    cd picolinux && ./apply.sh ../src/linux && ./build.sh

The result is `build/picolinux.uf2` and `build/picolinux-desktop.uf2`. Warnings on the way are normal. After a change, `./build.sh` alone is enough.

**On Windows 11** the same commands should work in Ubuntu under WSL (tried on a fresh Ubuntu 24.04, not yet on Windows itself):

1. In a terminal opened as administrator: `wsl --install -d Ubuntu-24.04`, and restart Windows if it asks for it.
2. Open "Ubuntu 24.04" from the Start menu and choose a user name and a password.
3. Run the commands above in that window. Keep the sources in the home directory of Ubuntu, as they do, not under `/mnt/c`.
4. `cd ~/pico/picolinux/build && explorer.exe .` opens the folder with the two files in the Explorer.

For programs of your own nothing has to be rebuilt: the board has a C compiler and [PicoLyne](picolyne/README.md).

A new Ubuntu machine is made ready with `test/dev/setup.sh`; `test/dev/dev` does the daily work: starts a simulated board and talks to it, runs the languages on the PC, makes a release, runs all tests.

Tests need [rp2350js](https://github.com/c1570/rp2350js) with `test/rp2350js.patch` applied:

    test/run.sh build/picolinux.uf2 commands.txt
    test/pc.sh /tmp/pc && test/cases.py compare /tmp/pc/run.sh   # the programs alone, on the PC; root, qemu-user
    test/power-cut.sh build/picolinux.uf2
    test/update-cut.sh OLD.uf2 NEW.up NEW.bin            # power cuts while the system is renewed; mtd-utils
    test/update.py [build/picolinux-desktop] [OLD.uf2]    # `update` from the question to the new system: wrong lists, a bad network, little room
    test/pkg-new.sh test/dev/dev ssh; test/your-app.sh   # `pkg new` and `pkg make`; the steps of docs/your-app.md, on a board from `dev boot`
    test/games.py; test/chessgame.py; test/chip8.py; test/adventure.py; test/modules.py; test/desk.py    # the packages and the windows; `board` behind it: on a board from `dev boot`
    test/ask.py; test/telegram.py; test/news.py          # the packages that talk to servers, with servers made up here, on a board from `dev boot`
    test/newspage.py                                    # the page with the news, in a browser
    test/command-names.sh                               # commands whose function has an underscore in its name, in a copy of the sources
    test/update-sign.sh OLD.uf2 NEW.up NEW.bin           # which files a board with a key takes; mtd-utils
    test/own-net.sh build/picolinux.uf2                  # the board as an access point, with a guest
    test/udp.sh                                         # datagrams, inside the simulated network
    test/ros.sh ADDRESS; test/apps.sh ADDRESS            # the packages on a running board; the micro-ROS agent, cyclonedds, redis-tools
    RADIO=tap test/net-test.sh build/picolinux.uf2      # root, dnsmasq, sshpass, sshd, mosquitto; through a simulated CYW43439
    test/pkg.sh /tmp/pc/r /tmp/pc/run.sh; test/keys.py /tmp/pc/run.sh
    test/view.py /tmp/pc/r /tmp/pc/run.sh                # pictures, compared with python3-pil, and damaged ones
    test/store.py /tmp/pc/r /tmp/pc/run.sh               # the store, with keys and mouse; in a new /tmp/pc, with python3-pyte

The digit network has 11,274 weights of 8 bits. It gets 99.3% of the 10,000 MNIST test images right, and 99.1% when they are redrawn at another size and go through the cropping and centering that real pictures need (95.6% for a very thin pen).

## Author
PicoLinux and [PicoLyne](picolyne/README.md) are created by [Andrei-Alexandru Staicu](https://github.com/andrei-staicu). `about` says so on the board.

## Made with PicoLinux
- [sc6531e-linux](https://github.com/amorphousneon/sc6531e-linux) by amorphousneon: the shell and the desktop of PicoLinux on a phone with a keypad (Spreadtrum SC6531E, 4 MB of RAM), with Linux 6.12 and drivers of its own.

## Related work
- [pi-pico2-linux](https://github.com/Mr-Bossman/pi-pico2-linux) by Jesse Taube: the first native Linux on the RP2350 (RISC-V cores, 2024), needs external PSRAM
- [rp2350-native-linux](https://github.com/jvanderberg/rp2350-native-linux): Linux 6.12 on the Cortex-M33 with Wi-Fi, SSH, `fork`, swap and processes that are protected from each other; needs 8 MB of PSRAM and 16 MB of flash
- [stm32h7-linux](https://github.com/rota1001/stm32h7-linux): Linux 7.0 in the 1 MB of RAM inside an STM32H750, with BusyBox; no network
- Protection between processes by a memory protection unit is older than this project: Linux had it on [Blackfin](https://lkml.iu.edu/hypermail/linux/kernel/0907.1/02826.html), and Emcraft had it in their [uClinux for Cortex-M3 and M4](http://electronicdesign.com/embedded/practical-advice-running-uclinux-cortex-m3m4)
- [pico-rv32ima](https://github.com/tvlad1234/pico-rv32ima): Linux inside a RISC-V emulator on a Pico, needs external RAM
- [pico-linux](https://github.com/ElectroBoy404NotFound/pico-linux): based on it, for the first Pico, with an SD card and external RAM. Not related to this project, in spite of the similar name

## License
PicoLinux and PicoLyne are free software under the [GNU General Public License, version 2](LICENSE). The programs that you write in PicoLyne are yours: what the compiler puts into them of its own sets no condition on how you share them. One more permission: the boot stage (`boot/`, with `kernel/shm.h`) may be combined with pico-sdk and the CYW43 driver, and the result shared, under the licenses that those have.

The parts by others keep their licenses. Linux and the changes to it: GPL-2.0. pico-sdk and lwIP: BSD-3-Clause. Monocypher: BSD-2-Clause or CC0. The CYW43 driver and the firmware of the radio: the license in `lib/cyw43-driver/LICENSE.RP` of pico-sdk, for chips by Raspberry Pi only. The digit network was trained on MNIST (Yann LeCun, Corinna Cortes). The photo `docs/pico-2-w.png` is by Raspberry Pi Ltd, from their [documentation](https://github.com/raspberrypi/documentation), [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/), with the margins cut off. PicoLinux is not made or endorsed by Raspberry Pi Ltd; Raspberry Pi is a trademark of theirs.
