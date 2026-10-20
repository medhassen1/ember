nosuchcommand_xyz 2>/dev/null; echo $?
./nosuchfile 2>/dev/null; echo $?
touch plain; ./plain 2>/dev/null; echo $?
