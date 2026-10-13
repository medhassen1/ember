#!/usr/bin/env bash
# End-to-end tests: run ember on small scripts and compare stdout / status.
# usage: tests/e2e.sh [path-to-ember]
EMBER=$(realpath "${1:-./ember}")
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

# ---- basics ---------------------------------------------------------------
check "echo" "hello world" 0 'echo hello world'
check "echo -n" "ab" 0 'echo -n a; echo b'
check "echo -e" $'a\tb' 0 'echo -e "a\tb"'
check "empty command" "" 0 ''
check "comment only" "" 0 '# nothing'
check "trailing comment" "x" 0 'echo x # ignored'
check "semicolons" $'1\n2\n3' 0 'echo 1; echo 2; echo 3'
check "newlines" $'a\nb' 0 $'echo a\necho b'
check "true/false status" "1" 0 'false; echo $?'
check "exit status passthrough" "" 5 'exit 5'
check "exit uses last status" "" 3 'sh -c "exit 3"; exit'
check "exit stops the script" "a" 0 'echo a; exit 0; echo b'
check "exit masks to 8 bits" "" 4 'exit 260'

# ---- quoting and expansion --------------------------------------------------
check "single quotes" 'a   b $HOME' 0 "echo 'a   b \$HOME'"
check "double quotes keep spaces" 'a   b' 0 'echo "a   b"'
check "backslash space" 'a b' 0 'echo a\ b'
check "quote concatenation" 'abcd' 0 "echo a'b'\"c\"d"
check "unquoted splitting" 'a b c' 0 'V="a   b   c"; echo $V'
check "quoted no splitting" 'a   b   c' 0 'V="a   b   c"; echo "$V"'
check "braces" 'valuex' 0 'V=value; echo ${V}x'
check "unset is empty" '[]' 0 'echo [$NOPE]'
check "positional params" 'b a 2' 0 'set -- a b; echo $2 $1 $#'
check "dollar-dollar is numeric" 'yes' 0 'echo $$ | grep -qE "^[0-9]+$" && echo yes'
check "tilde" "$HOME/x" 0 'echo ~/x'
check "quoted tilde" '~' 0 "echo '~'"
check "lone dollar" '$' 0 'echo $'
check "status variable" '0 1' 0 'true; echo -n "$? "; false; echo $?'

# ---- lists and pipelines -------------------------------------------------------
check "and short-circuit" "yes" 0 'true && echo yes'
check "and skipped" "" 1 'false && echo no'
check "or fallback" "fb" 0 'false || echo fb'
check "or skipped" "ok" 0 'echo ok || echo no'
check "mixed and-or" $'b\nc' 0 'false && echo a || echo b; true && echo c'
check "skip then seq" "after" 0 'false && echo skipped; echo after'
check "pipe" "HELLO" 0 'echo hello | tr a-z A-Z'
check "three stage pipe" $'a\nb' 0 'printf "b\na\nc\n" | sort | head -2'
check "pipe status is last stage" "1" 0 'true | false; echo $?'
check "pipe first stage failure ignored" "0" 0 'false | true; echo $?'
check "negation" $'0\n1' 0 '! false; echo $?; ! true; echo $?'
check "builtin feeds pipeline" "4" 0 'echo abc | wc -c | tr -d " "'
check "long pipeline" "5" 0 'seq 1 5 | cat | cat | cat | tail -1'
check "pipe into builtin-free consumer" "2" 0 'printf "a\nb\n" | wc -l | tr -d " "'
check "line continuation" "ab" 0 $'echo a\\\nb'
check "pipe continues on next line" "X" 0 $'echo x |\ntr a-z A-Z'
check "and continues on next line" "ok" 0 $'true &&\necho ok'
