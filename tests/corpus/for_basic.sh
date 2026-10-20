for i in 1 2 3; do echo $i; done
for w in a "b c" d; do echo "<$w>"; done
for x in; do echo never; done; echo "rc=$?"
for x in $(echo p q r); do echo $x; done
