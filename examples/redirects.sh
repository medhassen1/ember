#!/usr/bin/env ember
# Files, append, stderr merging and cleanup.
tmp=${TMPDIR:-/tmp}/ember-example-$$
echo first > $tmp
echo second >> $tmp
cat $tmp
wc -l < $tmp | tr -d ' '
ls /no/such/dir 2>&1 | head -1 | cut -c1-6
rm -f $tmp
read line < /dev/null || echo "eof: $?"
