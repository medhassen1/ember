echo() { printf 'wrapped:%s\n' "$*"; }
echo hi there
unset -f echo
echo plain
