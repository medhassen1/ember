unset U; V=val; E=
echo "${U-a}" "${U:-b}" "${E-c}" "${E:-d}" "${V-e}" "${V:-f}"
echo ${U-a}${E-c}${V-e}
