readonly R=1
echo "R=$R"
R=2 2>/dev/null
echo "after assignment: $R"
unset R 2>/dev/null
echo "after unset: $R"
readonly U
echo "U is ${U-unset}"
export R
sh -c 'echo child:$R'
readonly A=1 B=2
readonly | grep -c '^readonly [AB]='
