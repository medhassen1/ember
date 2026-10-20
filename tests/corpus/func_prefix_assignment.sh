f() { echo "V=$V"; }
V=temp f
echo "after: ${V-unset}"
