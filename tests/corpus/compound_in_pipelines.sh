printf 'b\na\nc\n' | { sort; echo end; }
echo one two | while read a b; do echo "$b $a"; done
for i in 3 1 2; do echo $i; done | sort
if true; then echo yes; fi | cat
