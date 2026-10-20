eval echo hello
eval 'x=5; echo x=$x'
cmd='echo one; echo two'
eval "$cmd"
eval; echo "rc=$?"
eval false; echo "rc=$?"
eval 'f() { echo defined-by-eval; }'
f
