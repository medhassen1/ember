unset A B
: ${A:=one}
echo $A
: ${A:=two}
echo $A
echo ${B=x}$B
echo "${C:=a b}" "$C"
