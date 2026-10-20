# Heredocs, printf, arithmetic and loops working together.
total=0
cat <<'EOF2'
item        qty    price
----        ---    -----
EOF2
for line in "apple 3 120" "pear 10 45" "melon 1 399"; do
  set -- $line
  cost=$(( $2 * $3 ))
  total=$(( total + cost ))
  printf '%-10s %3d %8.2f\n' "$1" "$2" "$(( $3 ))"
done
cat <<EOF2
total cents: $total
average: $(( total / 3 ))
EOF2
