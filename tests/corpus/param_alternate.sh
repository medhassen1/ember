unset U; V=val; E=
echo "[${U+x}][${U:+x}][${E+x}][${E:+x}][${V+x}][${V:+x}]"
echo "${V:+yes $V}" "${U:+no}"
