for i in 1 2 3; do
  for j in a b c; do
    if [ $j = b ]; then continue 2; fi
    echo $i$j
  done
done
for i in 1 2 3; do
  for j in a b; do
    if [ $i = 2 ]; then break 2; fi
    echo $i$j
  done
done
echo done
