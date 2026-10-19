P=/usr/local/bin/tool.tar.gz
echo ${P#/} ${P#*/} ${P##*/} ${P#nomatch}
