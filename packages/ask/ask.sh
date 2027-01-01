#!/bin/sh
# ask: a question to a language model, on a computer of yours (Ollama, LM Studio, llama.cpp) or in the internet, with your key.
#   ask setup                     where it is, its name, the key         ask what is a fuse for    one question
#   dmesg | ask "what is wrong?"  with what a command says               ask                       a talk: it remembers what was said
# The settings are in ~/.ask, which only you can read. The key is in no command, so ps and the logbook do not show it.
umask 077; D=$HOME/.ask; C=$D/curl; P=askio; T=/tmp/.ask.$$
no() { echo "ask: $*" >&2; exit 1; }
send() { $P body "$M" "$T/talk" > "$T/body" && curl -sS -K "$C" -y 180 -d @"$T/body" | $P read "$T/talk"; }
if [ "$1" = setup ]; then
	mkdir -p "$D"; echo "Ollama on a computer here: http://192.168.1.20:11434/v1   OpenAI: https://api.openai.com/v1"
	printf 'Address: '; read -r u; u=${u%/}; case $u in http://?*|https://?*) ;; *) no "an address begins with http:// or https://" ;; esac; case $u in *[\"\ \\]*) no "this is no address" ;; esac
	printf 'Model (llama3.2, gpt-4o-mini, ..): '; read -r m; [ "$m" ] || no "a model needs a name"
	printf 'Key (Enter when there is none; it is not shown): '; read -rs k; echo; case $k in *[\"\ \\]*) no "a key has no blanks and no quotes" ;; esac
	case $u in http://*) [ -z "$k" ] || echo "Careful: http is not encrypted, everybody on the way can read the key." ;; esac
	{ echo "url = \"$u/chat/completions\""; echo 'header = "Content-Type: application/json"'; [ -z "$k" ] || echo "header = \"Authorization: Bearer $k\""; } > "$C" && echo "$m" > "$D/model" || no "could not write $D"
	echo "Kept in $D. Now: ask how are you"; exit
fi
[ -f "$C" ] || no "not set up yet: ask setup"; M=$(cat "$D/model"); mkdir "$T" || exit 1; trap 'rm -rf "$T"' EXIT; trap 'exit 130' INT TERM HUP; : > "$T/talk"
if [ $# -gt 0 ]; then
	{ echo "$*"; [ -t 0 ] || { echo; head -c 6000; }; } | $P add user "$T/talk" && send; exit
fi
[ -t 0 ] || { head -c 6000 | $P add user "$T/talk" && send; exit; }
echo "$M. An empty line ends the talk, Ctrl-C too."
while printf '\033[1m> \033[0m'; read -r q && [ "$q" ]; do echo "$q" | $P add user "$T/talk"; send; done
