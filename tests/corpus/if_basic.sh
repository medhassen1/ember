if true; then echo yes; fi
if false; then echo yes; fi
if false; then echo a; else echo b; fi
if false; then echo a; elif true; then echo b; else echo c; fi
if false; then echo a; elif false; then echo b; else echo c; fi
echo "rc=$?"
