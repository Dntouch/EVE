"""Score same-network repertoires and retention in independent frozen copies."""
import csv
import sys
from collections import Counter
from pathlib import Path

c2 = Path(__file__).resolve().parents[1] / "research/results/c2/longitudinal-outputs" / (sys.argv[1] if len(sys.argv) > 1 else "growth-on")


def rows(name):
    with (c2 / name).open(newline="") as stream:
        return list(csv.DictReader(stream))


probes = rows("probes.csv")
train = rows("training.csv")
seeds = [str(9250200 + 5000 * inverse + i) for inverse in (0, 1) for i in range(16)]
states = ("native", "membrane_zero")
arms = ("mixed", "idle_control", "old_practice")
checkpoints = (40, 48, 64, 80, 96, 112, 128)
p = {(r["seed"], r["arm"], int(r["slot"]), r["state"], r["cue"]): r for r in probes}
assert len(p) == len(probes)
limits = rows("event-limits.csv")
print("# event limit by stage", dict(Counter(r["stage"] for r in limits)))
print("# training/idle limit by arm", dict(Counter(r["arm"] for r in limits if r["stage"]!="probe")))
for seed in seeds:
    histories = {a: [r for r in train if r["seed"] == seed and r["arm"] == a]
                 for a in arms}
    for cue in ("PQ", "PR"):
        seq = [[r["assigned"] for r in histories[a] if r["cue"] == cue]
               for a in ("mixed", "idle_control")]
        overlap = min(map(len, seq))
        assert seq[0][:overlap] == seq[1][:overlap]
for r in probes:
    assert r["correct"] in ("0", "1")
    if r["correct"] == "1":
        assert r["early_a"] == r["early_b"] == "0"
        assert r["response_" + r["target"].lower()] == "1"
        assert int(r["response_a"]) + int(r["response_b"]) == 1


def passed(s, a, t, state, cue):
    r = p.get((s, a, t, state, cue))
    return None if r is None else int(r["correct"])


def repert(s, a, t, state, pair):
    return tuple(passed(s, a, t, state, cue) for cue in pair)


def code(state):
    return {(1, 1): "both", (1, 0): "first_only", (0, 1): "second_only", (0, 0): "neither"}.get(state, "unavailable")


old, new = ("PQ", "PR"), ("ST", "UV")
print("state,arm,slot,old_both,old_PQ_only,old_PR_only,old_neither,old_unavailable,new_both,new_ST_only,new_UV_only,new_neither,new_unavailable,all_four")
for state in states:
    for arm, slots in [("shared", (0, 8, 16, 24, 32)), *[(a, checkpoints) for a in arms]]:
        for t in slots:
            cols = []
            for pair in (old, new):
                tally = Counter(code(repert(s, arm, t, state, pair)) for s in seeds)
                cols.extend(tally[k] for k in ("both", "first_only", "second_only", "neither", "unavailable"))
            count4 = sum(repert(s, arm, t, state, old) == (1, 1)
                         and repert(s, arm, t, state, new) == (1, 1) for s in seeds)
            print(state, arm, t, *cols, count4, sep=",")
for state in states:
    for arm in arms:
        start = {s for s in seeds if repert(s, "shared", 32, state, old) == (1, 1)}
        final = {s for s in seeds if repert(s, arm, 128, state, old) == (1, 1)}
        stable = {s for s in start if all(repert(s, arm, t, state, old) == (1, 1)
                                         for t in checkpoints)}
        missing = {s for s in start if None in repert(s, arm, 128, state, old)}
        regained = (start & final) - stable
        print("#", state, arm, "old repertoire at 32/end, retained at all checkpoints,"
              " lost at end, unavailable at end, regained by end, newly correct at end:",
              len(start), len(final), len(stable), len(start-final-missing), len(missing), len(regained), len(final-start))
for state in states:
    sustained = candidates = 0
    for seed in seeds:
        for cue in old:
            entries = [p.get((seed, "shared", 32, state, cue))] + [p.get((seed,"mixed",t,state,cue)) for t in checkpoints]
            if not all(r and r["correct"] == "1" for r in entries):
                continue
            sustained += 1
            motor = "6" if entries[0]["target"] == "A" else "7"
            incoming = [tuple(x for x in r["phase1_nonzero_edges"].split(";")
                              if x and x.split(":")[1].endswith(">" + motor)) for r in entries]
            candidates += len(set(incoming)) > 1
    print("#", state, "mixed old cue passed at all checkpoints; motor-inlet trace changed:",
          sustained, candidates)
