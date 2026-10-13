#!/usr/bin/env ember
# Positional parameters, shift, and conditional chains.
set -- alpha beta gamma
echo "count: $#"
echo "first: $1"
shift
echo "after shift: $1 $2 ($#)"
set -- one two
echo "$@" | tr ' ' ','
false || echo "fallback ran"
true && echo "chain ran"
