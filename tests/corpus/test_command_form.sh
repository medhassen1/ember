test 1 -lt 2; echo $?
test -n abc -a -z ""; echo $?
test; echo $?
test -d /; echo $?
if test -f /nonexistent; then echo yes; else echo no; fi
