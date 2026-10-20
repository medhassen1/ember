show() { echo "$1-$2"; }
for a in 1 2; do
  for b in x y; do
    show $a $b
  done
done
