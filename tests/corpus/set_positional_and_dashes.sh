set -- a b c
echo $#
set -- -x
echo "$1"
set --
echo "$#"
