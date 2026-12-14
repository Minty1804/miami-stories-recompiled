#!/usr/bin/env python3
"""The weapon wheel's pick while Vic cannot change weapon (src/game/vcs_wheel.cpp, docs/game-internals.md 12k).

    python tools/wheel_check.py [OUT] [--port 47695]

Vic on the runway (hidden, a copy of the rig's save): the wheel takes a gun, then the fists, standing; then both
while he gets up after jumping out of a moving car, and the fists in a jump. Each time the slot must be in hand soon after
and he must be on his feet and able to walk (until 2026-12-14 the fists taken while he got up left him stuck for ever).
Results: OUT/summary.txt. Default OUT: build/wheel.
"""
import argparse
import math
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import rig  # noqa: E402
from framerate_audit import RUNWAY_SPOT  # noqa: E402

STATE, SLOT, TYPES = 0x8C4, 0x789, 0x578
GETTING_UP, FALLEN, JUMP, DRIVING = 0x2E, 0x2D, 0x2B, 0x37


class Check:
    def __init__(self, g):
        self.g, self.rows = g, []
        self.ped = g.player()[0]

    def state(self):
        return self.g.u32(self.ped + STATE)

    def slot(self):
        return struct.unpack("b", self.g.peek(self.ped + SLOT, 1))[0]

    def wait(self, test, seconds):
        until = time.time() + seconds
        while time.time() < until:
            if test():
                return True
            time.sleep(0.005)
        return False

    def open_and_point(self, slot):
        """The wheel held open on a slot (Tab down)."""
        self.g.cmd("key tab down")
        ok = self.wait(lambda: "open=1" in self.g.cmd("wheel"), 1.5)
        a = slot * 2.0 * math.pi / 10.0
        self.g.cmd("mouse %d %d" % (round(140 * math.sin(a)), round(-140 * math.cos(a))))
        return ok

    def let_go(self):
        self.g.cmd("key tab up")
        return self.wait(lambda: "open=0" in self.g.cmd("wheel"), 3.0)

    def row(self, name, ok, note=""):
        self.rows.append("%s %s%s" % ("ok  " if ok else "FAIL", name, " (%s)" % note if note else ""))
        print(self.rows[-1], flush=True)

    def done(self, name, slot):
        """The slot in hand and Vic able to walk."""
        took = self.wait(lambda: self.slot() == slot, 6.0)
        self.row(name + ": slot %d in hand" % slot, took, "slot %d" % self.slot())
        self.wait(lambda: self.state() == 1, 6.0)
        p = self.g.player()[1]
        self.g.cmd("press w 1500")  # (returns once it is let go)
        q = self.g.player()[1]
        d = math.hypot(q[0] - p[0], q[1] - p[1])
        self.row(name + ": he walks", d > 1.0, "%.1f m in 1.5 s, state 0x%x" % (d, self.state()))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("out", nargs="?", default=os.path.join(rig.ROOT, "build", "wheel"))
    ap.add_argument("--port", type=int, default=47695)
    a = ap.parse_args()
    out = os.path.abspath(a.out)
    os.makedirs(out, exist_ok=True)
    g = rig.Game.start(save=rig.default_save(), name="wheel_check", data_dir=os.path.join(out, "data"), port=a.port)
    try:
        g.wait_ingame()
        g.prime()
        g.invincible()
        c = Check(g)
        x, y, heading = RUNWAY_SPOT
        g.teleport(x, y, -100.0, heading)
        g.wait_frames(60)
        types = [g.u32(c.ped + TYPES + k * 0x1C) for k in range(10)]
        gun = next((k for k in range(9, 2, -1) if types[k]), 0)
        if not gun:
            c.row("the save holds a gun", False, str(types))
        print("slots", types, "- the gun in slot", gun)
        if c.slot() == gun:
            c.open_and_point(0), c.let_go(), c.wait(lambda: c.slot() == 0, 3.0)
        c.open_and_point(gun), c.let_go(), c.done("standing, a gun", gun)
        c.open_and_point(0), c.let_go(), c.done("standing, the fists", 0)

        # getting up: out of a car at speed, the wheel opened while he still rolls, let go while he gets up
        for name, pick in (("getting up, a gun", gun), ("getting up, the fists", 0)):
            g.teleport(x, y, -100.0, heading)
            g.wait_frames(40)
            g.spawn_car(211)
            c.wait(lambda: c.state() == DRIVING, 5.0)
            time.sleep(1.0)
            g.cmd("key w down")
            time.sleep(4.5)
            g.cmd("press f 200")
            g.cmd("key w up")
            fell = c.wait(lambda: c.state() in (FALLEN, GETTING_UP), 4.0)
            up = c.wait(lambda: c.state() == GETTING_UP, 8.0)
            c.open_and_point(pick)
            before = c.state()
            c.let_go()
            c.row(name + ": the pick came while he got up", fell and up and before == GETTING_UP, "state 0x%x" % before)
            c.done(name, pick)
            time.sleep(1.0)

        c.open_and_point(gun), c.let_go(), c.wait(lambda: c.slot() == gun, 3.0)
        c.open_and_point(0)  # in a jump: the wheel slows it enough to let go in the air
        g.cmd("press space 150")
        air = c.wait(lambda: c.state() == JUMP, 1.5)
        c.let_go()
        print("in a jump at the pick:", air, "state 0x%x" % c.state())
        c.done("in a jump, the fists", 0)
    finally:
        g.quit()
    ok = bool(c.rows) and not any(r.startswith("FAIL") for r in c.rows)
    open(os.path.join(out, "summary.txt"), "w", encoding="utf-8").write("\n".join(c.rows) + "\n")
    print("PASS" if ok else "FAIL", "-", out)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
