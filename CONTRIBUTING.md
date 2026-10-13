# Contributing

- Build must be warning-free under `-Wall -Wextra -Wpedantic -Wshadow`.
- Run `make test` and `make debug && make test CFLAGS="-O0 -g -fsanitize=address,undefined"` before pushing.
- Every behaviour change needs an end-to-end case in `tests/e2e.sh` or a unit test.
- Keep commits small, one change each, imperative subject lines.
- Memory: allocate through `xmalloc`/`xrealloc`/`xstrdup` (they abort on failure). Free what you allocate; the sanitizer build runs in CI.
