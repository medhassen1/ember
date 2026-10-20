n=0
while [ $n -lt 2 ]; do n=$((n+1)); false; done; echo $?
while false; do :; done; echo $?
n=0; while [ $n -lt 2 ]; do n=$((n+1)); done; echo $?
