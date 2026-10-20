export E=orig
f() { local E=inner; sh -c 'echo child sees $E'; }
f
sh -c 'echo after: $E'
f2() { local U=1; }
f2; echo "U=${U-unset}"
