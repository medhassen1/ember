V=hello; X=
echo ${#V} ${#X}
set -- a b c
echo ${#} ${#@} ${#*} ${#1}
