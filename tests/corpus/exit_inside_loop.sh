for i in 1 2 3; do
  echo $i
  if [ $i = 2 ]; then exit 7; fi
done
echo not-reached
