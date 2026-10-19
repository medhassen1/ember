IFS=:
V="a::b:c:"
printf '<%s>' $V; echo
IFS=": "
V="a : b"
printf '<%s>' $V; echo
