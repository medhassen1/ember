set -- a b c d
shift; echo $1 $#
shift 2; echo $1 $#
shift 5 2>/dev/null; echo "rc=$?"
