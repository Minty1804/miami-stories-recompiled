#!/usr/bin/env python3
"""The Flatbed's load of timber is solid on foot (src/game/vcs_vehicle_load.cpp, docs/game-internals.md 12l).

    python tools/vehicle_load_check.py [OUT] [--port 47694]

Spawns Flatbeds on the runway (hidden, a copy of the rig's save) until one carries the timber and one does not, and drops
Vic on the bed of each: on the load he stands at its top (1.8 m above the vehicle's origin, a ped's centre 1 m higher), on
the empty one at the bed's own height. VCS_FLATBED_LOAD=0 fails the first (the game's: he sinks into the planks).
Results: OUT/summary.txt. Default OUT: build/vehicle_load.
"""
import argparse
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import rig  # noqa: E402
from framerate_audit import RUNWAY_SPOT  # noqa: E402

FLATBED, EXTRA = 220, 0x22C


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("out", nargs="?", default=os.path.join(rig.ROOT, "build", "vehicle_load"))
    ap.add_argument("--port", type=int, default=47694)
    a = ap.parse_args()
    out = os.path.abspath(a.out)
    os.makedirs(out, exist_ok=True)
    g = rig.Game.start(save=rig.default_save(), name="vehicle_load", data_dir=os.path.join(out, "data"), port=a.port)
    s, rest = rig.Scm, {}
    try:
        g.wait_ingame()
        g.prime()
        ped = g.player()[0]
        x, y, heading = RUNWAY_SPOT
        g.teleport(x, y, -100.0, heading)
        g.wait_frames(60)
        for _ in range(16):
            g.spawn_car(FLATBED)
            g.wait_frames(40)
            car = g.u32(ped + 0x480)
            loaded = struct.unpack("b", g.peek(car + EXTRA, 1))[0] == 0
            z = g.player()[1][2]
            g.scm(s.op(0x0216, s.PLAYER, s.f(x + 12), s.f(y), s.f(z)))  # WARP_CHAR_FROM_CAR_TO_COORD
            g.wait_frames(30)
            if loaded not in rest:
                m = g.peekf(car, 16)
                w = [m[12 + k] - 2.0 * m[4 + k] + 3.4 * m[8 + k] for k in range(3)]  # over the bed's middle
                g.scm(s.op(s.SET_CHAR_COORDINATES, s.PLAYER, s.f(w[0]), s.f(w[1]), s.f(w[2])))
                g.wait_frames(60)
                m, p = g.peekf(car, 16), g.peekf(ped + 0x30, 3)
                rest[loaded] = sum((p[k] - m[12 + k]) * m[8 + k] for k in range(3))
            if len(rest) == 2:
                break
    finally:
        g.quit()
    rows = [("on the timber", rest.get(True), 2.4, 3.1), ("on the empty bed", rest.get(False), 0.9, 1.5)]
    ok = [h is not None and lo < h < hi for _, h, lo, hi in rows]
    text = "\n".join("%s %s: %s m above the vehicle's origin" % ("ok  " if r else "FAIL", n, h and round(h, 2))
                     for r, (n, h, _, _) in zip(ok, rows))
    open(os.path.join(out, "summary.txt"), "w", encoding="utf-8").write(text + "\n")
    print(text)
    print("PASS" if all(ok) else "FAIL", "-", out)
    return 0 if all(ok) else 1


if __name__ == "__main__":
    sys.exit(main())
