set -o noglob; touch x1; echo *; set +o noglob
set -o errexit; false || echo guarded; set +o errexit
set -o nounset; echo ${U-fine}
