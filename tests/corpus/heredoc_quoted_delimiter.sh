V=world
cat <<'EOF'
hello $V $(echo no) `echo no` \n \$
EOF
cat <<"EOF"
$V again
EOF
cat <<\EOF
$V backslash form
EOF
