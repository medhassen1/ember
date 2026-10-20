v='x y'
case $v in "x y") echo quoted-subject;; esac
case $(echo hi) in hi) echo substitution;; esac
case ~ in /*) echo tilde;; esac
