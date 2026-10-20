f() { echo "$1"; }
f one
unset -f f
f one
echo after
