V=outer
echo $(V=inner; echo $V) $V
echo $(cd /; pwd) $(pwd | wc -c | tr -d ' ' | sed 's/.*/x/')
