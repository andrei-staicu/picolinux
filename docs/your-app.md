# Your app in the store

You write a program on the board, pack it there, and try it. If you like, it can then go into the [store](https://andrei-staicu.github.io/picolinux/store.html), where every PicoLinux board can install it. You need PicoLinux 1.15 or later.

## 1. Write it, on the board
`pkg new` makes a folder with a program that works already. It is in PicoLyne; `pkg new hello-you c` begins one in C, `pkg new hello-you sh` one for the shell.

```sh board
cd
pkg new hello-you
picolyne hello-you/hello-you.lyne Ana
```

Change the program with `nano hello-you/hello-you.lyne`, or with CodeLyne on the desktop.

## 2. Say what it is
The file `pkg.txt` in the folder describes the package:

| Line | What it says |
|---|---|
| `version 1.0` | goes up with every change: 1.10 is later than 1.9 |
| `text Says hello` | what it does, in one line |
| `kind tool` | its page in the store: `game`, `ai`, `robot`, `web`, `home` or `tool` |
| `start hello-you` | what the store runs when somebody opens it; leave it out if there is nothing to open |
| `about ...` | a few sentences for the store |
| `bin hello-you.lyne` | a program; it becomes the command `hello-you`. There may be several |
| `file data.txt share/hello-you/data.txt` | any other file; it goes to `/usr/local/share/hello-you/data.txt` |
| `needs other-package` | packages that have to be there, too |
| `system 1.15` | the oldest PicoLinux it works on |

Plain ASCII, and no `|`.

## 3. Pack it and try it
```sh board
pkg make hello-you
pkg install hello-you-1.0.tgz
hello-you Ana
pkg files hello-you
pkg remove hello-you
```

`pkg make` compiles C, looks for mistakes in the others, and says what is missing. The `.tgz` works on any board: copy it there and `pkg install` it. That way asks nobody, and nobody has checked it either: install only files from people you trust.

## 4. Send it in
On a computer, make a fork of [picolinux](https://github.com/andrei-staicu/picolinux) on GitHub and clone it. In that folder, fetch yours from the board:

```sh computer
scp -r root@pico.local:hello-you packages/
```

Then put it into your fork, and open a pull request on GitHub:

```sh
git checkout -b hello-you
git add packages/hello-you
git commit -m "Package: hello-you"
git push -u origin hello-you
```

Say in it what the program does and on what you have tried it: a real board, with which version. If something was not tried, say that, too.

## 5. What happens then
Andrei reads the source, tries the package, and asks when something is not clear. Only what he approves goes into the list, and he signs that list with a key that only he has; boards take nothing else. There is no promise of when, or that everything is taken.

It helps when the package

- does one thing, and `Ctrl-C` or `q` ends it;
- is small: `/data` has 1.9 MB for everything, and a new version of the system needs 1.4 MB of that for a while;
- comes with its source, under a licence that lets others pass it on, and uses no names, pictures or texts of others without their permission;
- says when it talks to the internet, and to whom, and never asks for passwords that it does not need.
