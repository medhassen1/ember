for i in 1 2; do echo $i; done > loop.txt
cat loop.txt
if true; then echo in-if; fi > if.txt
cat if.txt
{ echo a; echo b; } > grp.txt 2>&1
cat grp.txt
while read x; do echo "got $x"; done < loop.txt
