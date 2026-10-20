for i in 1 2 3; do
  if [ $i = 1 ]; then
    echo one
  elif [ $i = 2 ]; then
    if true; then echo two; fi
  else
    echo other
  fi
done
