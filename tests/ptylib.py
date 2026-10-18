"""Tiny pseudo-terminal driver shared by the interactive tests."""

import os
import pty
import re
import select
import sys
import tempfile
import time

EMBER = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "./ember")
ANSI = re.compile(r"\x1b\[[0-9;]*[A-Za-z]")
PROMPT = r"\$ \r*$"
CTRL_C, CTRL_D, CTRL_Z = "\x03", "\x04", "\x1a"


def clean(text):
    return ANSI.sub("", text).replace("\r\n", "\n").replace("\r", "\n")


class Session:
    def __init__(self, rows=24, cols=80):
        self.home = tempfile.mkdtemp()
        pid, fd = pty.fork()
        if pid == 0:
            os.chdir(self.home)
            os.environ.update(HOME=self.home, TERM="dumb", PATH="/usr/bin:/bin")
            os.execv(EMBER, [EMBER])
        self.pid, self.fd = pid, fd
        self.buf = ""
        self.resize(rows, cols)
        self.expect_prompt()

    def resize(self, rows, cols):
        import fcntl
        import struct
        import termios

        fcntl.ioctl(self.fd, termios.TIOCSWINSZ, struct.pack("HHHH", rows, cols, 0, 0))

    def pump(self, seconds=0.1):
        r, _, _ = select.select([self.fd], [], [], seconds)
        if r:
            try:
                data = os.read(self.fd, 4096)
            except OSError:
                return False
            if not data:
                return False
            self.buf += data.decode(errors="replace")
        return True

    def read_until(self, pattern, timeout=5.0):
        end = time.time() + timeout
        while time.time() < end:
            if re.search(pattern, ANSI.sub("", self.buf)):
                return
            if not self.pump():
                break
        raise AssertionError(f"timed out waiting for {pattern!r}; saw {self.buf!r}")

    def expect_prompt(self):
        self.read_until(PROMPT)

    def send(self, text):
        os.write(self.fd, text.encode())

    def command(self, line, wait=True):
        """Type a line and, by default, return its cleaned output up to the next prompt."""
        self.buf = ""
        self.send(line + "\r")
        if not wait:
            return ""
        self.read_until(r"(?s)\n.*" + PROMPT)
        return clean(self.buf)

    def key(self, text, expect=None):
        """Send raw keys and optionally wait for a pattern, then the prompt."""
        self.buf = ""
        self.send(text)
        if expect:
            self.read_until(expect)
        self.expect_prompt()
        return clean(self.buf)

    def settle(self, seconds=0.3):
        end = time.time() + seconds
        while time.time() < end:
            self.pump(0.05)

    def close(self):
        try:
            self.send(CTRL_D)
            _, status = os.waitpid(self.pid, 0)
            return os.waitstatus_to_exitcode(status)
        except (OSError, ChildProcessError):
            return None


class Results:
    def __init__(self, title):
        self.title, self.passed, self.failed = title, 0, 0

    def check(self, name, condition, detail=""):
        if condition:
            self.passed += 1
        else:
            self.failed += 1
            print(f"FAIL {name}: {detail}")

    def finish(self):
        print(f"{self.title}: {self.passed} passed, {self.failed} failed")
        sys.exit(1 if self.failed else 0)
