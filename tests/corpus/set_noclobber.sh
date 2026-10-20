set -C
echo one > f
echo two > f 2>/dev/null; echo "rc=$?"
echo three >| f
cat f
echo four >> f
cat f
