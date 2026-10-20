while getopts "xy:" o "$@"; do echo "$o:${OPTARG-none}"; done
set -- ignored
while getopts "xy:" o -x -y 5; do echo "$o:${OPTARG-none}"; done
