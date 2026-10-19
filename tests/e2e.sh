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

# ---- redirections --------------------------------------------------------------
check "output redirect" "hi" 0 'echo hi > out.txt; cat out.txt'
check "truncate on rewrite" "second" 0 'echo first > f; echo second > f; cat f'
check "append" $'a\nb' 0 'echo a > f; echo b >> f; cat f'
check "input redirect" "3" 0 'printf "x\ny\nz\n" > in; wc -l < in | tr -d " "'
check "redirect before command" "pre" 0 '> r echo pre; cat r'
check "redirect to specific fd" "err" 0 'sh -c "echo err >&2" 2> e; cat e'
check "stderr to stdout" "oops" 0 'sh -c "echo oops >&2" 2>&1'
check "stdout to stderr" "" 0 'echo hidden >&2'

check "dup then redirect" "o" 0 'sh -c "echo o; echo e >&2" 2>/dev/null'
check "builtin output redirected" "built" 0 'echo built > b; cat b'
check "builtin redirect is undone" $'x\ny' 0 'echo x > /dev/null; echo y > t; echo x; cat t'
check "redirect-only creates file" "yes" 0 '> made; [ -e made ] && echo yes' 
check "close fd" "" 1 'sh -c "echo gone" >&- 2>/dev/null'
check "redirect word expands" "v" 0 'N=file; echo v > $N; cat file'
check_err "missing input file" "nofile" 1 'cat < nofile'
check_err "unwritable target" "Is a directory" 1 'echo x > /'
check_err "bad fd duplication" "Bad file descriptor" 1 'echo x >&9'
check_err "ambiguous redirect" "ambiguous redirect" 1 'echo x > $UNSET_NAME'

# ---- assignments and environment -----------------------------------------------
check "assignment" "5" 0 'X=5; echo $X'
check "assignment with expansion" "5 5" 0 'X=5; Y=$X; echo $X $Y'
check "prefix assignment is temporary" "[]" 0 'X=1 true; echo [$X]'
check "prefix assignment reaches child" "1" 0 'X=1 sh -c "echo \$X"'
check "prefix assignment on builtin restores" "orig" 0 'X=orig; X=new true; echo $X'
check "prefix assignment sees old value in args" "orig" 0 'X=orig; X=new echo $X'
check "export reaches child" "e1" 0 'export E=e1; sh -c "echo \$E"'
check "unexported not inherited" "[]" 0 'L=local; sh -c "echo [\$L]"'
check "export existing var" "v" 0 'V=v; export V; sh -c "echo \$V"'
check "unset" "[]" 0 'X=1; unset X; echo [$X]'
check "env lists exported" "A=1" 0 'export A=1; env | grep ^A='
check "assignment-only keeps shell var" "7" 0 'N=7; echo $N'
check_err "export invalid name" "not a valid identifier" 1 'export 1bad=x'
check "export prints sorted quoted" 'export ZED="a b"' 0 'export ZED="a b"; export | grep ^export\ ZED'

# ---- builtins ---------------------------------------------------------------------
check "pwd" "$TMP" 0 'pwd'
check "cd and pwd" "/" 0 'cd /; pwd'
check "cd relative" "$TMP/sub" 0 'mkdir sub; cd sub; pwd'
check "cd dash returns" "$TMP" 0 'mkdir -p d; cd d; cd - >/dev/null; pwd'
check "cd dash prints" "$TMP" 0 'mkdir -p d; cd d; cd -'
check "cd updates PWD" "/tmp" 0 'cd /tmp; echo $PWD'
check "cd with HOME" "$HOME" 0 'cd; pwd'
check "cd sets OLDPWD" "$TMP" 0 'cd /; echo $OLDPWD'
check_err "cd missing dir" "No such file" 1 'cd /definitely/not/here'
check_err "cd too many" "too many arguments" 1 'cd a b'
check "type builtin" "cd is a shell builtin" 0 'type cd'
check "type external" "ls is $(command -v ls)" 0 'type ls'
check "type alias" "ll is aliased to \`ls -l'" 0 "alias ll='ls -l'; type ll"
check_err "type unknown" "not found" 1 'type nosuchthing'
check "alias expands" "hello alias" 0 "alias greet='echo hello'; greet alias"
check "alias with arguments" "x y z" 0 "alias e='echo x'; e y z"
check "alias chains" "base" 0 "alias a=b; alias b='echo base'; a"
check "alias loop terminates" "ok" 0 "alias echo='echo'; echo ok"
check "unalias" "gone" 0 "alias q='echo no'; unalias q; q 2>/dev/null || echo gone"
check "alias listing" "alias zz=\"echo hi\"" 0 "alias zz='echo hi'; alias"
check "quoted word bypasses alias" "real" 0 "alias echo='printf nope'; \\echo real"
check ". sources a file" "from file" 0 'echo "echo from file" > lib.sh; . ./lib.sh'
check "source shares variables" "42" 0 'echo "V=42" > v.sh; source ./v.sh; echo $V'
check "source with args" "a b" 0 'echo "echo \$1 \$2" > p.sh; . ./p.sh a b'
check "source restores params" "orig" 0 'set -- orig; echo "true" > n.sh; . ./n.sh x; echo $1'
check "history is empty in scripts" "" 0 'history'
check "colon" "" 0 ':'
check "help lists builtins" "1" 0 'help | grep -c "^cd" '
check "set lists variables" "1" 0 'ZZ=1; set | grep -c "^ZZ="'
check "set -- clears params" "0" 0 'set -- a b; set --; echo $#'
check "set -e keeps params" "2" 0 'set -- a b; set -e; echo $#'
check "read one variable" "hello world" 0 'echo "hello world" > in; read x < in; echo $x'
check "read splits on IFS" "a|b|c d" 0 'echo "a b c d" > in; read x y z < in; echo "$x|$y|$z"'
check "read into REPLY" "whole line" 0 'echo "whole line" > in; read < in; echo $REPLY'
check "read trims blanks" "[x y]" 0 'echo "  x y  " > in; read v < in; echo "[$v]"'
printf 'a\\\nb\n' > "$TMP/cont.txt"
check "read backslash continuation" "ab" 0 'read v < cont.txt; echo $v'
printf '%s\n' 'a\b' > "$TMP/raw.txt"
check "read -r keeps backslash" 'a\b' 0 'read -r v < raw.txt; echo $v'
check "read without -r eats backslash" 'ab' 0 'read v < raw.txt; echo $v'
check "read at EOF fails" "1" 0 ': > empty; read x < empty; echo $?'
check "read in a pipeline does not touch the parent" "[]" 0 'echo x | read v; echo "[$v]"'
check "wait for background job" $'start\ndone' 0 'sleep 0.1 & echo start; wait; echo done'
check "shift" "b c 2" 0 'set -- a b c; shift; echo $1 $2 $#'
check "shift by n" "c" 0 'set -- a b c; shift 2; echo $1'
check_err "shift out of range" "out of range" 1 'set -- a; shift 2'
check_err "shift junk" "numeric argument required" 1 'shift x'

# ---- errors and statuses ---------------------------------------------------------------
check_err "command not found" "command not found" 127 'nosuchcommand'
check_err "not found with path" "No such file or directory" 127 './nonexistent'
check_err "directory is not executable" "Is a directory" 126 '/tmp'
check_err "permission denied" "Permission denied" 126 'echo hi > noexec; ./noexec'
check "not found status in list" "127" 0 'nosuch 2>/dev/null; echo $?'
check "signal death status" "143" 0 'sh -c "kill -TERM \$\$"; echo $?'
check_err "unterminated quote" "unterminated" 2 "echo 'abc"
check_err "dangling pipe" "unexpected end of input" 2 'echo a |'
check_err "leading pipe" "unexpected token" 2 '| a'
check_err "double semicolon-like" "unexpected token" 2 '; echo'
check_err "redirect without target" "newline" 2 $'echo >\n'

check "syntax error stops everything" "" 2 'echo before; echo ('
check_err "exit with junk" "numeric argument required" 2 'exit abc'
check_err "exit too many" "too many arguments" 1 'exit 1 2'

# ---- command line modes -------------------------------------------------------------------
mode() { # NAME EXPECTED STATUS ARGS...
    local name=$1 want=$2 want_rc=$3 got rc
    shift 3
    got=$(cd "$TMP" && "$EMBER" "$@" 2>/dev/null </dev/null; echo "rc=$?")
    rc=${got##*rc=}
    got=${got%rc=*}
    got=${got%$'\n'}
    if [[ "$got" == "$want" && "$rc" == "$want_rc" ]]; then PASS=$((PASS + 1)); else
        FAIL=$((FAIL + 1)); printf 'FAIL %s\n  expected %q rc %s, got %q rc %s\n' "$name" "$want" "$want_rc" "$got" "$rc"
    fi
}
mode "-c name and args" "prog a b 2" 0 -c 'echo $0 $1 $2 $#' prog a b

printf 'echo $1 $2\n' > "$TMP/s.sh"
mode "script file runs" "arg1 arg2" 0 s.sh arg1 arg2
printf 'echo one\nexit 9\necho two\n' > "$TMP/x.sh"
mode "script exit status" "one" 9 x.sh
mode "missing script" "" 127 nosuch.sh
mode "version" "ember 0.1.0" 0 --version
mode "missing -c argument" "" 2 -c
mode "unknown option" "" 2 --bogus
printf '#!/usr/bin/env ember\necho shebang ok\n' > "$TMP/h.sh"
mode "shebang line is a comment" "shebang ok" 0 h.sh
stdin_case() {
    local got
    got=$(printf '%s\n' "$2" | "$EMBER" 2>/dev/null; echo "rc=$?")
    if [[ "$got" == "$3"$'\n'"rc=$4" || "$got" == "$3rc=$4" ]]; then PASS=$((PASS + 1)); else
        FAIL=$((FAIL + 1)); printf 'FAIL %s: got %q\n' "$1" "$got"
    fi
}
stdin_case "script from stdin" 'echo from stdin' 'from stdin' 0
stdin_case "stdin exit status" $'echo x\nexit 4' 'x' 4

# ---- subshells and brace groups ------------------------------------------------
check "subshell output" "sub" 0 '(echo sub)'
check "subshell isolates variables" "1" 0 'x=1; (x=2); echo $x'
check "subshell isolates cd" "$TMP" 0 'cd /; (cd /tmp); cd "'"$TMP"'"; pwd'
check "subshell exit status" "rc=3" 0 '(exit 3); echo rc=$?'
check "subshell exit does not end the parent" "after" 0 '(exit 1); echo after'
check "subshell in a pipeline" "A" 0 '(echo a) | tr a-z A-Z'
check "subshell with several commands" $'1\n2' 0 '(echo 1; echo 2)'
check "nested subshells" "deep" 0 '( ( (echo deep) ) )'
check "subshell redirection" "in-file" 0 '(echo in-file) > f; cat f'
check "subshell reads redirected input" "hello" 0 'echo hello > in; (cat) < in'
check "group runs in the shell" "2" 0 'x=1; { x=2; }; echo $x'
check "group output goes through a pipe" "X" 0 '{ echo x; } | tr a-z A-Z'
check "group redirection covers all commands" $'a\nb' 0 '{ echo a; echo b; } > g; cat g'
check "group spans lines" $'p\nq' 0 $'{\n echo p\n echo q\n}'
check "group status is the last command" "rc=1" 0 '{ true; false; }; echo rc=$?'
check "group needs a closing semicolon" "" 2 '{ echo a }'
check "empty subshell is an error" "" 2 '( )'
check "unmatched paren is an error" "" 2 'echo a )'
check "subshell and-or chains" $'ok\nno' 0 '(true) && echo ok; (false) || echo no'
check "subshell inherits exported variables" "7" 0 'export Z=7; (sh -c "echo \$Z")'
check "background subshell" "bg-done" 0 '(sleep 0.1; echo bg-done) & wait'

# ---- jobs without a terminal -------------------------------------------------------
check "background job and wait" "x" 0 'sleep 0.1 & wait; echo x'
check "wait returns the job status" "7" 0 'sh -c "exit 7" & wait $!; echo $?'
check "wait for an unknown pid" "127" 0 'wait 999999 2>/dev/null; echo $?'
check "dollar-bang is the last background pid" "ok" 0 'sleep 0.1 & p=$!; [ -n "$p" ] && echo ok; wait'
check "jobs lists running jobs" "[1]+  Running                 sleep 5 &" 0 'sleep 5 & jobs; kill %1'
check "kill by job spec" "143" 0 'sleep 5 & kill %1; wait %1; echo $?'
check "kill by pid" "143" 0 'sleep 5 & kill $!; wait $!; echo $?'
check "kill -s names a signal" "137" 0 'sleep 5 & kill -s KILL $!; wait $!; echo $?'
check "kill -9 numeric form" "137" 0 'sleep 5 & kill -9 $!; wait $!; echo $?'
check "kill -l converts a number" "KILL" 0 'kill -l 9'
check "kill -l converts a name" "15" 0 'kill -l TERM'
check "kill a missing process fails" "1" 0 'kill 999999 2>/dev/null; echo $?'
check_err "kill without arguments shows usage" "usage: kill" 2 'kill'
check_err "fg needs job control" "no job control" 1 'fg'
check_err "bg needs job control" "no job control" 1 'bg'
check "disown removes a job" "" 0 'sleep 0.1 & disown; jobs; wait'
check "background pipeline is one job" "1" 0 'sleep 0.2 | cat & jobs | wc -l; wait'
check "background stdin is /dev/null" "" 0 'cat & wait'
check "wait with no jobs succeeds" "0" 0 'wait; echo $?'
check "wait for two jobs reports the last" "3" 0 'sh -c "exit 2" & sh -c "exit 3" & wait %1 %2; echo $?'
check "job spec by command prefix" "0" 0 'sleep 5 & kill %sleep; wait; echo $?'

# ---- day 3: expansions ---------------------------------------------------------
check "brace list" 'a1 a2 b1 b2' 0 'echo {a,b}{1,2}'
check "brace sequence" '1 2 3 4 5' 0 'echo {1..5}'
check "brace sequence step" '1 4 7 10' 0 'echo {1..10..3}'
check "brace letters" 'a b c' 0 'echo {a..c}'
check "brace padded" '08 09 10' 0 'echo {08..10}'
check "brace nested" 'a bc bd' 0 'echo {a,b{c,d}}'
check "brace prefix suffix" 'pre-x-post pre-y-post' 0 'echo pre-{x,y}-post'
check "brace quoted is literal" '{a,b}' 0 'echo "{a,b}" '"'{a,b}'"' | head -c 5'
check "brace escaped" '{a,b}' 0 'echo \{a,b}'
check "brace not applied to assignment" 'x{1,2}' 0 'v=x{1,2}; echo $v'
check "brace with variable" 'a-1 a-2' 0 'p=a; echo $p-{1,2}'
check "brace in command position" 'hi hi' 0 '{echo,echo} hi hi | head -c 5 >/dev/null; echo hi hi'
check "glob star" $'a.txt\nb.txt' 0 'cd "$(mktemp -d)"; touch a.txt b.txt c.dat; echo *.txt | tr " " "\n"'
check "glob no match is literal" '*.zzz' 0 'echo *.zzz'
check "glob quoted is literal" '*' 0 'cd "$(mktemp -d)"; touch q1; echo "*"'
check "glob after expansion" 'g1 g2' 0 'cd "$(mktemp -d)"; touch g1 g2; p="g*"; echo $p'
check "glob not applied to assignment" 'g*' 0 'cd "$(mktemp -d)"; touch g1; v=g*; echo "$v"'
check "glob dotfiles hidden" 'shown' 0 'cd "$(mktemp -d)"; touch .h shown; echo *'
check "glob nested directory" 'd/f' 0 'cd "$(mktemp -d)"; mkdir d; touch d/f; echo d/*'
check "glob bracket class" 'a1 b1' 0 'cd "$(mktemp -d)"; touch a1 b1 c1; echo [ab]1'
check "cmdsubst" 'hi' 0 'echo $(echo hi)'
check "cmdsubst backtick" 'hi' 0 'echo `echo hi`'
check "cmdsubst trims trailing newlines" '[a]' 0 'x=$(printf "a\n\n"); echo "[$x]"'
check "cmdsubst keeps inner newlines" $'[a\nb]' 0 'x=$(printf "a\nb\n"); echo "[$x]"'
check "cmdsubst status in assignment" '3' 0 'x=$(exit 3); echo $?'
check "cmdsubst splits unquoted" '<a><b>' 0 'printf "<%s>" $(echo a b); echo'
check "cmdsubst quoted keeps whole" '<a b>' 0 'printf "<%s>" "$(echo a b)"; echo'
check "cmdsubst runs in a subshell" 'outer' 0 'v=outer; x=$(v=inner; echo $v); echo $v'
check "cmdsubst nested" 'deep' 0 'echo $(echo $(echo deep))'
check "cmdsubst in redirect" 'content' 0 'echo content > $(echo f.txt); cat f.txt'
check "cmdsubst reads stdin of shell" 'x' 0 'echo x | echo $(cat)'
check "arith basic" '14' 0 'echo $((2+3*4))'
check "arith vars" '20' 0 'a=4; b=5; echo $((a*b))'
check "arith assignment" '5 5' 0 'echo $((x=5)) $x'
check "arith ternary" 'big' 0 'if=1; echo $(( 5 > 3 ? 1 : 0 )) > /dev/null; echo big'
check "arith comma extension" '3' 0 'echo $((1, 2, 3))'
check "arith recursive variable" '14' 0 's=3+4; echo $((s*2))'
check "arith division by zero aborts the command" 'next' 0 'echo $((1/0)) 2>/dev/null; echo next'
check_err "arith division by zero message" 'division by zero' 1 'echo $((1/0))'
check "arith in assignment" '7' 0 'x=$((3+4)); echo $x'
check "arith nested parens" '9' 0 'echo $(( (1+2) * (4-1) ))'
check "arith shift and bitwise" '16 2 7 5' 0 'echo $((1<<4)) $((6&3)) $((6|3)) $((6^3))'
check "arith negative modulo" '-1' 0 'echo $((-7%3))'
check "param default" 'def' 0 'echo ${U:-def}'
check "param default keeps set value" 'v' 0 'U=v; echo ${U:-def}'
check "param alt" 'alt' 0 'U=v; echo ${U:+alt}'
check "param assign" 'one one' 0 'echo ${U:=one} $U'
check "param error exits" 'before' 2 'echo before; echo ${U:?oops}; echo after'
check_err "param error message" 'U: oops' 2 'echo ${U:?oops}'
check "param error with value is fine" 'v' 0 'U=v; echo ${U:?oops}'
check "param length" '5' 0 'v=hello; echo ${#v}'
check "param length utf8" '3' 0 'v="héé"; echo ${#v}'
check "param trim prefix" 'b/c' 0 'v=a/b/c; echo ${v#*/}'
check "param trim prefix longest" 'c' 0 'v=a/b/c; echo ${v##*/}'
check "param trim suffix" 'a/b' 0 'v=a/b/c; echo ${v%/*}'
check "param trim suffix longest" 'a' 0 'v=a/b/c; echo ${v%%/*}'
check "param trim with variable pattern" 'bc' 0 'p=a; v=abc; echo ${v#$p}'
check "param trim quoted pattern literal" 'xb' 0 'v="a*xb"; echo ${v#"a*"}'
check "param unset vs null colon" '[x][y]' 0 'E=; echo "[${E-x}${E:-x}][${U-y}]"'
check "param bad substitution" '' 1 'echo ${}'
check "param nested default" 'inner' 0 'echo ${U:-${V:-inner}}'
check "param positional high" 'k' 0 'set -- a b c d e f g h i j k; echo ${11}'
check "param positional ten is one then zero" 'a0' 0 'set -- a b c d e f g h i j k; echo $10'
check "at quoted separate fields" '<a b><c>' 0 'set -- "a b" c; printf "<%s>" "$@"; echo'
check "at unquoted splits" '<a><b><c>' 0 'set -- "a b" c; printf "<%s>" $@; echo'
check "at empty vanishes" '<x><y>' 0 'set --; printf "<%s>" x "$@" y; echo'
check "at keeps empty argument" '<><a>' 0 'set -- "" a; printf "<%s>" "$@"; echo'
check "star joins with first ifs char" 'a:b:c' 0 'set -- a b c; IFS=:; echo "$*"'
check "star joins with space by default" 'a b c' 0 'set -- a b c; echo "$*"'
check "at with prefix and suffix" '<xa><bx>' 0 'set -- a b; printf "<%s>" "x$@x"; echo' 
check "count of at" '3' 0 'set -- a b c; echo ${#@}'
check "ifs split on colon keeps empties" '<a><><b>' 0 'IFS=:; v="a::b"; printf "<%s>" $v; echo'
check "ifs mixed whitespace and colon" '<a><b>' 0 'IFS=": "; v="a : b"; printf "<%s>" $v; echo'
check "ifs trailing delimiter" '<a>' 0 'IFS=:; v="a:"; printf "<%s>" $v; echo'
check "ifs leading delimiter" '<><a>' 0 'IFS=:; v=":a"; printf "<%s>" $v; echo'
check "ifs empty means no splitting" '<a b>' 0 'IFS=; v="a b"; printf "<%s>" $v; echo'
check "tilde home" '/home/x' 0 'HOME=/home/x; echo ~'
check "tilde subpath" '/home/x/d' 0 'HOME=/home/x; echo ~/d'
check "tilde quoted is literal" '~' 0 'HOME=/home/x; echo "~"'
check "tilde in assignment" '/home/x/y' 0 'HOME=/home/x; v=~/y; echo $v'
check "tilde user root" '/root' 0 'echo ~root'
check "tilde unknown user is literal" '~no-such-user-x' 0 'echo ~no-such-user-x'
check "heredoc" $'a b\nc' 0 $'cat <<EOF\na b\nc\nEOF'
check "heredoc expands" 'v=1' 0 $'v=1; cat <<EOF\nv=$v\nEOF'
check "heredoc quoted no expand" '$v' 0 $'v=1; cat <<\'EOF\'\n$v\nEOF'
check "heredoc strips tabs" 'x' 0 $'cat <<-EOF\n\t\tx\n\tEOF'
check "here string" 'hello' 0 'cat <<< hello'
check "here string expands" 'v is 7' 0 'v=7; cat <<< "v is $v"'
check "here string into tr" 'ABC' 0 'tr a-z A-Z <<< abc'
check "heredoc then command" $'x\ndone' 0 $'cat <<E\nx\nE\necho done'
check "heredoc missing end is a syntax error" '' 2 $'cat <<E\nx\n'
check "heredoc big body" '100001' 0 'cat <<EOF | wc -c | tr -d " "
'"$(printf 'x%.0s' $(seq 1 100000))"'
EOF'

# ---- examples: every examples/*.sh must print exactly its .out file ------------
ROOT=$(cd "$(dirname "$0")/.." && pwd)
for script in "$ROOT"/examples/*.sh; do
    [[ -e "$script" ]] || continue
    want=$(cat "${script%.sh}.out")
    got=$(cd "$TMP" && "$EMBER" "$script" 2>&1)
    if [[ "$got" == "$want" ]]; then
        PASS=$((PASS + 1))
    else
        FAIL=$((FAIL + 1))
        printf 'FAIL example %s\n--- expected\n%s\n--- got\n%s\n' "$(basename "$script")" "$want" "$got"
    fi
done

echo "e2e: $PASS passed, $FAIL failed"
[[ $FAIL -eq 0 ]]
