touch f; mkdir d; ln -s f l
[ -e f ]; echo $?
[ -f f ]; echo $?
[ -d d ]; echo $?
[ -d f ]; echo $?
[ -L l ]; echo $?
[ -h l ]; echo $?
[ -L f ]; echo $?
[ -s f ]; echo $?
echo data > f
[ -s f ]; echo $?
[ -r f ]; echo $?
[ -w f ]; echo $?
[ -x f ]; echo $?
chmod +x f
[ -x f ]; echo $?
[ -e nope ]; echo $?
[ f -nt nope ]; echo $?
[ f -ef f ]; echo $?
