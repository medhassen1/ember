# Recursion, local variables, return codes and traps.
trap 'echo "cleanup done"' EXIT

fib() {
  local n=$1
  if [ "$n" -lt 2 ]; then echo "$n"; return; fi
  local a b
  a=$(fib $((n - 1)))
  b=$(fib $((n - 2)))
  echo $((a + b))
}

is_even() { [ $(($1 % 2)) -eq 0 ]; }

for n in 0 1 2 3 4 5 6 7 8 9 10; do
  if is_even "$n"; then kind=even; else kind=odd; fi
  echo "fib($n)=$(fib $n) ($kind)"
done

depth() { if [ "$1" -gt 0 ]; then depth $(($1 - 1)); else echo bottom; fi; }
depth 50
