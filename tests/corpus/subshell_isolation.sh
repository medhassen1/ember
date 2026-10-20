V=outer
( V=inner; cd /; echo $V )
echo $V
(exit 3); echo $?
