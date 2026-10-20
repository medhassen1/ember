set -e; case $- in *e*) echo has-e;; esac
set +e; case $- in *e*) echo bad;; *) echo no-e;; esac
set -f; echo *; set +f
set -a; V=exported; sh -c 'echo child:$V'
