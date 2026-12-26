#!/bin/sh
# cowsay TEXT, or the first line of the input
t="$*"; [ "$t" ] || read -r t
line=$(printf '%s' "$t" | sed 's/./-/g')
printf ' _%s_\n< %s >\n -%s-\n' "$(printf '%s' "$line" | tr '-' '_')" "$t" "$line"
cat <<'END'
        \   ^__^
         \  (oo)\_______
            (__)\       )\/\
                ||----w |
                ||     ||
END
