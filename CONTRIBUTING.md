# Contributing

- Build must be warning-free under `-Wall -Wextra -Wpedantic -Wshadow` with gcc and clang (CI also builds with `-Werror`).
- Before pushing run `make test` and the instrumented build:
  `make test CFLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer"`, then `make fuzz`.
- Every behaviour change needs a test: a unit test, an end-to-end case in `tests/e2e.sh`, or a conformance
  script in `tests/corpus/` (preferred for anything POSIX defines: it is checked against dash).
- If Ember intentionally differs from dash, add `NAME.why` and `NAME.ember` next to the script and regenerate
  `docs/CONFORMANCE.md` (see its last section).
- Memory: allocate through `xmalloc`/`xrealloc`/`xstrdup` (they abort on failure and count live allocations).
  Unit tests assert the counter returns to its starting value.
- Keep commits small, one change each, imperative subject lines.
- Interactive features get a pseudo-terminal test in `tests/pty_*.py`; settle explicitly before asserting, because
  a redraw can satisfy a prompt pattern early.
