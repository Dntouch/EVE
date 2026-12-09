"""Validate shared forks and compare final-pair write interventions."""
import csv
from collections import Counter
from pathlib import Path

c2 = Path(__file__).resolve().parents[1] / "research/results/c2"


def rows(rel):
    with (c2 / rel).open(newline="") as stream:
        return list(csv.DictReader(stream))


name = "balanced-explorer-final-pair"
train = rows(f"{name}/final-pair.csv")
probe = rows(f"{name}/probes.csv")
ref_tr = {(r["seed"], r["arm"], r["order"], r["episode"]): r
          for r in rows("balanced-explorer-pair-order/training.csv")}
ref_pr = {(r["seed"], r["arm"], r["order"], r["state"], r["cue"]): r
          for r in rows("balanced-explorer-pair-order/probes.csv")
          if r["episodes_trained"] == "16"}
assert len(train) == 1536 and len(probe) == 3072
order_name = {"QR": "original", "RQ": "swap_last"}
motor = ("early_a", "early_b", "response_a", "response_b", "correct")
checkpoints = {}
for r in train:
    k = (r["seed"], r["arm"])
    assert checkpoints.setdefault(k, r["checkpoint"]) == r["checkpoint"]
    a = ref_tr[*k, order_name[r["order"]], r["position"]]
    assert all(r[f] == a[f] for f in ("logical_episode", "assigned_explorer"))
    if r["intervention"] == "natural":
        assert all(r[f] == a[f] for f in (*motor, "feedback", "explored", "positive_writes", "negative_writes"))
    else:
        assert all(r[f] == "0" for f in ("positive_writes", "negative_writes", "changed_edges_since_checkpoint"))
    assert r["feedback_delivered"] == str(int(r["intervention"] != "no_feedback"))
for r in probe:
    k = (r["seed"], r["arm"])
    assert checkpoints[k] == r["checkpoint"]
    if r["intervention"] == "natural":
        a = ref_pr[*k, order_name[r["order"]], r["state"], r["cue"]]
        assert all(r[f] == a[f] for f in motor)

print("intervention,order,state,cue,archive_correct,balanced_correct,gains,losses")
checked = {(r["seed"], r["order"], r["intervention"], r["state"], r["cue"], r["arm"]): int(r["correct"])
           for r in probe}
assert len(checked) == 3072
for i in ("natural", "freeze", "no_feedback"):
    for o in ("QR", "RQ"):
        for s in ("membrane_zero", "native"):
            for cue in ("Q", "R"):
                pair = Counter((checked[seed, o, i, s, cue, "archive"],
                                checked[seed, o, i, s, cue, "balanced"])
                               for seed in sorted({r["seed"] for r in probe}))
                a = sum(v for (hit, _), v in pair.items() if hit)
                b = sum(v for (_, hit), v in pair.items() if hit)
                print(i, o, s, cue, a, b, pair[0, 1], pair[1, 0], sep=",")
for mode in ("natural", "freeze", "no_feedback"):
    rr = [r for r in train if r["intervention"] == mode]
    print("#", mode, "positive, negative, suppressed writes:",
          *(sum(int(r[f]) for r in rr) for f in
            ("positive_writes", "negative_writes", "suppressed_writes")))
