f() { return 3; echo no; }
f; echo $?
g() { return; }
false; g; echo $?
h() { false; }
h; echo $?
k() { true; return 7; }
k; echo $?
