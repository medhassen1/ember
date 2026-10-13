#!/usr/bin/env python3
"""Drive the interactive shell through a pseudo-terminal.

usage: tests/pty_e2e.py [path-to-ember]
"""
import os
import pty
import re
import select
import sys
import tempfile
import time

EMBER = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "./ember")
ANSI = re.compile(r"\x1b\[[0-9;]*[A-Za-z]")

UP, DOWN, RIGHT, LEFT = "\x1b[A", "\x1b[B", "\x1b[C", "\x1b[D"
HOME, END, DELETE = "\x1b[H", "\x1b[F", "\x1b[3~"
CTRL_A, CTRL_C, CTRL_D, CTRL_E, CTRL_K, CTRL_U, CTRL_W = "\x01", "\x03", "\x04", "\x05", "\x0b", "\x15", "\x17"


class Session:
    def __init__(self):
        self.home = tempfile.mkdtemp()
        pid, fd = pty.fork()
        if pid == 0:
            os.chdir(self.home)
            os.environ.update(HOME=self.home, TERM="dumb", PATH="/usr/bin:/bin")
            os.execv(EMBER, [EMBER])
        self.pid, self.fd = pid, fd
        self.buf = ""
        self.expect_prompt()

    def read_until(self, pattern, timeout=5.0):
        end = time.time() + timeout
        while time.time() < end:
            if re.search(pattern, ANSI.sub("", self.buf)):
                return
            r, _, _ = select.select([self.fd], [], [], 0.1)
            if r:
                try:
                    data = os.read(self.fd, 4096)
                except OSError:
                    break
                if not data:
                    break
                self.buf += data.decode(errors="replace")
        raise AssertionError(f"timed out waiting for {pattern!r}; saw {self.buf!r}")

    def expect_prompt(self, after_command=False):
        # A redraw after Ctrl-U or Ctrl-W can look exactly like a fresh prompt, so
        # after sending a command insist on the newline produced by Enter first.
        pattern = r"(?s)\n.*\$ \r*$" if after_command else r"\$ \r*$"
        self.read_until(pattern)

    def send(self, text):
        os.write(self.fd, text.encode())

    def run(self, keys):
        """Send keys (Enter appended), return the cleaned output up to the next prompt."""
        self.buf = ""
        self.send(keys + "\r")
        self.expect_prompt(after_command=True)
        text = ANSI.sub("", self.buf).replace("\r\n", "\n").replace("\r", "\n")
        return text

    def close(self):
        try:
            self.send(CTRL_D)
            _, status = os.waitpid(self.pid, 0)
            return os.waitstatus_to_exitcode(status)
        except (OSError, ChildProcessError):
            return None


PASS = FAIL = 0


def check(name, condition, detail=""):
    global PASS, FAIL
    if condition:
        PASS += 1
    else:
        FAIL += 1
        print(f"FAIL {name}: {detail}")


def lines_with(text, needle):
    return [l for l in text.split("\n") if l.strip() == needle]


s = Session()

out = s.run("echo hello")
check("runs a command", "hello" in lines_with(out, "hello"), out)

out = s.run("echo abd" + LEFT + "c")
check("insert in the middle", "abcd" in out.split("\n"), out)

out = s.run("cho x" + CTRL_A + "e")
check("ctrl-a goes home", "x" in lines_with(out, "x"), out)

out = s.run("echo wrong" + CTRL_U + "echo right")
check("ctrl-u kills the line", "right" in lines_with(out, "right") and "wrong" not in out.replace("echo wrong", ""), out)

out = s.run("echo one two" + CTRL_W + "three")
check("ctrl-w kills a word", "one three" in lines_with(out, "one three"), out)

out = s.run("echo keep drop" + LEFT * 4 + CTRL_K)
check("ctrl-k kills to the end", "keep" in lines_with(out, "keep"), out)

out = s.run("echo xyz" + LEFT + LEFT + DELETE)
check("delete key", "xz" in lines_with(out, "xz"), out)

out = s.run("echo end" + HOME + END + "!")
check("home and end", "end!" in lines_with(out, "end!"), out)

s.run("echo first-history")
s.run("echo second-history")
out = s.run(UP)
check("up recalls the last command", "second-history" in lines_with(out, "second-history"), out)
out = s.run(UP + UP)
check("up twice goes further back", "first-history" in lines_with(out, "first-history"), out)
# The previous command re-ran "first-history", so it is now the newest entry:
# up, up, down lands back on the newest entry.
out = s.run(UP + UP + DOWN)
check("down moves forward again", "first-history" in lines_with(out, "first-history"), out)

s.send("echo abandoned" + CTRL_C)
s.buf = ""
s.read_until(r"\^C")
s.expect_prompt()
out = s.run("echo after-interrupt")
check("ctrl-c cancels the line", "after-interrupt" in lines_with(out, "after-interrupt") and "abandoned" not in out.replace("echo abandoned", ""), out)

s.buf = ""
s.send('echo "multi\r')
s.read_until(r"> \r*$")
s.send('line"\r')
s.expect_prompt()
text = ANSI.sub("", s.buf).replace("\r\n", "\n")
check("open quote continues on the next line", "multi\nline" in text, text)

out = s.run("false")
check("prompt shows failing status", "ember[1]" in s.buf, s.buf)
out = s.run("true")
check("prompt status resets", "ember[1]" not in s.buf.split("true")[-1], s.buf)

out = s.run("cd /; pwd")
check("prompt reflects cwd", "ember:/$" in s.buf.replace(" ", "") or "ember:/" in s.buf, s.buf)
out = s.run("cd ~")
check("prompt abbreviates home", "ember:~" in s.buf, s.buf)

out = s.run("history")
check("history builtin lists entries", "echo first-history" in out, out)

s.send("exit 3\r")
_, status = os.waitpid(s.pid, 0)
check("exit status from interactive session", os.waitstatus_to_exitcode(status) == 3, status)

s2 = Session()
check("ctrl-d on an empty line exits", s2.close() == 0)

print(f"pty e2e: {PASS} passed, {FAIL} failed")
sys.exit(1 if FAIL else 0)
