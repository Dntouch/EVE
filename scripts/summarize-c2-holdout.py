#!/usr/bin/env python3
"""Compare C.2's two existing predictions on the original and untouched seeds."""
import csv
import sys
from pathlib import Path


def summarize(results):
    groups = {}
    bases = {"discovery": 900000, "confirmation": 950000}
    for path in ("predictive-comparison.csv", "candidate-events.csv", "summary.csv"):
        with (results / path).open(newline="", encoding="utf-8") as stream:
            groups[path] = list(csv.DictReader(stream))

    fields = ("phase", "task", "assignment", "seed", "candidate")
    def key(row):
        return tuple(row[field] for field in fields)

    events = {key(row): row for row in groups["candidate-events.csv"]}
    predictions = groups["predictive-comparison.csv"]
    if len(events) != len(predictions) or events.keys() != {key(p) for p in predictions}:
        raise ValueError("candidate and prediction records do not match one-to-one")

    counts = {(phase, subset): [0] * 11
              for phase in bases for subset in ("original", "heldout")}
    totals = groups["summary.csv"]
    if {r["group"] for r in totals} != {
            f"{p}:{t}:{a}" for p in bases for t in ("A", "B")
            for a in ("normal", "inverse")} or any(int(r["trials"]) != 64 for r in totals):
        raise ValueError("expected both C.2 populations, 64 samples per cell")
    for p in predictions:
        phase = p["phase"]
        offset = (int(p["seed"]) - bases[phase] -
                  (10000 if p["assignment"] == "inverse" else 0) -
                  (1000 if p["task"] == "B" else 0))
        if not 0 <= offset < 64:
            raise ValueError(f"unexpected seed offset: {offset}")
        row = counts[(phase, "original" if offset < 8 else "heldout")]
        event = events[key(p)]
        local = int(p["local_contribution_prediction"])
        elig = int(p["eligibility_prediction"])
        behavior = int(p["behavior_causal"])
        delta = [1, int(event["local_competition"]), local, elig,
                 local != elig, behavior, int(p["receiver_causal"]),
                 local == behavior, elig == behavior,
                 local == behavior and elig != behavior,
                 elig == behavior and local != behavior]
        for i, inc in enumerate(delta):
            row[i] += inc

    out = csv.writer(sys.stdout, lineterminator="\n")
    out.writerow(("phase", "subset", "trials", "selected", "local_competition",
                  "local_positive", "eligibility_positive", "discordant_predictions",
                  "behavior_causal", "receiver_causal", "local_correct",
                  "eligibility_correct", "local_only_correct", "eligibility_only_correct"))
    for (phase, subset), row in counts.items():
        out.writerow((phase, subset, 32 if subset == "original" else 224, *row))


if __name__ == "__main__":
    summarize(Path(sys.argv[1]))
