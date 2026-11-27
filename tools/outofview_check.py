#!/usr/bin/env python3
"""People and cars out of view, traffic while wanted (World > Traffic and people; src/game/vcs_world_detail.cpp
isVisible / writeCarCap, game-internals.md 12d).

    python tools/outofview_check.py [OUT] [--port N]

One hidden session from a card copy (rig.default_save), standing in Little Havana at noon with the free camera at the
player. Each round notes the peds and cars around (pool slot + its generation byte, so a slot reused by a new one
counts as gone), turns the camera away for TURN seconds and back, and counts who is still there:
  original   with both settings off some of the peds and cars beyond 25 m are gone after the turn (the game's
             removal off screen; skipped when there were none beyond 25 m to lose)
  peds       with Keep people out of view on, more of the peds beyond 25 m are still there than with it off
  cars       with Keep cars out of view on, more of the cars beyond 25 m are still there than with it off
Then the wanted level at 4 (the trainer), WANTED seconds with Traffic while wanted off, then on: the random cars
(NumRandomCars 0x48A96C) and the police cars (0x48A970) each second:
  wanted     with it on the random cars' mean is higher than with it off (skipped when no police car came)
OUT (default build/outofview_check) gets results.json. Exit code 1 when one fails.
"""
import argparse
import json
import math
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import rig  # noqa: E402

SPOT = (-1028.0, -348.5)  # Little Havana (traffic_spawn_check's)
PED_POOL, VEH_POOL = 0x487A94, 0x487A98
PED_SIZE, VEH_SIZE = 0xD20, 0x8C0
RANDOM_CARS, LAW_CARS = 0x48A96C, 0x48A970
TURN = 6.0
WANTED = 40
FAR = 25.0


def pool(g, ptr, size, centre, player):
    p = g.u32(ptr) & 0x1FFFFFF
    entries, flags, n = g.u32(p) & 0x1FFFFFF, g.u32(p + 4) & 0x1FFFFFF, min(g.u32(p + 8), 256)
    fl = g.peek(flags, n)
    out = {}
    for i in range(n):
        if fl[i] & 0x80:
            continue
        e = entries + i * size
        if e == player:
            continue
        x, y = g.peekf(e + 0x30, 2)
        d = math.hypot(x - centre[0], y - centre[1])
        if d > FAR:
            out[(i, fl[i])] = d
    return out


def turn_round(g, keep_peds, keep_cars):
    g.cmd("setting enhance.keep_peds_out_of_view %d" % keep_peds)
    g.cmd("setting enhance.keep_cars_out_of_view %d" % keep_cars)
    g.teleport(SPOT[0], SPOT[1], -100.0, heading=0.0)
    ped, (x, y, z), _ = g.player()
    g.campose(x, y, z + 2.0, 90.0, -5.0)
    time.sleep(10.0)  # the street fills, seen from here
    peds = pool(g, PED_POOL, PED_SIZE, (x, y), ped)
    cars = pool(g, VEH_POOL, VEH_SIZE, (x, y), 0)
    g.campose(x, y, z + 2.0, 270.0, -5.0)
    time.sleep(TURN)
    g.campose(x, y, z + 2.0, 90.0, -5.0)
    time.sleep(0.5)
    peds_after = pool(g, PED_POOL, PED_SIZE, (x, y), ped)
    cars_after = pool(g, VEH_POOL, VEH_SIZE, (x, y), 0)
    # still there: the same slot with the same generation (anywhere, near or far now)
    pf, cf = g.u32(PED_POOL) & 0x1FFFFFF, g.u32(VEH_POOL) & 0x1FFFFFF
    pflags = g.peek(g.u32(pf + 4) & 0x1FFFFFF, min(g.u32(pf + 8), 256))
    cflags = g.peek(g.u32(cf + 4) & 0x1FFFFFF, min(g.u32(cf + 8), 256))
    kept_p = sum(1 for (i, f) in peds if pflags[i] == f)
    kept_c = sum(1 for (i, f) in cars if cflags[i] == f)
    g.campose(None, 0, 0, 0, 0)
    return {"peds": len(peds), "peds_kept": kept_p, "cars": len(cars), "cars_kept": kept_c,
            "peds_far_after": len(peds_after), "cars_far_after": len(cars_after),
            "worlddetail": {k: v for k, v in (kv.split("=", 1) for kv in g.cmd("worlddetail").split() if "=" in kv)
                            if k in ("keepout", "keptout", "wanted")}}


def wanted_phase(g, on):
    g.cmd("setting enhance.wanted_traffic %d" % on)
    g.cmd("trainer setwanted 4")
    rows = []
    for _ in range(WANTED):
        time.sleep(1.0)
        g.cmd("trainer setwanted 4")
        rows.append((g.u32(RANDOM_CARS), g.u32(LAW_CARS)))
    return rows


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("out", nargs="?", default=os.path.join(rig.ROOT, "build", "outofview_check"))
    ap.add_argument("--port", type=int, default=None)
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    g = rig.Game.start(save=rig.default_save(), name="outofview_check", port=a.port)
    res, checks = {}, []
    try:
        g.wait_ingame()
        g.invincible()
        g.set_time(12)
        g.weather(0)
        for key in ("enhance.traffic", "enhance.car_distance", "enhance.peds", "enhance.draw_distance",
                    "enhance.ped_distance"):
            g.cmd("setting %s 100" % key)
        g.cmd("setting enhance.wanted_traffic 0")
        res["off"] = [turn_round(g, 0, 0) for _ in range(2)]
        res["on"] = [turn_round(g, 1, 1) for _ in range(2)]
        g.cmd("trainer toggle god 1")
        g.teleport(SPOT[0], SPOT[1], -100.0)
        res["wanted_off"] = wanted_phase(g, 0)
        res["wanted_on"] = wanted_phase(g, 1)
        g.cmd("trainer setwanted 0")
    finally:
        g.quit()

    def frac(rows, k):
        n = sum(r[k] for r in rows)
        return (sum(r[k + "_kept"] for r in rows) / n) if n else None

    po, pn = frac(res["off"], "peds"), frac(res["on"], "peds")
    co, cn = frac(res["off"], "cars"), frac(res["on"], "cars")
    checks.append(("original", None if po is None else (po < 1.0 or (co is not None and co < 1.0)), "peds %s cars %s" % (po, co)))
    checks.append(("peds", None if po is None or pn is None else pn > po, "kept off %s on %s" % (po, pn)))
    checks.append(("cars", None if co is None or cn is None else cn > co, "kept off %s on %s" % (co, cn)))
    law = max(r[1] for r in res["wanted_off"] + res["wanted_on"])
    mo = sum(r[0] for r in res["wanted_off"][10:]) / max(1, len(res["wanted_off"]) - 10)
    mn = sum(r[0] for r in res["wanted_on"][10:]) / max(1, len(res["wanted_on"]) - 10)
    lo = sum(r[1] for r in res["wanted_off"][10:]) / max(1, len(res["wanted_off"]) - 10)
    ln = sum(r[1] for r in res["wanted_on"][10:]) / max(1, len(res["wanted_on"]) - 10)
    checks.append(("wanted", None if law == 0 else mn > mo,
                   "random cars off %.1f on %.1f, police off %.1f on %.1f" % (mo, mn, lo, ln)))
    res["checks"] = checks
    json.dump(res, open(os.path.join(a.out, "results.json"), "w"), indent=1)
    failed = False
    for name, ok, info in checks:
        print("%-9s %s  %s" % (name, "SKIP" if ok is None else ("ok" if ok else "FAIL"), info))
        failed |= ok is False
    for k in ("off", "on"):
        for r in res[k]:
            print(k, r)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
