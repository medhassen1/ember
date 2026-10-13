#!/usr/bin/env ember
# Aliases expand the command word only.
alias say='echo ember says:'
say hello
echo say
alias
type say
unalias say
type say 2>&1 | head -1
