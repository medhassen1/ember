for i in 1 2; do
  for j in a b; do break 5; done
  echo "after inner $i"
done
echo end
