printf 'a\nb\nc\n' > in.txt
while read line; do echo "got $line"; done < in.txt
printf 'x y\n  z  \n' | while read a b; do echo "[$a][$b]"; done
