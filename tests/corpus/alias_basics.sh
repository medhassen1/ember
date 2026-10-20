alias ll='echo long'
ll
unalias ll
ll 2>/dev/null; echo $?
