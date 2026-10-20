if false; then :; fi; echo $?
if true; then false; fi; echo $?
if false; then :; else true; fi; echo $?
if ! false; then echo negated; fi
if true && false; then echo no; else echo and-or; fi
if { true; false; }; then echo no; else echo group; fi
