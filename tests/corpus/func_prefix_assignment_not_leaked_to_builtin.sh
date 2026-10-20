f() { :; }
V=1 f
echo "${V-unset}"
V=2 echo hi
echo "${V-unset}"
