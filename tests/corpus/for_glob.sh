touch a.c b.c c.h
for f in *.c; do echo $f; done
for f in *.nomatch; do echo $f; done
