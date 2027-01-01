#!/bin/sh
# pkg new NAME [c | sh | lib]: a folder to begin a package in. pkg make NAME: packs it. The folder is one for tools/mkrepo.py, too.
no() { echo "pkg: $*" >&2; exit 1; }
name() { case $1 in ""|[!A-Za-z0-9]*|*[!A-Za-z0-9._+-]*) no "'$1': a name has letters, digits and -+._" ;; esac; [ ${#1} -le 31 ] || no "$1: a name has 31 letters at most"; case $1 in picolinux*) no "$1 is the system itself" ;; esac; }
inside() { case $1 in ""|/*|..|../*|*/..|*/../*) no "pkg.txt: '$1' has to be a place inside the package" ;; esac; }
if [ "$1" = new ]; then
	n=$2; k=${3:-lyne}; name "$n"; [ ! -e "/bin/$n" ] || no "$n is a command of the system; take another name"; [ ! -e "$n" ] || no "$n is here already"
	case $k in lyne|c|sh) ;; lib) case $n in [0-9]*|*[!A-Za-z0-9_]*) no "$n: import needs a name of letters, digits and _" ;; esac ;; *) no "$k: lyne, c, sh or lib" ;; esac
	mkdir "$n" || exit 1
	if [ $k = lib ]; then
		printf '# %s: says hello. In a program: import %s, then print %s.hello("Ana")\ndef hello(who):\n    return "Hello, {who}, from %s!"\n' "$n" "$n" "$n" "$n" > "$n/$n.lyne" && printf 'version 1.0\ntext A PicoLyne module that says hello\nkind tool\nabout For programs of your own: import %s\nfile %s.lyne share/lyne/%s.lyne\n' "$n" "$n" "$n" > "$n/pkg.txt" || { rm -r "$n"; no "could not write; is there room? df"; }
		echo "$n/$n.lyne is the module, $n/pkg.txt says what the package is. Then: pkg make $n"; exit
	fi
	case $k in
	c) printf '/* %s: says hello */\n#include <stdio.h>\nint main(int argc, char **argv)\n{\n\tprintf("Hello, %%s, from %s!\\n", argc > 1 ? argv[1] : "you");\n\treturn 0;\n}\n' "$n" "$n" ;;
	sh) printf '#!/bin/sh\n# %s: says hello\necho "Hello, ${1:-you}, from %s!"\n' "$n" "$n" ;;
	lyne) printf '#!/bin/picolyne\n# %s: says hello\nwho = "you"\nif args() > 0: who = arg(1)\nprint "Hello, {who}, from %s!"\n' "$n" "$n" ;;
	esac > "$n/$n.$k" && printf 'version 1.0\ntext Says hello\nkind tool\nstart %s\nabout A few sentences for the store.\nbin %s.%s\n' "$n" "$n" "$k" > "$n/pkg.txt" || { rm -r "$n"; no "could not write; is there room? df"; }
	echo "$n/$n.$k is the program, $n/pkg.txt says what the package is. Then: pkg make $n"; exit
fi
d=${2%/}; [ -f "$d/pkg.txt" ] || no "$d/pkg.txt is not there; pkg new NAME makes one"
n=${d##*/}; case $n in .|..) n=$(cd "$d" && pwd); n=${n##*/} ;; esac; name "$n"
t="$d/.make"; rm -rf "$t"; mkdir "$t" || exit 1; trap 'rm -rf "$t" "$o.new"' EXIT; trap 'exit 1' INT TERM
version= text= needs= any= bar='|'
while read -r k v || [ "$k" ]; do
	case $k in
	""|"#"*) continue ;;
	version) version=$v ;; text) text=$v ;; needs) needs=$(echo "$v" | tr -s ', ' ' ') ;;
	kind) case $v in game|ai|robot|web|home|tool) ;; *) no "pkg.txt: kind is game, ai, robot, web, home or tool" ;; esac ;;
	system|start|about) ;;
	bin) s=${v%% as *}; b=${v##* as }; [ "$b" != "$v" ] || { b=${s##*/}; b=${b%.*}; }; name "$b"; [ -f "$d/$s" ] || no "$d/$s is not there"; mkdir -p "$t/bin"; b=$t/bin/$b; any=1
		case $s in
		*.c) cc "$d/$s" -o "$b" || no "$s does not compile" ;;
		*.cpp|*.cc|*.rs) no "$s: C++ and Rust are compiled on a computer, with tools/mkrepo.py" ;;
		*.lyne) picolyne -o "$b" "$d/$s" || no "$s does not compile" ;;
		*.sh) sh -n "$d/$s" || no "$s has a mistake" ;;
		esac
		case $s in *.c) ;; *) { i=; read -r i < "$d/$s"; case $s:$i in *:"#!"*) ;; *.lyne:*) echo '#!/bin/picolyne' ;; *.sh:*) echo '#!/bin/sh' ;; esac; cat "$d/$s"; } > "$b" || no "no room" ;; esac
		chmod 755 "$b" ;;
	file) s=${v%% *}; f=${v##* }; f=${f#/usr/local/}; [ "$s" != "$v" ] || no "pkg.txt: file NAME share/$n/NAME"; inside "$f"; [ -f "$d/$s" ] || no "$d/$s is not there"; case $f in */*) mkdir -p "$t/${f%/*}" ;; esac; case $f in share/lyne/*.lyne) picolyne -o "$t/x" "$d/$s" || no "$s does not compile"; rm -f "$t/x" ;; esac; cp "$d/$s" "$t/$f" || no "no room"; any=1 ;;
	*) no "pkg.txt: what is '$k'?" ;;
	esac
	case $v in *"$bar"*) no "pkg.txt: $k may not have a $bar" ;; esac
done < "$d/pkg.txt" || exit 1
case $version in [0-9]*) ;; *) no "pkg.txt needs a version, such as 1.0" ;; esac; case $version in *[!A-Za-z0-9.+-]*) no "pkg.txt: version $version" ;; esac
[ "$text" ] || no "pkg.txt needs a text: what it does, in one line"; [ "$any" ] || no "pkg.txt names no files"
o=$n-$version.tgz; printf '%s\n%s\n' "$n $version${needs:+ $needs}" "$text" > "$t/.pkg" && (cd "$t" && tar cz .pkg $(ls)) > "$o.new" && tar tzf "$o.new" > /dev/null && mv "$o.new" "$o" || no "could not be packed; is there room? df"
echo "$o: $(wc -c < "$o") bytes. pkg install $o"
