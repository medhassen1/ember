# A small command line parser built from getopts, case and functions.
usage() { echo "usage: $0 [-v] [-n count] [-o name] words..." >&2; return 2; }

[ $# -eq 0 ] && set -- -v -n 2 -o file hello world
verbose=0 count=1 out=stdout
while getopts ":vn:o:" opt; do
  case $opt in
    v) verbose=1 ;;
    n) count=$OPTARG ;;
    o) out=$OPTARG ;;
    :) echo "option -$OPTARG needs a value"; exit 2 ;;
    \?) echo "unknown option -$OPTARG"; exit 2 ;;
  esac
done
shift $((OPTIND - 1))

[ $verbose = 1 ] && echo "verbose: count=$count out=$out words=$#"
i=0
while [ $i -lt "$count" ]; do
  i=$((i + 1))
  printf '%d: %s\n' "$i" "$*"
done
