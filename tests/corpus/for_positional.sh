set -- one "two words" three
for a; do echo "<$a>"; done
for a in "$@"; do echo "[$a]"; done
for a in $*; do echo "($a)"; done
