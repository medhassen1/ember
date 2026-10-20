exec 3>fd3.txt
echo hello >&3
echo world >&3
exec 3>&-
cat fd3.txt
exec 4<fd3.txt
read first <&4
echo "first=$first"
exec 4<&-
