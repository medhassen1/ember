#!/usr/bin/env python3
"""Run random shell programs through the real binary and check it never
crashes, hangs or trips a sanitizer.

PATH is empty, so no external program can run; only builtins, functions and
the shell's own machinery are exercised. Programs write only inside a fresh
temporary directory.

usage: tests/fuzz_shell.py [path-to-ember] [runs] [seed]
"""
import os
import random
import subprocess
import sys
import tempfile

EMBER = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "./ember")
RUNS = int(sys.argv[2]) if len(sys.argv) > 2 else 600
SEED = int(sys.argv[3]) if len(sys.argv) > 3 else 20261019

WORDS = [
    "a", "b", "x", "y", "echo", "printf", "true", "false", ":", "test", "[", "]", "set", "shift", "export",
    "unset", "read", "eval", "return", "break", "continue", "local", "type", "alias", "command", "umask",
    "getopts", "wait", "jobs", "cd", "pwd", "f", "g", "h", "-a", "-n", "-z", "-eq", "-e", "=", "!=", "1", "2", "10",
    "x=1", "y=$x", "$x", "$y", "${x}", "${x:-d}", "${y:=e}", "${x#a}", "${#x}", "$#", "$?", "$@", "\"$@\"", "$*",
    "$((1+2))", "$((x*3))", "$(echo hi)", "`echo t`", "'s'", "\"d\"", "\\n", "*", "?", "[a-c]", "{a,b}", "{1..3}",
    "~", "%s\\n", "%d", "|", "&&", "||", ";", "\n", "&", "(", ")", "{", "}", ">out", ">>out", "<out", "2>&1",
    ">&2", "<<EOF\nhere $x\nEOF\n", "<<<word", "!", "if", "then", "elif", "else", "fi", "for", "in", "do", "done",
    "case", "esac", ";;", "while", "until", "f()", "function", "trap", "EXIT", "INT",
]


def program(rng):
    n = rng.randint(1, 30)
    out = []
    for _ in range(n):
        out.append(rng.choice(WORDS))
        out.append(rng.choice([" ", " ", " ", "", "\n", "; "]))
    return "".join(out)


def run(prog, tmp):
    env = {"PATH": "", "HOME": tmp, "ASAN_OPTIONS": "detect_leaks=0:abort_on_error=0", "UBSAN_OPTIONS": "print_stacktrace=1"}
    try:
        p = subprocess.run([EMBER, "-c", prog], cwd=tmp, env=env, input=b"", capture_output=True, timeout=10)
    except subprocess.TimeoutExpired:
        return "hang", b""
    err = p.stderr.decode(errors="replace")
    if p.returncode < 0:
        return f"killed by signal {-p.returncode}", p.stderr
    if "Sanitizer" in err or "runtime error:" in err or "LeakSanitizer" in err:
        return "sanitizer report", p.stderr
    return None, p.stderr


def main():
    rng = random.Random(SEED)
    failures = 0
    with tempfile.TemporaryDirectory() as tmp:
        for i in range(RUNS):
            prog = program(rng)
            problem, err = run(prog, tmp)
            if problem:
                failures += 1
                print(f"FAIL run {i}: {problem}\n--- program\n{prog}\n--- stderr\n{err.decode(errors='replace')[:800]}\n")
                if failures >= 5:
                    break
    print(f"fuzz_shell: {RUNS if not failures else i + 1} programs, {failures} failures (seed {SEED})")
    sys.exit(1 if failures else 0)


main()
