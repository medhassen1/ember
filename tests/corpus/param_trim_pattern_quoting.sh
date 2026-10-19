V='a*b*c'
echo ${V#a*} ${V#"a*"} ${V%'*c'} ${V%%\**}
