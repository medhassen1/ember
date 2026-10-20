sleep 0.05 &
wait $!
echo "rc=$?"
(exit 4) & wait $!; echo "rc=$?"
