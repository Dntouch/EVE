"""Verify the frozen endpoints and fixed fallback schedule of C.2 run 071."""
import csv
from collections import Counter
from pathlib import Path

c2 = Path(__file__).resolve().parents[1] / "research/results/c2"


def rows(rel):
    with (c2 / rel).open(newline="") as stream:
        return list(csv.DictReader(stream))


name = "balanced-explorer-growth-training"
train = rows(f"{name}/training.csv")
probe = rows(f"{name}/probes.csv")
assert len(train) == 2048 and len(probe) == 1536
original = {(r["seed"], r["arm"], r["episode"]): r
            for r in rows("balanced-explorer-schedule/training.csv")}
old_probes = {(r["seed"], r["arm"], r["episodes_trained"], r["cue"]): r
              for r in rows("balanced-explorer-schedule/probes.csv")}
old_zero = {(r["seed"], r["arm"], r["cue"]): r
            for r in rows("balanced-explorer-membrane/membrane-probes.csv")
            if r["idle_ticks"] == "0" and r["intervention"] == "clear"}
motor = ("early_a", "early_b", "response_a", "response_b", "correct")


def equal(a, b, fields):
    assert all(a[k] == b[k] for k in fields), (a, b)


for r in train:
    k = (r["seed"], r["arm"], r["episode"])
    equal(r, original[k], ("assigned_explorer", "target"))
    if r["growth"] == r["autonomous"] == "1":
        equal(r, original[k], (*motor, "exploration_a", "exploration_b", "explored", "feedback"))
    if r["growth"] == "0":
        assert r["growth_attempts"] == r["grown"] == "0"
    if r["autonomous"] == "0":
        assert r["internal_activations"] == "0"
for r in probe:
    if r["growth"] == r["autonomous"] == "1":
        if r["state"] == "native":
            equal(r, old_probes[r["seed"], r["arm"], r["episodes_trained"], r["cue"]], motor)
        elif r["episodes_trained"] == "16":
            equal(r, old_zero[r["seed"], r["arm"], r["cue"]], motor)

print("arm,growth,autonomous,train_correct,external_exploration,internal,grew,"
      "native8,native16,membrane_zero8,membrane_zero16")
for arm in ("archive", "balanced"):
    for growth in ("0", "1"):
        for autonomous in ("0", "1"):
            key = (arm, growth, autonomous)
            tr = [r for r in train if (r["arm"], r["growth"], r["autonomous"]) == key]
            pr = [r for r in probe if (r["arm"], r["growth"], r["autonomous"]) == key]
            vals = [sum(int(r[field]) for r in tr)
                    for field in ("correct", "explored", "internal_activations", "grown")]
            vals.extend(sum(int(r["correct"]) for r in pr
                            if r["state"] == state and r["episodes_trained"] == ep)
                        for state in ("native", "membrane_zero") for ep in ("8", "16"))
            print(*key, *vals, sep=",")
index = {(r["seed"], r["arm"], r["growth"], r["autonomous"], r["episode"]): r
         for r in train}
differences = Counter()
for r in train:
    if r["growth"] == r["autonomous"] == "1":
        off = index[r["seed"], r["arm"], "0", "1", r["episode"]]
        if r["internal_activations"] != off["internal_activations"]:
            differences[r["arm"]] += 1
print("# seed/episodes whose internal activation counts change with growth:", dict(differences))
