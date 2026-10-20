set -- -a -b val -c rest1 rest2
while getopts ":ab:c" o; do
  case $o in a) echo A;; b) echo "B=$OPTARG";; c) echo C;; esac
done
shift $((OPTIND-1)); echo "rest: $* ($OPTIND)"
