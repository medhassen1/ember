parse() {
  OPTIND=1
  while getopts ":ab:" o; do
    case $o in a) echo A;; b) echo "B=$OPTARG";; \?) echo "unknown $OPTARG";; :) echo "missing $OPTARG";; esac
  done
  echo "OPTIND=$OPTIND"
}
parse -abval
parse -ab val x
parse -z
parse -b
parse -- -a
parse plain -a
