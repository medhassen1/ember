printf 'a b c\n' | { read x y; echo "[$x][$y]"; }
printf 'only\n' | { read x y; echo "[$x][$y]"; }
printf 'x\\ y\n' | { read -r a; echo "[$a]"; }
printf 'no newline' | { read a; echo "rc=$? [$a]"; }
