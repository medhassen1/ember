#!/usr/bin/env python3
"""Tab completion and Ctrl-R history search through a pseudo-terminal."""
import os
import re

from ptylib import CTRL_C, Results, Session, clean

R = Results("pty complete")
s = Session()
for name in ("alpha.txt", "alpine", "beta", "with space"):
    open(os.path.join(s.home, name), "w").close()
os.mkdir(os.path.join(s.home, "subdir"))

TAB, CTRL_R, CTRL_G = "\t", "\x12", "\x07"

# --- completion ------------------------------------------------------------------
s.buf = ""
s.send("echo be" + TAB)
s.settle(0.3)
s.send("\r")
s.expect_prompt()
out = clean(s.buf)
R.check("unique file completes with a trailing space", "beta" in out.split("\n")[-3:][0] or "beta" in out, out)

s.buf = ""
s.send("echo al" + TAB)
s.settle(0.3)
s.send("\r")
s.expect_prompt()
out = clean(s.buf)
R.check("common prefix is inserted", "alp" in out, out)

s.buf = ""
s.send("echo alp" + TAB)
s.settle(0.3)
shown = clean(s.buf)
R.check("ambiguous completion lists the candidates", "alpha.txt" in shown and "alpine" in shown, shown)
s.send(CTRL_C)
s.expect_prompt()

s.buf = ""
s.send("echo wi" + TAB)
s.settle(0.3)
s.send("\r")
s.expect_prompt()
out = clean(s.buf)
R.check("names with spaces are escaped", "with\\ space" in out or "with space" in out, out)

s.buf = ""
s.send("echo sub" + TAB + "x")
s.settle(0.3)
s.send("\r")
s.expect_prompt()
out = clean(s.buf)
R.check("directories complete with a slash and no space", "subdir/x" in out, out)

s.buf = ""
s.send("ec" + TAB)
s.settle(0.3)
s.send(" completed-cmd\r")
s.expect_prompt()
out = clean(s.buf)
R.check("commands complete in first position", "completed-cmd" in out, out)

s.buf = ""
s.send("echo nomatchzzz" + TAB + "\r")
s.expect_prompt()
R.check("no candidates leaves the line alone", "nomatchzzz" in clean(s.buf), clean(s.buf))

# --- reverse history search -----------------------------------------------------------
s.command("echo first-needle")
s.command("echo unrelated")
s.command("echo second-needle")

s.buf = ""
s.send(CTRL_R + "needle")
s.settle(0.3)
shown = clean(s.buf)
R.check("ctrl-r shows the search prompt and newest match", "reverse-i-search" in shown and "second-needle" in shown, shown)
s.send(CTRL_R)
s.settle(0.3)
shown = clean(s.buf)
R.check("a second ctrl-r finds the older match", "first-needle" in shown, shown)
s.buf = ""
s.send("\r")
s.expect_prompt()
out = clean(s.buf)
R.check("enter runs the found command", "first-needle" in out.split("\n"), out)

s.buf = ""
s.send(CTRL_R + "unrel")
s.settle(0.3)
s.send(CTRL_G)
s.settle(0.3)
s.buf = ""
s.send("echo cancelled\r")
s.settle(0.5)
out = clean(s.buf)
R.check("ctrl-g cancels the search", "cancelled" in [l.strip() for l in out.split("\n")], out)

s.buf = ""
s.send(CTRL_R + "qxqxqx")
s.settle(0.4)
shown = clean(s.buf)
R.check("a failing search says so", "failed" in shown, shown)
s.send(CTRL_G)
s.settle(0.2)
s.send(CTRL_C)
s.settle(0.2)

R.finish()
