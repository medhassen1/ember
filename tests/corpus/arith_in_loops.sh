i=0; s=0
while [ $i -lt 5 ]; do i=$((i+1)); s=$((s+i)); done
echo $s
for n in 1 2 3; do echo $((n*n)); done
