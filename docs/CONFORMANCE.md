# Conformance

`tests/conformance.sh` runs every script in `tests/corpus/` under the reference
shell (`sh`, dash on Debian and Ubuntu) and under Ember, in a fresh empty
directory with `HOME=/home/test` and a minimal `PATH`, and requires identical
standard output and exit status. There are **179 scripts** covering
expansions, quoting, redirection, here-documents, control flow, functions,
options, traps, `getopts`, `printf`, `test` and the other builtins.

Standard error is not compared, because diagnostic wording is shell-specific.

## Deliberate differences

Where Ember intentionally follows bash instead of dash, the script has a
sibling `NAME.why` explaining the choice and a `NAME.ember` holding Ember's
expected output, which the runner uses instead of the reference output.

| Script | Difference |
| --- | --- |
| `arith_assignment` | ember supports the comma operator in $(( )) (as bash does); dash rejects it with a syntax error |
| `arith_variables` | ember evaluates a variable's value as an expression (s=3+4 gives 7), like bash; dash requires a plain number |
| `echo_escapes` | echo never interprets backslash escapes unless -e is given (bash behaviour); dash's echo always does |
| `func_return_outside_is_an_error` | return outside a function or sourced file is an error (status 2) and the script continues, as in bash; dash ends the script silently |
| `getopts_explicit_args` | OPTARG is unset (not empty) after an option that takes no argument, as in bash and POSIX; dash leaves it empty |
| `glob_bracket_ranges` | [^...] negates a bracket expression through libc fnmatch (as in bash); dash treats ^ as a literal member |
| `param_length` | ${#@} and ${#*} give the number of positional parameters (as bash does); dash gives the length of the joined string |
| `readonly_variables` | assigning to or unsetting a read-only variable fails that command and the script continues (as in bash); dash exits the script |
| `set_noclobber` | a failed redirection returns status 1 (as in bash); dash returns 2 |
| `shift_builtin` | shift with too large a count fails with status 1 and the script continues (as in bash); dash treats it as a fatal special-builtin error |

## Adding a script

1. Write `tests/corpus/NAME.sh`. Keep it deterministic and self-contained; it
   runs in an empty temporary directory.
2. Run `tests/conformance.sh ./ember`. If Ember differs from dash and the
   difference is intentional, add `NAME.why` (the reason) and `NAME.ember`
   (the expected output followed by `rc=N`).
