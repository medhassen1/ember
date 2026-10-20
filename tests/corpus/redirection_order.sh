echo a > o.txt 2>&1
ls /nonexistent > e.txt 2>&1
wc -l < e.txt | tr -d ' '
echo b 1>&2 2>/dev/null
echo c >&2 2>&1 | cat
