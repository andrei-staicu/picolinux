# The board and everything around it

What came with 1.16. Every part below was tested against an independent partner, in the simulator; **what has been tried on a real board is listed at the end.** Each package comes from the store: `store`, or `pkg install NAME`.

| | What for | In flash | RAM while it runs |
|---|---|---|---|
| [`tailscale`](#from-anywhere-tailscale) | SSH to the board from anywhere, without an open port | 28 KB | about 150 KB |
| [`wireguard`](#a-vpn-wireguard) | a VPN service, your router, a server of yours | 15 KB | @WGM@ |
| [`bluetooth`](#bluetooth) | sensors, who is near, a line to your telephone | 16 KB | @BTM@ |
| [`notify`](#messages) | a message to Discord, Telegram, ntfy, a mailbox or a webhook | 3 KB | nothing in between |
| `folder`, part of the system | files of another computer, here | | 75 KB while in use |
| `mail`, part of the system | e-mail out of any script | | nothing in between |

`tailscale` and `wireguard` exclude each other: one tunnel at a time.

On the desktop all of them are in **Settings**, page **Connections**: each line says how it stands and has a button for the next step, such as Install, Turn on or Turn off.

## From anywhere: Tailscale
For those who have [Tailscale](https://tailscale.com) on their computer or telephone:

    pkg install tailscale
    tailscale up                          # shows an address; open it, log in, and the board is in your tailnet
    tailscale status                      # its address, and who else is there
    tailscale ip
    tailscale down                        # off; `up` brings it back without the address
    tailscale logout                      # forgets the key

Then `ssh root@100.x.y.z` works from every device of your tailnet, wherever the board is. It starts again with the board. `--authkey KEY`, `--hostname NAME` and `--login-server URL`, for a server of your own such as Headscale, are known, too.

**This is an unofficial client, written for this board from what Tailscale publishes. It is not made, checked or supported by Tailscale Inc.** If they change something, it may stop until it is repaired here. What it does: the board as one device of the tailnet, IPv4, the access rules for what comes in, direct connections where both sides find a way, and the relays where they do not. What it does not: exit nodes, subnet routes, MagicDNS, Tailscale SSH, Funnel, Taildrop. It needs more than half of the free memory: the desktop still opens beside it, larger programs may not. The admin console shows a version such as 1.80.0-picolinux and offers an update for it: that number only tells which generation of the protocol this client speaks. Repairs for it come with `pkg upgrade`, not from Tailscale.

## A VPN: WireGuard
Your VPN service, router or server gives you a `.conf` file:

    scp home.conf root@pico.local:
    wireguard up home.conf                # from now on with every start of the board
    wireguard status                      # who answers, and what has gone through
    wireguard down
    wireguard key                         # a key pair, for the other side to know the board

With `AllowedIPs = 0.0.0.0/0` everything from the board goes through the tunnel, except for the network that it is in: SSH from there still works. IPv4, one tunnel at a time. A VPN hides what you do from the network that you are in, and not from who runs the other end. It is not Tor.

## Bluetooth
Low Energy only: no headphones, no keyboards, no files. Wi-Fi goes on at the same time, over the same antenna.

    pkg install bluetooth
    bluetooth scan                        # who is near, the nearest first
    bluetooth near "My telephone" && led on     # a condition for scripts
    bluetooth sensors                     # a line for each reading of thermometers and contacts that speak BTHome
    bluetooth send temperature=21.5       # the board as such a sensor: Home Assistant finds it by itself
    bluetooth serial picolyne robot.lyne  # joins a program to a Bluetooth terminal app
    bluetooth terminal                    # a command line on the telephone, without Wi-Fi

`serial` and `terminal` use the Nordic UART service, which apps such as nRF Toolbox and Serial Bluetooth Terminal know. Nothing passes before the two are paired with six digits that the board shows; a telephone is asked for them once, and `bluetooth forget` ends that. Whoever is paired has the command line with `terminal`, as root. What `scan`, `near` and `sensors` read is not encrypted and can be forged by anybody near: use `near` for a light, not for a lock.

## Messages

    pkg install notify
    notify setup                          # Discord, Telegram, ntfy, a webhook or e-mail; again for a second place
    notify "The oven is hot"
    df -h /data | notify
    notify -t family "Dinner"             # to another place

And in PicoLyne:

    import notify
    if analog(26) > 2.5: notify.message("The soil is dry")

Addresses and tokens stay in `~/.notify`, which only you can read, and are never part of a command. `mail setup` is for e-mail alone: `echo "It is 31 C" | mail -s "The board" me@example.org`. Gmail, Yahoo and iCloud want an app password.

## A folder of another computer
Files of your computer in a directory of the board: programs on the board read and write them there, and nothing is copied. Step by step:

1. **On your computer, allow SSH, once.**
   - Mac: System Settings > General > Sharing, turn on **Remote Login**. The same page shows the name of the Mac, such as `MacBook.local`.
   - Linux: install `openssh-server`.
   - Windows: Settings > System > Optional features, add **OpenSSH Server**, and start the service of that name.
2. **On the board:** on the desktop open Settings, the page **Connections**, and press **Connect** beside Folder. In a terminal, type `folder-setup`.
3. **Answer three questions:** the name or address of your computer, your user name there, and the directory (Enter takes Documents). The first time the board shows the fingerprint of your computer and asks whether you trust it, then it asks for your password there, once. It is not kept: from then on the board has a key of its own.
4. **Use it.** The files are in `/root/Documents`, also in Files on the desktop.
5. **End it** with the button **End** on the same page, or `folder off /root/Documents`.

Without the questions:

    ssh-keygen                            # once: a key for the board; ssh-copy-id takes it to the other computer
    ssh-copy-id ana@mac.local
    folder ana@mac.local:Documents /root/mac
    folder off /root/mac

After a restart of the board it has to be connected again. When your computer is away, a program that reads gets an error after ten seconds, and the folder comes back by itself. To take the right away from the board, remove its line from `~/.ssh/authorized_keys` on your computer.

## For programs of your own
Two libraries for PicoLyne: `stats` (mean, median, spread, slope, smoothing) and `settings` (a file that people can read and edit). In C, packages get a network interface with `/dev/pico`'s `tun` and the radio with `hci`: see `packages/tailscale/board.h` and `packages/bluetooth/hci.h`.

## How each part was tested
| | The other side in the test |
|---|---|
| `tailscale` | Headscale 0.26.1, a free server for the same protocol, and a second copy of this client on a PC. On a real board also Tailscale's own servers and an official client, see below |
| `wireguard` | a WireGuard written in Python for the test, with the cryptography of its library |
| `bluetooth` | Google's Bumble, and the library with which Home Assistant reads BTHome |
| `notify`, `mail` | servers that take what Discord, Telegram, ntfy and a mail server take. Not yet the real ones |
| `folder` | OpenSSH |

On a real Raspberry Pi Pico 2 W:
- `tailscale`, with Tailscale's own servers and a Mac with the official client in the same network: joining, SSH both before and after the keys change, 36 KB/s, a restart of the board, `down`; and the web page of the board on a telephone over mobile data. Not yet: a connection that has to go through a relay.
- `bluetooth`: `scan`, `send`, and Wi-Fi at the same time. Not yet: a thermometer, and pairing with a telephone.
- `folder` with a Mac, reading at 73 KB/s, and writing.
- `notify` with the real Telegram and ntfy.sh. Not yet: Discord and e-mail.
- Small updates, forth and back.
- `wireguard`: not yet on its own. It shares its encryption with `tailscale`.
