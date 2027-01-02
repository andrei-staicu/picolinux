# What is protected, and what is not

PicoLinux runs on a chip without a memory management unit, with 520 KB of RAM. This page says what stands between the board and others, what does
not, and how each thing was tried. The attacks below were tried in the simulator, which executes the released image, or on a PC; what has been
confirmed on a real board is listed at the end.

## The short version
- Meant for: a network at home, in a lab or in a workshop, behind a router. **Do not open its ports to the internet.**
- Whoever has the SSH password, or a key without `--only`, controls the board completely. So does whoever holds it in his hands: the USB
  console asks for no password, and the flash can be read out with the BOOTSEL button.
- Nothing in the flash is encrypted: the Wi-Fi password, the SSH host key and your files are there as they are. The SSH and page passwords are kept
  as salted sums (PBKDF2-SHA256, 3000 rounds, which is little: take long passwords).
- The boot does not check who made the system. Signatures are checked once, when a new version is installed.

## No MMU: what that means
The Cortex-M33 has no memory management unit, so this is Linux without one (`nommu`):
- There is one address space. Programs and the kernel use physical addresses; no program has a map of its own, there is no swap, and there is no `fork`, only `vfork` and `exec`.
- There is isolation, and hardware enforces it: the memory protection unit (MPU). A program that reaches for the memory of the kernel, of core 1 or of another program is stopped with a signal.
- An MPU says who may touch an address, and nothing more. It has eight regions, which the kernel changes while programs run. Memory in pieces can run out although enough is free in total, and one program can use up what all need.
- Not protected: in safe mode (after three restarts in a row that a fault caused) the MPU is off. Programs of root and of the group `gpio` reach the registers of the chip's devices, and through them can stop the board.
- So take it as a guard against mistakes. It is **not a barrier against a hostile user** with an account on the board.

## From people on the network
| What | How |
|---|---|
| SSH | off until there is a password or a key. Curve25519, Ed25519, ChaCha20-Poly1305 and strict key exchange, nothing older. No post-quantum key exchange |
| Guessing | after five wrong passwords an address waits 5 s, then up to 320 s; a new connection from there is refused before it costs anything. Six addresses are remembered: somebody with many of them gets more tries |
| The page | off until `web on`, then open to everybody until `web password`. HTTP, so whoever can listen to the network reads the password and the pages |
| Pages of other sites in your browser | requests under a foreign name or from a foreign page are refused; what changes something needs POST |
| Too many connections | places, packets and memory are counted for each connection, and those who do not log in lose theirs. Somebody on the same network can still keep the page busy, or the radio |
| `firewall` | who may connect to SSH, the page and servers of your own, by address and port. Looked at for the first packet of a connection, before it costs memory. Not for ping, for mDNS, or for addresses and names in a network of the board's own. An address in the same network can be forged |
| `last`, `lastb` | who came in, from where and how; who gave wrong passwords. In RAM: a restart empties it, so an intruder can, too. Keys that were refused are not counted, since every client offers all it has |
| The network of the board's own | WPA2 with your password, or open. Its six addresses go to whoever asks: a guest who asks under many names can take the places of others |
| https, ssh from the board | certificates and known computers are checked; TLS 1.3 only. `curl -k`, `wget -k` and `ssh -y` do not check |

## From a new version, a package
- A list of packages is signed (Ed25519) and has the SHA-256 of everything, the system and the news that `update` shows, too. An older list is refused.
- A `.up` file given by hand: with a `key` in `/etc/pkg.conf`, `update` takes it only when it is signed with that key
  (`tools/sign.py sign picolinux.up signed.up`). `-f` takes any. Without a key there is only a sum, which shows damage and nothing else.
- What is checked is the copy in the flash that the boot stage will read, not only the file.
- The board asks for a new version only when somebody types `update`, `pkg` or opens the store. Never by itself.
- A signed **older** version is accepted when it is given by hand. If it had a hole, the hole is back.
- `pkg install FILE.tgz` checks nothing: it is for packages that you made.

## Connections (1.16)
- `tailscale`: an unofficial client. What may come in is decided by the access rules of your tailnet, checked on the board for each connection, and
  then by `firewall` and the SSH password or key as always. The keys are in `/etc/tailscale`, readable for root only and not encrypted: whoever holds the board has them. Remove
  a lost board from your tailnet.
- `wireguard`: its key lies in `/etc`, readable for root only. With `AllowedIPs = 0.0.0.0/0` nothing goes around the tunnel while the other end is silent, except to the board's own network. Before the
  tunnel is up after a start, and if the program itself ends, packets go out directly: it is no "kill switch".
- `bluetooth`: `serial` and `terminal` ask for six digits that only the board shows (LE Secure Connections, passkey), and pass nothing before. The radio answers only while one of the commands runs.
  What `scan`, `near` and `sensors` show is not protected by anything and can be forged.
- `folder`: the other computer's key is checked as with `ssh`. The board's key opens an account there: give it one that may do little.
- `mail`, `notify`: certificates are checked, and a password goes to no server without encryption. Passwords and tokens are in files of their owner, not in commands.
- A small update is signed like a whole one, or its sum stands in the signed list; the finished system is checked in the flash before the board starts it.

## Between the users of a board
Users that `adduser` makes cannot read passwords and files of others, change the system, or reach the memory of the kernel, of core 1 and of other
programs: the memory protection unit sees to that. Pages run as `www`, or as the user in whose folder they lie; with `chmod u+s` as their owner.

This is good against mistakes, and against programs and AI models that go too far. It is not made for people who attack each other on one board:
- Everybody shares 420 KB of RAM and one processor. A user can use them up, or hold `/dev/pico`, and with it Wi-Fi commands and pins for all, until
  root stops him. There are no limits for each user.
- Users with pins (`adduser` gives them, `--no-pins` does not; `www` has them) reach the registers of most devices. The chip itself keeps them from DMA, flash and watchdog, but
  they can stop the board, or its flash, by switching the wrong thing off.
- `su - NAME` in a terminal of root leaves that terminal in the hands of the user's programs, also after the shell has ended. For somebody you do not
  trust, use a key of his own: `sshkey add --only 'su - NAME'`.
- In `/tmp` the kernel does not follow links that others have put there (since 1.12.8), but somebody can still take a name before your script does. `mktemp` helps.
- When a user has been removed, the next one can get his number, and with it the files that he left.
- `ps` and `dmesg` show everybody what runs and what it says. Do not put passwords into commands.

## How it was tried
- `test/fuzz/run.sh`: the parts that read what others send, built for a PC with the checks for addresses and undefined behaviour, against changed inputs. `up`: `.up` files, their unpacker, the
  search for their pieces in the flash. `net`: all of core 1's network code with the real lwIP: frames, DHCP, names, the page, SSH before the login, calls, servers, with memory running out.
  `user`: pictures for `img` and `digit`, `tar`, `gzip`. `test/ssh_fuzz.c` does SSH messages behind the encryption.
- `test/accounts.sh`: what users and pages may not do. `test/protect.sh`: programs that reach for the memory of others. `test/login.sh`: guessing, foreign pages, connections that lead nowhere.
  `test/guard.sh`: logins and firewall. `test/pkg.sh`, `test/update.py`, `test/update-sign.sh`, `test/update-cut.sh`: signatures, damage, power cuts.

## On a real board
- Confirmed: programs cannot reach the memory of the kernel, directly or through a system call (`selftest` tries it each time, so a line that begins with
  `crash` in `dmesg` after it is the proof and not a fault); logins with password and key; the radio with one router; a network of the board's own, with WPA2 and one guest.
- Five power cuts in the middle of writing to `/data`, by pulling the cable: every file was whole, the settings were the same.
- One mistake that was found there: up to 1.12.7 the board restarted when it went from its own network back to another one.

## What was never tried
- On a real board: the attacks above, the quality of the chip's random numbers, many guests.
  The simulator checks what programs reach, but not what the kernel itself does against the protection unit: one mistake of that kind was found only by reading (1.12).
- Attacks on the electronics, on timing or on power consumption.
- Nobody from outside has looked at the code. The SSH server, the TLS client and the web server were written for this board; only the
  cryptography itself (Monocypher) and TCP/IP (lwIP) are widely used code.

If you find something: [open an issue](https://github.com/andrei-staicu/picolinux/issues), or write to the author first when it is serious.
