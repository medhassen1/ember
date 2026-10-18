#!/usr/bin/env python3
"""Interactive job-control tests: stop, resume, background and signals."""

import re

from ptylib import CTRL_C, CTRL_D, CTRL_Z, Results, Session, clean

R = Results("pty jobs")
s = Session()

# --- Ctrl-Z stops a foreground command and returns to the prompt ---------------
s.command("sleep 30", wait=False)
s.settle(0.3)
out = s.key(CTRL_Z, r"Stopped")
R.check("ctrl-z reports the stopped job", re.search(r"\[1\]\+\s+Stopped\s+sleep 30", out), out)
out = s.command("jobs")
R.check("jobs lists the stopped job", re.search(r"\[1\]\+\s+Stopped\s+sleep 30", out), out)

# --- fg resumes it and Ctrl-C ends it ---------------------------------------------
s.command("fg", wait=False)
s.settle(0.3)
resumed = clean(s.buf)
R.check("fg prints the command being resumed", "sleep 30" in resumed, resumed)
s.key(CTRL_C)
out = s.command("echo $?")
R.check("ctrl-c status is 130", "130" in out.split("\n"), out)
out = s.command("jobs")
R.check("killed foreground job leaves the table", "sleep" not in out, out)

# --- background jobs --------------------------------------------------------------
out = s.command("sleep 30 &")
R.check("background start prints job number and pid", re.search(r"\[1\] \d+", out), out)
out = s.command("jobs")
R.check("running job is listed with an ampersand", re.search(r"\[1\]\+\s+Running\s+sleep 30 &", out), out)
out = s.command("jobs -l")
R.check("jobs -l shows the pid", re.search(r"\[1\]\+ \d+ Running", out), out)
s.command("kill %1")
s.settle(0.3)
out = s.command("true")
R.check("killed background job is reported once", re.search(r"\[1\]\+\s+Terminated\s+sleep 30", out), out)
out = s.command("jobs")
R.check("reported job is gone", "sleep" not in out, out)

# --- bg resumes a stopped job in the background -----------------------------------
s.command("sleep 30", wait=False)
s.settle(0.3)
s.key(CTRL_Z, r"Stopped")
out = s.command("bg")
R.check("bg announces the job", re.search(r"\[1\]\+\s+Running\s+sleep 30 &", out), out)
out = s.command("jobs")
R.check("job runs after bg", "Running" in out, out)
s.command("kill %1")
s.settle(0.3)
s.command("true")

# --- finished background job is announced -------------------------------------------
s.command("sleep 0.2 &")
s.settle(0.6)
out = s.command("true")
R.check("done job announced before the prompt", re.search(r"\[1\]\+\s+Done\s+sleep 0.2", out), out)

out = s.command("sh -c 'exit 4' &")
s.settle(0.4)
out = s.command("true")
R.check("failed job shows its exit status", re.search(r"Exit 4", out), out)

# --- wait, $! and job specs -----------------------------------------------------------
out = s.command("sleep 0.2 & wait $!; echo waited=$?")
R.check("wait on $! returns the status", "waited=0" in out, out)
out = s.command("sleep 30 & sleep 31 & jobs")
R.check("two jobs get numbers 1 and 2", re.search(r"\[1\]-.*30", out) and re.search(r"\[2\]\+.*31", out), out)
s.command("kill %1 %2")
s.settle(0.4)
s.command("true")

# --- pipelines are one job -----------------------------------------------------------
s.command("sleep 30 | cat", wait=False)
s.settle(0.3)
out = s.key(CTRL_Z, r"Stopped")
R.check("stopped pipeline is one job", re.search(r"\[1\]\+\s+Stopped\s+sleep 30 \| cat", out), out)
s.command("kill -9 %1")
s.settle(0.4)
s.command("true")

# --- subshell can be stopped too --------------------------------------------------------
s.command("(sleep 30; echo never)", wait=False)
s.settle(0.3)
out = s.key(CTRL_Z, r"Stopped")
R.check("stopped subshell is described", re.search(r"Stopped\s+\( sleep 30; echo never \)", out), out)
s.command("kill -9 %1")
s.settle(0.3)
s.command("true")

# --- a background reader is stopped by the terminal ---------------------------------------
s.command("cat &")
s.settle(0.5)
out = s.command("jobs")
R.check("background read from the tty stops the job", re.search(r"Stopped\s+cat", out), out)
s.command("kill -9 %1")
s.settle(0.3)
s.command("true")

# --- foreground jobs killed by a signal are described ------------------------------------
out = s.command("sh -c 'kill -9 $$'")
R.check("fatal signal is announced", "Killed" in out, out)
out = s.command("echo $?")
R.check("killed job status is 137", "137" in out.split("\n"), out)
out = s.command("sh -c 'kill -15 $$'")
R.check("terminated is announced", "Terminated" in out, out)
out = s.command("yes | head -1")
R.check("sigpipe stays quiet", "Broken pipe" not in out and "Terminated" not in out, out)

# --- builtins report errors -----------------------------------------------------------------
out = s.command("fg %9")
R.check("fg of a missing job fails", "no such job" in out, out)
out = s.command("echo $?")
R.check("failed fg sets status 1", "1" in out.split("\n"), out)

# --- the shell itself survives the signals -----------------------------------------------------
s.send(CTRL_Z)
s.settle(0.2)
s.send(CTRL_C)
s.settle(0.3)
out = s.command("echo alive")
R.check("shell ignores ctrl-z and survives ctrl-c", "alive" in out.split("\n"), out)

R.check("clean exit", s.close() == 0)

# --- leaving with stopped jobs ---------------------------------------------------------
import os
import time

s = Session()
s.command("sleep 30", wait=False)
s.settle(0.3)
s.key(CTRL_Z, r"Stopped")
out = s.command("jobs -p")
pid = int(next(l for l in out.split("\n") if l.strip().isdigit()))
out = s.command("exit")
R.check("first exit warns about stopped jobs", "There are stopped jobs." in out, out)
out = s.command("echo still here")
R.check("shell stays alive after the warning", "still here" in out.split("\n"), out)
s.command("exit", wait=False)
s.settle(0.2)
s.command("exit", wait=False)
_, status = os.waitpid(s.pid, 0)
R.check("repeating exit leaves the shell", os.WIFEXITED(status), status)
time.sleep(0.3)
try:
    os.kill(pid, 0)
    gone = False
except ProcessLookupError:
    gone = True
R.check("stopped job is hung up on exit", gone, pid)

s = Session()
s.command("sleep 30", wait=False)
s.settle(0.3)
s.key(CTRL_Z, r"Stopped")
s.send(CTRL_D)
s.settle(0.3)
R.check("ctrl-d warns too", "There are stopped jobs." in clean(s.buf), s.buf)
s.send(CTRL_D)
try:
    _, status = os.waitpid(s.pid, 0)
    R.check("second ctrl-d exits", True)
except ChildProcessError:
    R.check("second ctrl-d exits", False)

R.finish()
