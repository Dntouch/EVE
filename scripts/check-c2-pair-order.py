"""Check order splits against 072 and tabulate paired cue gains."""
import csv
from collections import Counter
from pathlib import Path
import sys

c2 = Path(__file__).resolve().parents[1] / "research/results/c2"
out = Path(sys.argv[1]) if len(sys.argv) > 1 else c2 / "balanced-explorer-pair-order"


def rows(path):
    with path.open(newline="") as stream:
        return list(csv.DictReader(stream))


reference = c2 / "balanced-explorer-holdout"
tr0 = {(x["seed"], x["arm"], x["episode"]): x for x in rows(reference / "training.csv")}
pr0 = {(x["seed"], x["arm"], x["episodes_trained"], x["state"], x["cue"]): x
       for x in rows(reference / "probes.csv")}
train = rows(out / "training.csv")
probe = rows(out / "probes.csv")
assert len(train) == len(tr0) * 4 and len(probe) == len(pr0) * 4
logical_sets = {}
for r in train:
    ep, logical = int(r["episode"]), int(r["logical_episode"])
    name = r["order"]
    swap = name == "reverse_all_pairs" or (name == "swap_last" and ep >= 14) or (
        name == "swap_middle" and 6 <= ep < 8)
    assert logical == ep ^ swap
    key = r["seed"], r["arm"], name
    logical_sets.setdefault(key, set()).add(logical)
    baseline = tr0[r["seed"], r["arm"], str(logical)]
    assert r["cue"] == ("R" if logical % 2 else "Q")
    assert all(r[k] == baseline[k] for k in ("assigned_explorer", "target"))
    if name == "original":
        assert all(r[k] == v for k, v in baseline.items())
assert all(s == set(range(16)) for s in logical_sets.values())
lookup = {}
for r in probe:
    k = (r["seed"], r["arm"], r["episodes_trained"], r["state"], r["cue"])
    if r["order"] == "original":
        assert all(r[f] == v for f, v in pr0[k].items())
    assert (*k, r["order"]) not in lookup
    lookup[(*k, r["order"])] = int(r["correct"])
for order in ("original", "swap_middle", "swap_last", "reverse_all_pairs"):
    for state in ("membrane_zero", "native"):
        for cue in ("Q", "R"):
            pairs = Counter((lookup[seed, "archive", "16", state, cue, order],
                             lookup[seed, "balanced", "16", state, cue, order])
                            for seed in sorted({k[0] for k in pr0}))
            assert sum(pairs.values()) == 64
            old = sum(v for (a, b), v in pairs.items() if a)
            new = sum(v for (a, b), v in pairs.items() if b)
            print(order, state, cue, "archive", old, "balanced", new, "net", new-old,
                  "gain", pairs[0, 1], "loss", pairs[1, 0])
