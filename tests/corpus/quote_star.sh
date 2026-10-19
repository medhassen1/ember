set -- a b c
echo "$*"
IFS=:
echo "$*"
echo $*
IFS=
echo "$*"
