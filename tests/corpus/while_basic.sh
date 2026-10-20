n=0
while [ $n -lt 3 ]; do echo $n; n=$((n+1)); done
echo "n=$n"
while false; do echo never; done; echo "rc=$?"
