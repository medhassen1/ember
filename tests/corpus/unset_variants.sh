V=1; unset V; echo "${V-gone}"
f() { :; }; unset -f f; type f >/dev/null 2>&1; [ $? -ne 0 ] && echo not-found
unset NOT_SET_ANYWAY; echo $?
