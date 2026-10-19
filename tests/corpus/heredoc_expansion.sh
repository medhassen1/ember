V=world
cat <<EOF
hello $V ${V}s ${U:-default}
sum $((1+2)) cmd $(echo sub) tick `echo tock`
\$escaped \\back \`literal\` "quotes" 'single'
EOF
