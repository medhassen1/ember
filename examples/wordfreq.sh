#!/usr/bin/env ember
# Word frequency with a classic pipeline.
printf 'the cat and the dog and the bird\n' \
  | tr ' ' '\n' \
  | sort \
  | uniq -c \
  | sort -rn \
  | head -3
