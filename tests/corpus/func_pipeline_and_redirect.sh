f() { echo out; echo err >&2; }
f 2>/dev/null
f 2>&1 | sort
f > f.txt 2>/dev/null; cat f.txt
g() { cat; }
echo piped | g
