x=$(cat <<EOF
captured $((2*3))
EOF
)
echo "[$x]"
echo $(cat <<'EOF'
literal $x
EOF
)
