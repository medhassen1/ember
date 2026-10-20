f() { echo func; }
echo() { printf "wrapped:%s\n" "$*"; }
echo hi
command echo hi
command -v f
command -v true
alias q=ls
command -v q
command -V true | sed 's/.*builtin.*/builtin/'
