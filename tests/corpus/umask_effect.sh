umask 077; touch priv; umask 022; touch pub
ls -l priv pub | cut -c1-10
