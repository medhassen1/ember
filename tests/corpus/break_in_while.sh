n=0
while true; do
  n=$((n+1))
  [ $n -ge 5 ] && break
  [ $((n % 2)) = 0 ] && continue
  echo odd $n
done
echo "n=$n"
