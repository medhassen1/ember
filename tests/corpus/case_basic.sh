for w in apple banana cherry; do
  case $w in
    apple) echo A;;
    ban*) echo B;;
    *) echo other;;
  esac
done
