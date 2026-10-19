unset U; E=
printf '<%s>' $U $E; echo
printf '<%s>' "$U" "$E"; echo
printf '<%s>' a"$U"b "${E}"x; echo
