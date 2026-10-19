x=$(exit 3); echo $?
y=$(true); echo $?
z=$(false) ; echo $?
echo $(exit 5) ; echo $?
a=$(exit 2) b=$(exit 0); echo $?
