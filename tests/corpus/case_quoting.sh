case 'a*' in "a*") echo literal-match;; esac
case abc in "a*") echo no;; *) echo quoted-star-is-literal;; esac
p='a*'
case abcd in $p) echo var-is-pattern;; esac
case abcd in "$p") echo no;; *) echo quoted-var-literal;; esac
