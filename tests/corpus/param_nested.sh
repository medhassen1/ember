unset U
V=deep
echo ${U:-${V:-x}} ${U:-${U2:-fallback}} "${U:-$V and more}"
echo ${U:-$(echo sub)}
