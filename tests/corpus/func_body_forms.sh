f() ( echo subshell-body; )
f
g() if true; then echo if-body; fi
g
h() for i in 1 2; do echo for-$i; done
h
k() { echo group; }
k
