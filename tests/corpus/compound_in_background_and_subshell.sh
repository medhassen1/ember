(for i in 1 2; do echo sub $i; done)
{ for i in 1 2; do echo bg $i; done; } &
wait
