echo 'a  b' "c  d" e\ f
printf '%s ' "a\$b" 'a\$b' "a\\b" "a\"b"; echo
V=x
echo "$V"y '$V' "${V}z" $V"$V"
echo a"b"'c'd
