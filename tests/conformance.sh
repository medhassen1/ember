#!/usr/bin/env bash
# Conformance corpus: run every tests/corpus/*.sh under the reference shell
# (`sh`, normally dash) and under ember, then compare stdout and exit status.
#
# A script may have a sibling NAME.why file: it documents an intentional
# difference, and NAME.ember then holds ember's expected stdout + "rc=N" line
# instead of the reference output.
#
# usage: tests/conformance.sh [path-to-ember] [reference-shell]
EMBER=$(realpath "${1:-./ember}")
REF=${2:-sh}
ROOT=$(cd "$(dirname "$0")" && pwd)
PASS=0
FAIL=0
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

run_in_fresh_dir() { # shell script -> prints stdout then "rc=N"
    local dir
    dir=$(mktemp -d "$TMP/run.XXXXXX")
    (cd "$dir" && HOME=/home/test PATH=/usr/bin:/bin "$1" "$2" 2>/dev/null </dev/null; echo "rc=$?")
}

for script in "$ROOT"/corpus/*.sh; do
    name=$(basename "$script" .sh)
    want=$(run_in_fresh_dir "$REF" "$script")
    if [[ -e "${script%.sh}.ember" ]]; then
        want=$(cat "${script%.sh}.ember")
    fi
    got=$(run_in_fresh_dir "$EMBER" "$script")
    if [[ "$got" == "$want" ]]; then
        PASS=$((PASS + 1))
    else
        FAIL=$((FAIL + 1))
        printf 'FAIL %s\n--- expected\n%s\n--- got\n%s\n' "$name" "$want" "$got"
    fi
done

echo "conformance: $PASS passed, $FAIL failed"
[[ $FAIL -eq 0 ]]
