[ ! a = b ]; echo $?
[ ! ]; echo $?
[ ! x ]; echo $?
[ a = a -a b = b ]; echo $?
[ a = b -o b = b ]; echo $?
[ a = a -a b = c ]; echo $?
[ \( a = a \) ]; echo $?
[ ! \( a = a \) ]; echo $?
[ \( 1 -lt 2 -o 3 -lt 2 \) -a x ]; echo $?
