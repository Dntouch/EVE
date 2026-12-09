"""Predeclared seed-paired end point for C.2 holdout 072."""
import csv
import random
import statistics
import sys
from pathlib import Path

root = Path(__file__).resolve().parents[1]
c2 = root / "research/results/c2"
result = Path(sys.argv[1]) if len(sys.argv) > 1 else c2 / "balanced-explorer-holdout"


def rows(path):
    with path.open(newline="") as stream:
        return list(csv.DictReader(stream))


manifest = rows(c2 / "balanced-explorer-holdout-manifest.csv")
groups = sorted({(r["task"], r["inverse"]) for r in manifest})
assert len(manifest) == 64 and len(groups) == 4
assignments = {r["seed"]: (r["task"], r["inverse"]) for r in manifest}
assert len(assignments) == 64
training = rows(result / "training.csv")
assert len(training) == 2048
train_keys = {(r["seed"], r["arm"], int(r["episode"])): r for r in training}
assert len(train_keys) == 2048
for r in training:
    assert r["growth"] == r["autonomous"] == r["grown"] == r["internal_activations"] == "0"
    assert (r["task"], r["inverse"]) == assignments[r["seed"]]
    if r["arm"] == "archive":
        assert r["assigned_explorer"] == ("B" if (int(r["seed"]) + int(r["episode"])) % 2 else "A")
for seed in assignments:
    for start in range(0, 16, 4):
        for cue in (0, 1):
            assert {train_keys[seed, "balanced", start + cue + offset]["assigned_explorer"]
                    for offset in (0, 2)} == {"A", "B"}

probes = rows(result / "probes.csv")
assert len(probes) == 1536
p = {(r["seed"], r["arm"], r["state"], int(r["episodes_trained"]), r["cue"]): int(r["correct"])
     for r in probes}
assert len(p) == 1536
for r in probes:
    assert r["growth"] == r["autonomous"] == "0"
    assert (r["task"], r["inverse"]) == assignments[r["seed"]]
    assert p[r["seed"], "archive", r["state"], 0, r["cue"]] == p[
        r["seed"], "balanced", r["state"], 0, r["cue"]]


def pooled(state, time):
    return [sum(p[s, a, state, time, cue] for s in assignments for cue in ("Q", "R"))
            for a in ("archive", "balanced")]


def delta(seed, cue):
    return p[seed, "balanced", "membrane_zero", 16, cue] - p[
        seed, "archive", "membrane_zero", 16, cue]


values = []
cell_positives = []
for group in groups:
    selected = [s for s, assignment in assignments.items() if assignment == group]
    assert len(selected) == 16
    values.append([(delta(s, "Q") + delta(s, "R")) / 2 for s in selected])
    for cue in ("Q", "R"):
        gains = sum(delta(s, cue) == 1 for s in selected)
        losses = sum(delta(s, cue) == -1 for s in selected)
        cell_positives.append(gains > losses)
        print(*group, cue, "net", gains-losses, "gains", gains, "losses", losses)

rng = random.Random(7216)
resamples = sorted(statistics.mean(rng.choice(values[i]) for i in range(4) for _ in range(16))
                   for _ in range(20000))
ci = resamples[499], resamples[19499]
effect = statistics.mean(x for cell in values for x in cell)
print("primary", *pooled("membrane_zero", 16), "of 128; delta", effect, "seed bootstrap 95% interval", ci)
print("secondary native0/8/16", *(pooled("native", n) for n in (0, 8, 16)))
print("secondary membrane-zero0/8", *(pooled("membrane_zero", n) for n in (0, 8)))
print("preregistered broad replication:", effect >= 0.10 and ci[0] > 0 and all(cell_positives))
