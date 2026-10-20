for w in a b ab abc x1 X1 "" "a b"; do
  case "$w" in
    a|b) echo "[$w] single";;
    ab?) echo "[$w] ab-plus";;
    [a-z][0-9]) echo "[$w] letter-digit";;
    "") echo "[empty]";;
    *" "*) echo "[$w] has space";;
    *) echo "[$w] other";;
  esac
done
