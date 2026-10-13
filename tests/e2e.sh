#!/usr/bin/env bash
# End-to-end tests: run ember on small scripts and compare stdout / status.
# usage: tests/e2e.sh [path-to-ember]
EMBER=${1:-./ember}
PASS=0
FAIL=0
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

# check NAME EXPECTED_STDOUT EXPECTED_STATUS SCRIPT
check() {
    local name=$1 want=$2 want_rc=$3 script=$4 got rc
    got=$(cd "$TMP" && "$EMBER" -c "$script" 2>/dev/null; echo "rc=$?")
    rc=${got##*rc=}
    got=${got%rc=*}
    got=${got%$'\n'}
    if [[ "$got" == "$want" && "$rc" == "$want_rc" ]]; then
        PASS=$((PASS + 1))
    else
        FAIL=$((FAIL + 1))
        printf 'FAIL %s\n  script:   %s\n  expected: %q (rc %s)\n  got:      %q (rc %s)\n' \
            "$name" "$script" "$want" "$want_rc" "$got" "$rc"
    fi
}

# check_err NAME SUBSTRING EXPECTED_STATUS SCRIPT -- stderr must contain SUBSTRING
check_err() {
    local name=$1 want=$2 want_rc=$3 script=$4 err rc
    err=$(cd "$TMP" && "$EMBER" -c "$script" 2>&1 >/dev/null; echo "rc=$?")
    rc=${err##*rc=}
    if [[ "$err" == *"$want"* && "$rc" == "$want_rc" ]]; then
        PASS=$((PASS + 1))
    else
        FAIL=$((FAIL + 1))
        printf 'FAIL %s\n  script: %s\n  wanted stderr containing %q (rc %s)\n  got: %q\n' \
            "$name" "$script" "$want" "$want_rc" "$err"
    fi
}
