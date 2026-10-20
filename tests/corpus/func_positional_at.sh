f() { for a in "$@"; do echo "<$a>"; done; }
f "a b" c ""
f
g() { f "$@" extra; }
g 1 "2 3"
