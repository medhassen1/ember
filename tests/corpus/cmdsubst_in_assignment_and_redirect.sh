f=$(echo out.txt)
echo data > $(echo "$f")
cat $f
cat < $(echo $f)
