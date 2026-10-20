export A=1 B
sh -c 'echo ${A-no} ${B-no}'
B=2
sh -c 'echo ${B-no}'
