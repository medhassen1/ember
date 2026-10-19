P=/usr/local/bin/tool.tar.gz
echo ${P%.gz} ${P%.*} ${P%%.*} ${P%/*} ${P%%/*} ${P%nomatch}
