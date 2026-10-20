ls() { echo shadowed; }
ls
command ls /nonexistent_dir_xyz 2>/dev/null; echo "rc=$?"
unset -f ls
